#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <streambuf>
#include <string>
#include <vector>

#include "decode_formatter.h"
#include "logger/compress/zstd_compress.h"
#include "logger/crypt/aes_crypt.h"
#include "logger/sinks/effective_sink.h"

using namespace logger;
using namespace logger::detail;

std::unique_ptr<DecodeFormatter> decode_formatter;

/** @brief 将整个文件读入内存缓冲区。 */
std::vector<char> ReadFile(const std::string& file_path) {
  std::ifstream ifs(file_path, std::ios::binary);
  if (!ifs) {
    throw std::runtime_error("ReadFile: open file failed");
  }
  ifs.seekg(0, std::ios::end);
  auto size = ifs.tellg();
  ifs.seekg(0, std::ios::beg);
  std::vector<char> buffer(size);
  ifs.read(buffer.data(), size);
  return buffer;
}

/** @brief 以追加模式将字符串写入文件。 */
void AppendDataToFile(const std::string& file_path, const std::string& data) {
  std::ofstream ofs(file_path, std::ios::binary | std::ios::app);
  ofs.write(data.data(), data.size());
}

std::unique_ptr<logger::compress::Compression> decompress;

/**
 * @brief 解码单条日志条目：解密 → 解压 → Protobuf 反序列化 → 格式化。
 * @param data   加密数据指针
 * @param size   加密数据字节数
 * @param crypt  AES 解密器（密钥由 ECDH 协商）
 * @param output 格式化结果追加到此字符串
 */
void DecodeItemData(char* data, size_t size, crypt::Crypt* crypt, std::string& output) {
  std::string decrypted   = crypt->Decrypt(data, size);
  std::string decompressed = decompress->Decompress(decrypted.data(), decrypted.size());
  EffectiveMsg msg;
  msg.ParseFromString(decompressed);
  std::string assemble;
  decode_formatter->Format(msg, assemble);
  output.append(assemble);
}

/**
 * @brief 解码一个数据块（Chunk）：从块头提取客户端公钥，协商共享密钥，
 *        逐条解码 ItemHeader + 数据体。
 * @param data        块数据起始指针（不含 ChunkHeader）
 * @param size        块数据字节数
 * @param cli_pub_key 客户端 ECDH 公钥（二进制，65 字节）
 * @param svr_pri_key 服务端 ECDH 私钥（十六进制字符串）
 * @param output      解码结果追加到此字符串
 */
void DecodeChunkData(char* data,
                     size_t size,
                     const std::string& cli_pub_key,
                     const std::string& svr_pri_key,
                     std::string& output) {
  std::cout << "decode chunk " << size << std::endl;
  // 用服务端私钥 + 客户端公钥还原 ECDH 共享密钥
  std::string svr_pri_key_bin = crypt::HexKeyToBinary(svr_pri_key);
  std::string shared_secret   = crypt::GenECDHSharedSecret(svr_pri_key_bin, cli_pub_key);
  std::unique_ptr<crypt::Crypt> crypt = std::make_unique<crypt::AESCrypt>(shared_secret);

  size_t offset = 0;
  size_t count  = 0;
  while (offset < size) {
    ++count;
    if (count % 1000 == 0) {
      std::cout << "decode item " << count << std::endl;
    }
    // 读取条目头，校验 magic
    ItemHeader* item_header = reinterpret_cast<ItemHeader*>(data + offset);
    if (item_header->magic != ItemHeader::kMagic) {
      throw std::runtime_error("DecodeChunkData: invalid item magic");
      return;
    }
    offset += sizeof(ItemHeader);
    DecodeItemData(data + offset, item_header->size, crypt.get(), output);
    offset += item_header->size;
    output.push_back('\n');
  }
}

/**
 * @brief 解码整个日志文件：按 ChunkHeader 分块，逐块调用 DecodeChunkData，
 *        结果追加写入输出文件。
 * @param input_file_path  加密日志文件路径
 * @param pri_key          服务端 ECDH 私钥（十六进制字符串）
 * @param output_file_path 解码结果输出文件路径
 */
void DecodeFile(const std::string& input_file_path,
                const std::string& pri_key,
                const std::string& output_file_path) {
  auto input = ReadFile(input_file_path);
  if (input.size() < sizeof(ChunkHeader)) {
    throw std::runtime_error("DecodeFile: input file is too small");
    return;
  }
  auto chunk_header = reinterpret_cast<ChunkHeader*>(input.data());
  if (chunk_header->magic != ChunkHeader::kMagic) {
    throw std::runtime_error("DecodeFile: invalid file magic");
    return;
  }

  size_t offset    = 0;
  size_t file_size = input.size();
  std::string output;
  output.reserve(1024 * 1024);

  // 文件由多个 Chunk 顺序拼接，每个 Chunk = ChunkHeader + 数据体
  while (offset < file_size) {
    ChunkHeader* hdr = reinterpret_cast<ChunkHeader*>(input.data() + offset);
    if (hdr->magic != ChunkHeader::kMagic) {
      throw std::runtime_error("DecodeFile: invalid chunk magic");
      return;
    }
    output.clear();
    offset += sizeof(ChunkHeader);
    // pub_key 固定 65 字节（secp256r1 未压缩公钥）
    DecodeChunkData(input.data() + offset, hdr->size,
                    std::string(hdr->pub_key, 65), pri_key, output);
    offset += hdr->size;
    AppendDataToFile(output_file_path, output);
  }
}

int main(int argc, char* argv[]) {
  // 用法：./decode <加密日志文件> <服务端私钥(hex)> <输出文件>
  if (argc != 4) {
    std::cerr << "Usage: ./decode <file_path> <pri_key> <output_file>" << std::endl;
    return 1;
  }
  std::string input_file_path  = argv[1];
  std::string pri_key          = argv[2];
  std::string output_file_path = argv[3];

  try {
    decode_formatter = std::make_unique<DecodeFormatter>();
    decode_formatter->SetPattern("[%l][%D:%S][%p:%t][%F:%f:%#]%v");
    decompress = std::make_unique<logger::compress::ZstdCompress>();
    DecodeFile(input_file_path, pri_key, output_file_path);
  } catch (const std::exception& e) {
    std::cerr << "Decode failed: " << e.what() << std::endl;
    return 1;
  }
  return 0;
}
