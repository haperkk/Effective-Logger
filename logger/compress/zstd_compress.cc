#include "compress/zstd_compress.h"

#include <cstring>

namespace logger {
namespace compress {

ZstdCompress::ZstdCompress() {
  compress_ctx_ = ZSTD_createCCtx();
  // 压缩级别 5：速度与压缩率的平衡点，日志文本重复性高，实测约 80% 压缩率
  ZSTD_CCtx_setParameter(compress_ctx_, ZSTD_c_compressionLevel, 5);
  decompress_ctx_ = ZSTD_createDCtx();
}

ZstdCompress::~ZstdCompress() {
  if (compress_ctx_) {
    ZSTD_freeCCtx(compress_ctx_);
  }
  if (decompress_ctx_) {
    ZSTD_freeDCtx(decompress_ctx_);
  }
}

void ZstdCompress::ResetStream() {
  if (compress_ctx_) {
    // ZSTD_reset_session_only：仅重置会话状态，保留参数（如压缩级别）
    ZSTD_CCtx_reset(compress_ctx_, ZSTD_reset_session_only);
  }
}

void ZstdCompress::ResetDecompressContext_() {
  if (decompress_ctx_) {
    ZSTD_DCtx_reset(decompress_ctx_, ZSTD_reset_session_only);
  }
}

// 通过检查 zstd 帧魔数（小端序 0xFD2FB528）判断数据是否为 zstd 压缩格式
static bool IsZstdCompressed(const void* input, size_t input_size) {
  if (!input || input_size < 4) {
    return false;
  }
  const uint8_t kMagicLE[] = {0x28, 0xb5, 0x2f, 0xfd};
  return memcmp(input, kMagicLE, sizeof(kMagicLE)) == 0;
}

size_t ZstdCompress::Compress(const void* data, size_t size, void* output, size_t output_size) {
  if (!data || size == 0) {
    return 0;
  }
  ZSTD_inBuffer  input_buf  = {data, size, 0};
  ZSTD_outBuffer output_buf = {const_cast<void*>(reinterpret_cast<const void*>(output)), output_size, 0};
  // ZSTD_e_flush：立即输出当前帧，不等待更多输入
  size_t ret = ZSTD_compressStream2(compress_ctx_, &output_buf, &input_buf, ZSTD_e_flush);
  if (ZSTD_isError(ret) != 0) {
    return 0;
  }
  return output_buf.pos;
}

std::string ZstdCompress::Decompress(const void* data, size_t size) {
  if (!data || size == 0) {
    return "";
  }
  // 遇到新的独立帧时重置解压上下文，避免跨帧状态污染
  if (IsZstdCompressed(data, size)) {
    ResetDecompressContext_();
  }
  std::string output;
  output.reserve(10 * 1024);
  ZSTD_inBuffer  input_buf  = {data, size, 0};
  ZSTD_outBuffer output_buf = {const_cast<void*>(reinterpret_cast<const void*>(output.data())),
                               output.capacity(), 0};
  size_t ret = ZSTD_decompressStream(decompress_ctx_, &output_buf, &input_buf);
  if (ZSTD_isError(ret) != 0) {
    return "";
  }
  return std::string(reinterpret_cast<char*>(output_buf.dst), output_buf.pos);
}

size_t ZstdCompress::CompressedBound(size_t input_size) {
  return ZSTD_compressBound(input_size);
}

}  // namespace compress
}  // namespace logger
