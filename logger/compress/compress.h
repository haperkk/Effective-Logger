#pragma once

#include <memory>
#include <string>

namespace logger {
namespace compress {

/**
 * @brief 压缩算法抽象接口。
 *
 * 支持流式压缩（多次 Compress 共享上下文）和独立帧压缩（ResetStream 后每帧可独立解压）。
 * 实现类：ZstdCompress（高性能，推荐）、ZlibCompress（兼容性备选）。
 */
class Compression {
 public:
  virtual ~Compression() = default;

  /**
   * @brief 压缩一块数据。
   * @param input       输入数据指针
   * @param input_size  输入数据字节数
   * @param output      输出缓冲区指针（调用方分配，大小 >= CompressedBound(input_size)）
   * @param output_size 输出缓冲区字节数
   * @return 实际压缩后字节数；0 表示失败
   */
  virtual size_t Compress(const void* input, size_t input_size,
                          void* output, size_t output_size) = 0;

  /**
   * @brief 返回压缩 input_size 字节数据所需的最大输出缓冲区大小。
   *        调用方应以此分配输出缓冲区，保证 Compress 不越界。
   */
  virtual size_t CompressedBound(size_t input_size) = 0;

  /**
   * @brief 解压数据，返回原始字节串。
   * @param data  压缩数据指针
   * @param size  压缩数据字节数
   * @return 解压后的原始数据；失败返回空串
   */
  virtual std::string Decompress(const void* data, size_t size) = 0;

  /**
   * @brief 重置压缩流上下文，使下一次 Compress 产生独立的压缩帧。
   *        每次切换日志文件段时调用，保证 decoder 可从任意段独立解压。
   */
  virtual void ResetStream() = 0;
};

}  // namespace compress
}  // namespace logger
