#include "compress/zlib_compress.h"

namespace logger {
namespace compress {

// 通过检查 zlib 魔数（前两字节）判断数据是否为 zlib 压缩格式
static bool IsZlibCompressed(const void* input, size_t input_size) {
  if (!input || input_size < 2) {
    return false;
  }
  uint16_t magic = *(const uint16_t*)input;
  // zlib 支持的 CMF+FLG 组合：0x789C（默认）、0x78DA（最佳压缩）、0x785E、0x7801
  return (magic == 0x9c78 || magic == 0xda78 || magic == 0x5e78 || magic == 0x0178);
}

size_t ZlibCompress::Compress(const void* input, size_t input_size,
                              void* output, size_t output_size) {
  if (!input || !output) {
    return 0;
  }
  if (!compress_stream_) {
    return 0;
  }
  compress_stream_->next_in  = (Bytef*)input;
  compress_stream_->avail_in = static_cast<uInt>(input_size);
  compress_stream_->next_out  = (Bytef*)output;
  compress_stream_->avail_out = static_cast<uInt>(output_size);

  int ret = Z_OK;
  do {
    ret = deflate(compress_stream_.get(), Z_SYNC_FLUSH);
    if (ret != Z_OK && ret != Z_BUF_ERROR && ret != Z_STREAM_END) {
      return 0;
    }
  } while (ret == Z_BUF_ERROR);

  return output_size - compress_stream_->avail_out;
}

std::string ZlibCompress::Decompress(const void* input, size_t input_size) {
  if (!input) {
    return "";
  }
  // 遇到新的独立压缩块时重置解压流
  if (IsZlibCompressed(input, input_size)) {
    ResetDecompressStream_();
  }
  if (!decompress_stream_) {
    return "";
  }
  decompress_stream_->next_in  = (Bytef*)input;
  decompress_stream_->avail_in = static_cast<uInt>(input_size);

  std::string output;
  while (decompress_stream_->avail_in > 0) {
    char buffer[4096] = {0};
    decompress_stream_->next_out  = (Bytef*)buffer;
    decompress_stream_->avail_out = sizeof(buffer);
    int ret = inflate(decompress_stream_.get(), Z_SYNC_FLUSH);
    if (ret != Z_OK && ret != Z_STREAM_END) {
      return "";
    }
    output.append(buffer, sizeof(buffer) - decompress_stream_->avail_out);
  }
  return output;
}

void ZlibCompress::ResetStream() {
  compress_stream_ = std::unique_ptr<z_stream, ZStreamDeflateDeleter>(new z_stream());
  compress_stream_->zalloc = Z_NULL;
  compress_stream_->zfree  = Z_NULL;
  compress_stream_->opaque = Z_NULL;
  // Z_BEST_COMPRESSION：最高压缩率，适合日志批量压缩场景
  int32_t ret = deflateInit2(compress_stream_.get(), Z_BEST_COMPRESSION, Z_DEFLATED,
                             MAX_WBITS, MAX_MEM_LEVEL, Z_DEFAULT_STRATEGY);
  if (ret != Z_OK) {
    compress_stream_.reset();
  }
}

void ZlibCompress::ResetDecompressStream_() {
  decompress_stream_ = std::unique_ptr<z_stream, ZStreamInflateDeleter>(new z_stream());
  decompress_stream_->zalloc   = Z_NULL;
  decompress_stream_->zfree    = Z_NULL;
  decompress_stream_->opaque   = Z_NULL;
  decompress_stream_->avail_in = 0;
  decompress_stream_->next_in  = Z_NULL;
  int32_t ret = inflateInit2(decompress_stream_.get(), MAX_WBITS);
  if (ret != Z_OK) {
    decompress_stream_.reset();
  }
}

size_t ZlibCompress::CompressedBound(size_t input_size) {
  // zlib 压缩后最多比原始数据大 10 字节（头部 + 校验）
  return input_size + 10;
}

}  // namespace compress
}  // namespace logger
