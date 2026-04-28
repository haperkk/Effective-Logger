#pragma once

#include "compress/compress.h"
#include "third_party/zstd/lib/zstd.h"

namespace logger {
namespace compress {

/**
 * @brief 基于 Zstandard（zstd v1.5.6）的流式压缩实现。
 *
 * 压缩级别默认为 5，在速度与压缩率之间取得平衡（日志文本重复性高，实测压缩率约 80%）。
 * 持有 ZSTD_CCtx（压缩上下文）和 ZSTD_DCtx（解压上下文），支持流式多帧压缩。
 */
class ZstdCompress final : public Compression {
 public:
  ZstdCompress();
  ~ZstdCompress() override;

  size_t Compress(const void* input, size_t input_size,
                  void* output, size_t output_size) override;

  std::string Decompress(const void* data, size_t size) override;

  /** @brief 重置压缩上下文（仅 session），下一帧为独立帧，可单独解压。 */
  void ResetStream() override;

  size_t CompressedBound(size_t input_size) override;

 private:
  /** @brief 重置解压上下文（仅 session），用于处理新的独立压缩帧。 */
  void ResetDecompressContext_();

 private:
  ZSTD_CCtx* compress_ctx_;    ///< 压缩上下文
  ZSTD_DCtx* decompress_ctx_;  ///< 解压上下文
};

}  // namespace compress
}  // namespace logger
