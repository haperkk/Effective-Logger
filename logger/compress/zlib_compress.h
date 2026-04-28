#pragma once

#include "compress/compress.h"
#include "third_party/zlib/include/zlib.h"

namespace logger {
namespace compress {

/** @brief RAII 删除器：析构时调用 deflateEnd 释放 zlib 压缩流资源。 */
struct ZStreamDeflateDeleter {
  void operator()(z_stream* stream) {
    if (stream) {
      deflateEnd(stream);
      delete stream;
    }
  }
};

/** @brief RAII 删除器：析构时调用 inflateEnd 释放 zlib 解压流资源。 */
struct ZStreamInflateDeleter {
  void operator()(z_stream* stream) {
    if (stream) {
      inflateEnd(stream);
      delete stream;
    }
  }
};

/**
 * @brief 基于 zlib（v1.2.13）的压缩实现。
 *
 * 作为 ZstdCompress 的备选方案，适合需要与老系统（Python zlib、Java GZIPOutputStream）
 * 互操作的场景。压缩率略低于 Zstd，速度也较慢。
 */
class ZlibCompress final : public Compression {
 public:
  ZlibCompress() { ResetStream(); }
  ~ZlibCompress() override = default;

  size_t Compress(const void* input, size_t input_size,
                  void* output, size_t output_size) override;

  std::string Decompress(const void* data, size_t size) override;

  void ResetStream() override;

  size_t CompressedBound(size_t input_size) override;

 private:
  /** @brief 重置解压流，用于处理新的独立压缩块。 */
  void ResetDecompressStream_();

 private:
  std::unique_ptr<z_stream, ZStreamDeflateDeleter> compress_stream_;    ///< 压缩流
  std::unique_ptr<z_stream, ZStreamInflateDeleter> decompress_stream_;  ///< 解压流
};

}  // namespace compress
}  // namespace logger
