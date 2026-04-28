/**
 * @file test_async_file_sink.cc
 * @brief AsyncFileSink 集成测试
 */
#include <gtest/gtest.h>
#include <chrono>
#include <filesystem>
#include <string>

#include "context/context.h"
#include "crypt/crypt.h"
#include "log_msg.h"
#include "sinks/async_file_sink.h"

namespace fs = std::filesystem;

class AsyncFileSinkTest : public ::testing::Test {
 protected:
  void SetUp() override {
    test_dir_ = fs::temp_directory_path() / "logger_sink_test";
    fs::remove_all(test_dir_);
    fs::create_directories(test_dir_);

    auto svr = logger::crypt::GenECDHKey();
    svr_pub_hex_ = logger::crypt::BinaryKeyToHex(std::get<1>(svr));
  }

  void TearDown() override { fs::remove_all(test_dir_); }

  logger::AsyncFileSink::Conf MakeConf(const std::string& prefix) {
    logger::AsyncFileSink::Conf conf;
    conf.dir         = test_dir_;
    conf.prefix      = prefix;
    conf.pub_key     = svr_pub_hex_;
    conf.single_size = logger::megabytes{4};
    conf.total_size  = logger::megabytes{100};
    return conf;
  }

  fs::path    test_dir_;
  std::string svr_pub_hex_;
};

// Flush 后目录下应生成 .log 文件
TEST_F(AsyncFileSinkTest, FlushCreatesLogFile) {
  static const std::string kMsg = "hello world";
  {
    logger::AsyncFileSink sink(MakeConf("test"));
    sink.Log(logger::LogMsg(logger::LogLevel::kInfo, kMsg));
    sink.Flush();
  }

  bool found = false;
  for (auto& p : fs::directory_iterator(test_dir_)) {
    if (p.path().extension() == ".log") {
      found = true;
      EXPECT_GT(fs::file_size(p.path()), 0u);
    }
  }
  EXPECT_TRUE(found) << "No .log file created after Flush()";
}

// 写入多条日志后文件总大小应大于 0
TEST_F(AsyncFileSinkTest, MultipleLogsProduceLargerFile) {
  {
    logger::AsyncFileSink sink(MakeConf("multi"));
    for (int i = 0; i < 20; ++i) {
      std::string text = "log entry " + std::to_string(i);
      sink.Log(logger::LogMsg(logger::LogLevel::kInfo, text));
    }
    sink.Flush();
  }

  uintmax_t total = 0;
  for (auto& p : fs::directory_iterator(test_dir_)) {
    if (p.path().extension() == ".log") {
      total += fs::file_size(p.path());
    }
  }
  EXPECT_GT(total, 0u);
}
