/**
 * @file test_compression.cc
 * @brief ZstdCompress / ZlibCompress 单元测试
 *
 * 测试覆盖：压缩+解压回环一致、CompressedBound 足够大、ResetStream 后可独立解压
 */
#include <gtest/gtest.h>
#include <string>
#include <vector>

#include "compress/zstd_compress.h"
#include "compress/zlib_compress.h"

namespace {

// 对任意 Compression 实现执行通用测试
void RunCompressionRoundTripTests(logger::compress::Compression& codec) {
  // 普通文本：高重复性，压缩效果好
  std::string text(1024, 'a');
  text += "hello world hello world hello world";

  size_t bound = codec.CompressedBound(text.size());
  ASSERT_GT(bound, 0u);

  std::vector<char> compressed(bound);
  size_t compressed_size = codec.Compress(text.data(), text.size(),
                                          compressed.data(), compressed.size());
  ASSERT_GT(compressed_size, 0u);
  ASSERT_LE(compressed_size, bound);

  std::string decompressed = codec.Decompress(compressed.data(), compressed_size);
  EXPECT_EQ(decompressed, text);
}

}  // namespace

// ---- ZstdCompress ----

TEST(ZstdCompressTest, RoundTripNormalText) {
  logger::compress::ZstdCompress codec;
  RunCompressionRoundTripTests(codec);
}

TEST(ZstdCompressTest, RoundTripEmptyInput) {
  logger::compress::ZstdCompress codec;
  // 空输入应返回 0，不崩溃
  std::vector<char> out(64);
  size_t sz = codec.Compress(nullptr, 0, out.data(), out.size());
  EXPECT_EQ(sz, 0u);
}

TEST(ZstdCompressTest, CompressedBoundIsAtLeastInputSize) {
  logger::compress::ZstdCompress codec;
  size_t input_size = 1024;
  EXPECT_GE(codec.CompressedBound(input_size), input_size);
}

// ResetStream 后新的压缩帧可以独立解压（不依赖前一帧的字典状态）
TEST(ZstdCompressTest, ResetStreamAllowsIndependentDecompression) {
  logger::compress::ZstdCompress codec;
  std::string text = "independent frame test data";

  size_t bound = codec.CompressedBound(text.size());
  std::vector<char> buf1(bound), buf2(bound);

  codec.Compress(text.data(), text.size(), buf1.data(), buf1.size());
  codec.ResetStream();
  size_t sz2 = codec.Compress(text.data(), text.size(), buf2.data(), buf2.size());
  ASSERT_GT(sz2, 0u);

  // 第二帧应可独立解压
  std::string result = codec.Decompress(buf2.data(), sz2);
  EXPECT_EQ(result, text);
}

// ---- ZlibCompress ----

TEST(ZlibCompressTest, RoundTripNormalText) {
  logger::compress::ZlibCompress codec;
  RunCompressionRoundTripTests(codec);
}

TEST(ZlibCompressTest, CompressedBoundIsAtLeastInputSize) {
  logger::compress::ZlibCompress codec;
  size_t input_size = 512;
  EXPECT_GE(codec.CompressedBound(input_size), input_size);
}
