#pragma once

#include <atomic>
#include <chrono>
#include <filesystem>
#include <mutex>

#include "compress/compress.h"
#include "context/context.h"
#include "crypt/crypt.h"
#include "mmap/mmap_buffer.h"
#include "sinks/sink.h"
#include "space.h"

namespace logger {

namespace detail {

/**
 * @brief 日志文件块头，标识一段压缩+加密数据的起始位置。
 *
 * 每次将 slave 缓冲区刷入文件时，先写入此头部，再写入数据体。
 * magic 用于解码时校验文件完整性；pub_key 存储客户端 ECDH 公钥，
 * 解码方用它还原共享密钥以解密数据。
 */
struct ChunkHeader {
  static constexpr uint64_t kMagic = 0xdeadbeefdada1100;
  uint64_t magic;
  uint64_t size;
  char pub_key[128];  ///< 客户端 ECDH 公钥（二进制，128 字节）

  ChunkHeader() : magic(kMagic), size(0) {}
};

/**
 * @brief 单条日志条目头，记录该条目的数据长度。
 *
 * 写入 mmap 缓冲区时，每条日志前先写 ItemHeader，再写数据体，
 * 解码时按此格式逐条读取。
 */
struct ItemHeader {
  static constexpr uint32_t kMagic = 0xbe5fba11;
  uint32_t magic;
  uint32_t size;  ///< 后续数据体字节数

  ItemHeader() : magic(kMagic), size(0) {}
};

}  // namespace detail

/**
 * @brief 高性能异步文件 Sink，实现压缩 + 加密 + mmap 双缓冲写盘。
 *
 * 核心设计：
 *   - 双缓冲（master/slave）：Log() 写 master，后台线程将 slave 刷盘，
 *     master 满时原子交换，实现生产者与 I/O 解耦。
 *   - 压缩：每条日志经 Zstd 流式压缩后再写入缓冲区，压缩比约 80%。
 *   - 加密：压缩后数据经 AES-CBC 加密，密钥由 ECDH 协商生成。
 *   - 文件轮转：单文件超过 single_size 时自动新建文件；
 *     总占用超过 total_size 时按时间淘汰最旧文件。
 */
class AsyncFileSink final : public LogSink {
 public:
  /** @brief 构造参数，控制目录、文件名、加密密钥和轮转策略。 */
  struct Conf {
    std::filesystem::path dir;         ///< 日志文件目录
    std::string prefix;                ///< 文件名前缀，格式：{prefix}_{datetime}.log
    std::string pub_key;               ///< 服务端 ECDH 公钥（十六进制字符串）
    std::chrono::minutes interval{5};  ///< 文件淘汰检查间隔
    megabytes single_size{4};          ///< 单个日志文件最大大小
    megabytes total_size{100};         ///< 日志目录总大小上限
  };

  /** @brief 构造并初始化 mmap 缓冲区、压缩器、加密器，恢复上次未刷盘数据。 */
  explicit AsyncFileSink(Conf conf);

  ~AsyncFileSink() override = default;

  /** @brief 格式化、压缩、加密一条日志并写入 master 缓冲区；必要时触发后台刷盘。 */
  void Log(const LogMsg& msg) override;

  void SetFormatter(std::unique_ptr<Formatter> formatter) override;

  /** @brief 强制将所有缓冲数据刷入磁盘，阻塞直到完成。 */
  void Flush() override;

 private:
  /** @brief 原子交换 master/slave 缓冲区指针。 */
  void SwapCache_();

  /** @brief 判断 master 缓冲区使用率是否超过阈值（80%），需要触发刷盘。 */
  bool NeedCacheToFile_();

  /** @brief 将一条加密后的数据写入 master 缓冲区（含 ItemHeader）。 */
  void WriteToCache_(const void* data, uint32_t size);

  /** @brief 向后台 Strand 投递刷盘任务。 */
  void PrepareToFile_();

  /** @brief 实际刷盘逻辑：将 slave 缓冲区数据追加写入日志文件。 */
  void CacheToFile_();

  /** @brief 根据当前时间和文件大小决定写入哪个日志文件路径。 */
  std::filesystem::path GetFilePath_();

  /** @brief 按总大小上限淘汰最旧的日志文件。 */
  void ElimateFiles_();

 private:
  Conf conf_;
  std::mutex mutex_;
  std::unique_ptr<Formatter>            formatter_;
  ctx::TaskRunnerTag                    task_runner_;
  std::unique_ptr<crypt::Crypt>         crypt_;
  std::unique_ptr<compress::Compression> compress_;
  std::unique_ptr<MMapBuffer>           master_cache_;  ///< 当前写入缓冲区
  std::unique_ptr<MMapBuffer>           slave_cache_;   ///< 后台刷盘缓冲区
  std::filesystem::path                 log_file_path_;
  std::string                           client_pub_key_;
  std::string                           compressed_buf_;
  std::string                           encrypted_buf_;
  std::atomic<bool>                     is_slave_free_{true};  ///< slave 是否空闲可交换
};

/// 向后兼容别名
using EffectiveSink = AsyncFileSink;

}  // namespace logger
