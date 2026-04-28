#include "sinks/async_file_sink.h"

#include <fstream>

#include "compress/zlib_compress.h"
#include "compress/zstd_compress.h"
#include "crypt/aes_crypt.h"
#include "defer.h"
#include "formatter/protobuf_formatter.h"
#include "internal_log.h"
#include "utils/file_util.h"
#include "utils/sys_util.h"
#include "utils/timer_count.h"

namespace logger {

AsyncFileSink::AsyncFileSink(Conf conf) : conf_(std::move(conf)) {
  LOG_INFO("AsyncFileSink: dir={}, prefix={}, pub_key={}, interval={}, single_size={}, total_size={}",
           conf_.dir.string(), conf_.prefix, conf_.pub_key, conf_.interval.count(), conf_.single_size.count(),
           conf_.total_size.count());
  if (!std::filesystem::exists(conf_.dir)) {
    std::filesystem::create_directories(conf_.dir);
  }
  task_runner_ = NEW_TASK_RUNNER(10086);
  formatter_   = std::make_unique<ProtobufFormatter>();

  // ECDH 密钥协商：生成客户端密钥对，与服务端公钥计算共享密钥，用于 AES 加密
  auto ecdh_key      = crypt::GenECDHKey();
  auto client_pri    = std::get<0>(ecdh_key);
  client_pub_key_    = std::get<1>(ecdh_key);
  LOG_INFO("AsyncFileSink: client pub size {}", client_pub_key_.size());
  std::string svr_pub_key_bin = crypt::HexKeyToBinary(conf_.pub_key);
  std::string shared_secret   = crypt::GenECDHSharedSecret(client_pri, svr_pub_key_bin);
  crypt_    = std::make_unique<crypt::AESCrypt>(shared_secret);
  compress_ = std::make_unique<compress::ZstdCompress>();

  master_cache_ = std::make_unique<MMapBuffer>(conf_.dir / "master_cache");
  slave_cache_  = std::make_unique<MMapBuffer>(conf_.dir / "slave_cache");
  if (!master_cache_ || !slave_cache_) {
    throw std::runtime_error("AsyncFileSink: create mmap failed");
  }

  // 启动时恢复上次未刷盘的 slave 数据
  if (!slave_cache_->Empty()) {
    is_slave_free_.store(false);
    PrepareToFile_();
    WAIT_TASK_IDLE(task_runner_);
  }

  // 恢复 master 中残留数据
  if (!master_cache_->Empty()) {
    if (is_slave_free_.load()) {
      is_slave_free_.store(false);
      SwapCache_();
    }
    PrepareToFile_();
  }

  // 注册周期性文件淘汰任务
  POST_REPEATED_TASK(task_runner_, [this]() { ElimateFiles_(); }, conf_.interval, -1);
}

void AsyncFileSink::Log(const LogMsg& msg) {
  static thread_local MemoryBuf buf;
  formatter_->Format(msg, &buf);

  // 每次 master 为空时重置压缩流，保证每个文件块是独立的压缩帧
  if (master_cache_->Empty()) {
    compress_->ResetStream();
  }
  {
    std::lock_guard<std::mutex> lock(mutex_);
    compressed_buf_.reserve(compress_->CompressedBound(buf.size()));
    size_t compressed_size =
        compress_->Compress(buf.data(), buf.size(), compressed_buf_.data(), compressed_buf_.capacity());
    if (compressed_size == 0) {
      LOG_ERROR("AsyncFileSink::Log: compress failed");
      return;
    }
    encrypted_buf_.clear();
    encrypted_buf_.reserve(compressed_size + 16);
    crypt_->Encrypt(compressed_buf_.data(), compressed_size, encrypted_buf_);
    if (encrypted_buf_.empty()) {
      LOG_ERROR("AsyncFileSink::Log: encrypt failed");
      return;
    }
    WriteToCache_(encrypted_buf_.data(), encrypted_buf_.size());
  }
  // master 使用率超过 80% 时触发后台刷盘
  if (NeedCacheToFile_()) {
    if (is_slave_free_.load()) {
      is_slave_free_.store(false);
      SwapCache_();
    }
    PrepareToFile_();
  }
}

void AsyncFileSink::SetFormatter(std::unique_ptr<Formatter> formatter) {}

void AsyncFileSink::Flush() {
  TIMER_COUNT("Flush");
  PrepareToFile_();
  WAIT_TASK_IDLE(task_runner_);

  if (is_slave_free_.load()) {
    is_slave_free_.store(false);
    SwapCache_();
  }
  PrepareToFile_();
  WAIT_TASK_IDLE(task_runner_);
}

void AsyncFileSink::SwapCache_() {
  std::lock_guard<std::mutex> lock(mutex_);
  std::swap(master_cache_, slave_cache_);
}

bool AsyncFileSink::NeedCacheToFile_() {
  return master_cache_->GetRatio() > 0.8;
}

void AsyncFileSink::WriteToCache_(const void* data, uint32_t size) {
  detail::ItemHeader item_header;
  item_header.size = size;
  master_cache_->Push(&item_header, sizeof(item_header));
  master_cache_->Push(data, size);
}

void AsyncFileSink::PrepareToFile_() {
  POST_TASK(task_runner_, [this]() { CacheToFile_(); });
}

void AsyncFileSink::CacheToFile_() {
  TIMER_COUNT("CacheToFile_");
  if (is_slave_free_.load()) {
    return;
  }

  if (slave_cache_->Empty()) {
    is_slave_free_.store(true);
    return;
  }

  {
    auto file_path = GetFilePath_();
    detail::ChunkHeader chunk_header;
    chunk_header.size = slave_cache_->Size();
    memcpy(chunk_header.pub_key, client_pub_key_.data(), client_pub_key_.size());
    // 以追加模式写入：先写块头，再写数据体
    std::ofstream ofs(file_path, std::ios::binary | std::ios::app);
    ofs.write(reinterpret_cast<char*>(&chunk_header), sizeof(chunk_header));
    ofs.write(reinterpret_cast<char*>(slave_cache_->Data()), chunk_header.size);
    ofs.close();
  }

  slave_cache_->Clear();
  is_slave_free_.store(true);
}

std::filesystem::path AsyncFileSink::GetFilePath_() {
  // 文件命名格式：{prefix}_{datetime}.log 或 {prefix}_{datetime}_{index}.log
  auto GetDateTimePath = [this]() -> std::filesystem::path {
    std::time_t now = std::time(nullptr);
    std::tm tm;
    LocalTime(&tm, &now);
    char time_buf[32] = {0};
    std::strftime(time_buf, sizeof(time_buf), "%Y%m%d%H%M%S", &tm);
    return (conf_.dir / (conf_.prefix + "_" + time_buf));
  };

  if (log_file_path_.empty()) {
    log_file_path_ = GetDateTimePath().string() + ".log";
  } else {
    auto file_size   = fs::GetFileSize(log_file_path_);
    bytes single_bytes = space_cast<bytes>(conf_.single_size);
    if (file_size > single_bytes.count()) {
      auto date_time_path = GetDateTimePath();
      auto file_path      = date_time_path.string() + ".log";
      if (std::filesystem::exists(file_path)) {
        // 同一秒内产生多个文件时，追加序号后缀
        int index = 0;
        for (auto& p : std::filesystem::directory_iterator(conf_.dir)) {
          if (p.path().filename().string().find(date_time_path.string()) != std::string::npos) {
            ++index;
          }
        }
        log_file_path_ = date_time_path.string() + "_" + std::to_string(index) + ".log";
      } else {
        log_file_path_ = file_path;
      }
    }
  }
  LOG_INFO("AsyncFileSink::GetFilePath_: log_file_path={}", log_file_path_.string());
  return log_file_path_;
}

void AsyncFileSink::ElimateFiles_() {
  LOG_INFO("AsyncFileSink::ElimateFiles_: start");
  std::vector<std::filesystem::path> files;
  for (auto& p : std::filesystem::directory_iterator(conf_.dir)) {
    if (p.path().extension() == ".log") {
      files.push_back(p.path());
    }
  }

  // 按最后修改时间降序排列（最新在前）
  std::sort(files.begin(), files.end(), [](const std::filesystem::path& lhs, const std::filesystem::path& rhs) {
    return std::filesystem::last_write_time(lhs) > std::filesystem::last_write_time(rhs);
  });

  // 累计大小超过上限时，删除最旧的文件
  size_t total_bytes = space_cast<bytes>(conf_.total_size).count();
  size_t used_bytes  = 0;
  for (auto& file : files) {
    used_bytes += fs::GetFileSize(file);
    if (used_bytes > total_bytes) {
      LOG_INFO("AsyncFileSink::ElimateFiles_: remove file={}", file.string());
      std::filesystem::remove(file);
    }
  }
}

}  // namespace logger
