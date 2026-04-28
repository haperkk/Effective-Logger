/**
 * @file test_mmap_buffer.cc
 * @brief MMapBuffer 单元测试
 *
 * 测试覆盖：Push/Size/Clear/Resize/崩溃恢复（重新映射后数据可读）
 */
#include <gtest/gtest.h>
#include <filesystem>
#include <string>

#include "mmap/mmap_buffer.h"  // 重命名后的头文件

namespace fs = std::filesystem;

class MMapBufferTest : public ::testing::Test {
 protected:
  void SetUp() override {
    tmp_path_ = fs::temp_directory_path() / "test_mmap_buffer_tmp";
    fs::remove(tmp_path_);
  }
  void TearDown() override {
    fs::remove(tmp_path_);
  }
  fs::path tmp_path_;
};

// Push 后 Size 应等于写入字节数
TEST_F(MMapBufferTest, PushIncreasesSize) {
  logger::MMapBuffer buf(tmp_path_);
  EXPECT_EQ(buf.Size(), 0u);

  std::string data = "hello";
  buf.Push(data.data(), data.size());
  EXPECT_EQ(buf.Size(), data.size());
}

// 连续 Push 后 Size 累加
TEST_F(MMapBufferTest, MultiplePushAccumulatesSize) {
  logger::MMapBuffer buf(tmp_path_);
  std::string a = "foo", b = "bar";
  buf.Push(a.data(), a.size());
  buf.Push(b.data(), b.size());
  EXPECT_EQ(buf.Size(), a.size() + b.size());
}

// Clear 后 Size 归零
TEST_F(MMapBufferTest, ClearResetsSize) {
  logger::MMapBuffer buf(tmp_path_);
  std::string data = "hello";
  buf.Push(data.data(), data.size());
  buf.Clear();
  EXPECT_EQ(buf.Size(), 0u);
}

// Resize 后 Size 更新，历史数据不丢失
TEST_F(MMapBufferTest, ResizePreservesData) {
  logger::MMapBuffer buf(tmp_path_);
  std::string data = "hello";
  buf.Push(data.data(), data.size());
  size_t old_size = buf.Size();
  buf.Resize(old_size);  // 不缩小，只是重新设置
  EXPECT_EQ(buf.Size(), old_size);
  // 数据内容应一致
  EXPECT_EQ(memcmp(buf.Data(), data.data(), data.size()), 0);
}

// 重新映射后（模拟崩溃恢复）数据仍可读
TEST_F(MMapBufferTest, RemapRestoresData) {
  std::string data = "crash_recovery_test";
  {
    logger::MMapBuffer buf(tmp_path_);
    buf.Push(data.data(), data.size());
    // buf 析构，但文件保留
  }
  // 重新映射
  logger::MMapBuffer buf2(tmp_path_);
  EXPECT_EQ(buf2.Size(), data.size());
  EXPECT_EQ(memcmp(buf2.Data(), data.data(), data.size()), 0);
}

// Empty() 在 Push 前返回 true，Push 后返回 false
TEST_F(MMapBufferTest, EmptyFlag) {
  logger::MMapBuffer buf(tmp_path_);
  EXPECT_TRUE(buf.Empty());
  buf.Push("x", 1);
  EXPECT_FALSE(buf.Empty());
}
