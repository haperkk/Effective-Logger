/**
 * @file test_formatter.cc
 * @brief ProtobufFormatter 单元测试
 *
 * 测试覆盖：
 *   - Format 输出可被 Protobuf 解析
 *   - 各字段值与 LogMsg 一致（level/pid/tid/file/func/log_info）
 */
#include <gtest/gtest.h>
#include <string>

#include "formatter/protobuf_formatter.h"  // 重命名后的头文件
#include "log_msg.h"
#include "log_common.h"
#include "effective_msg.pb.h"

TEST(ProtobufFormatterTest, FormatProducesValidProtobuf) {
  logger::ProtobufFormatter formatter;
  logger::SourceLocation loc("test_file.cc", 42, "TestFunction");
  logger::LogMsg msg(loc, logger::LogLevel::kInfo, "hello world");

  logger::MemoryBuf buf;
  formatter.Format(msg, &buf);

  ASSERT_FALSE(buf.empty());

  EffectiveMsg proto_msg;
  ASSERT_TRUE(proto_msg.ParseFromArray(buf.data(), static_cast<int>(buf.size())));

  EXPECT_EQ(proto_msg.level(), static_cast<int>(logger::LogLevel::kInfo));
  EXPECT_EQ(proto_msg.log_info(), "hello world");
  EXPECT_EQ(proto_msg.line(), 42);
  EXPECT_EQ(proto_msg.file_name(), "test_file.cc");
  EXPECT_EQ(proto_msg.func_name(), "TestFunction");
  EXPECT_GT(proto_msg.timestamp(), 0);
  EXPECT_GT(proto_msg.pid(), 0);
}

TEST(ProtobufFormatterTest, FormatDifferentLevels) {
  logger::ProtobufFormatter formatter;
  logger::LogMsg msg(logger::LogLevel::kError, "error message");

  logger::MemoryBuf buf;
  formatter.Format(msg, &buf);

  EffectiveMsg proto_msg;
  ASSERT_TRUE(proto_msg.ParseFromArray(buf.data(), static_cast<int>(buf.size())));
  EXPECT_EQ(proto_msg.level(), static_cast<int>(logger::LogLevel::kError));
  EXPECT_EQ(proto_msg.log_info(), "error message");
}
