#pragma once

#include <atomic>
#include <cstdint>
#include <initializer_list>
#include <memory>
#include <string>
#include <vector>

#include "log_common.h"
#include "log_msg.h"

namespace logger {

class LogSink;
using LogSinkPtr     = std::shared_ptr<LogSink>;
using LogSinkPtrList = std::initializer_list<LogSinkPtr>;

/**
 * @brief 日志句柄，管理一组 Sink 并按日志级别过滤分发。
 *
 * 每个 LogHandle 持有一个 Sink 列表，调用 Log() 时将消息分发给所有 Sink。
 * 级别过滤在 ShouldLog_() 中完成，低于当前级别的消息直接丢弃。
 *
 * 线程安全：level_ 使用 atomic，Sink 列表在构造后不可变，Log() 可并发调用。
 */
class LogHandle {
 public:
  /** @brief 从 Sink 列表构造，初始级别为 Info。 */
  explicit LogHandle(LogSinkPtrList sinks);

  /** @brief 从单个 Sink 构造。 */
  explicit LogHandle(LogSinkPtr sink);

  template <typename It>
  LogHandle(It begin, It end) : LogHandle(LogSinkPtrList(begin, end)) {}

  ~LogHandle() = default;

  LogHandle(const LogHandle&) = delete;
  LogHandle& operator=(const LogHandle&) = delete;

  /** @brief 设置最低输出级别，低于此级别的日志将被丢弃。 */
  void SetLevel(LogLevel level);

  /** @brief 获取当前最低输出级别。 */
  LogLevel GetLevel() const;

  /** @brief 格式化并分发一条日志（含源码位置信息）。 */
  void Log(LogLevel level, SourceLocation loc, StringView message);

 protected:
  /** @brief 判断该级别是否应输出（级别 >= 阈值 且 Sink 列表非空）。 */
  bool ShouldLog_(LogLevel level) const noexcept { return level >= level_ && !sinks_.empty(); }

  /** @brief 将已构造好的 LogMsg 分发给所有 Sink。 */
  void Log_(const LogMsg& log_msg);

 private:
  std::atomic<LogLevel>    level_;   ///< 当前最低输出级别（原子，支持运行时修改）
  std::vector<LogSinkPtr>  sinks_;   ///< Sink 列表，构造后不可变
};

}  // namespace logger
