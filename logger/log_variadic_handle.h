#pragma once

#include "log_handle.h"

namespace logger {

/**
 * @brief 支持 fmt 格式化字符串的日志句柄，继承自 LogHandle。
 *
 * 在 LogHandle 的基础上增加了模板化的 Log() 重载，
 * 接受 fmt::format_string 并在内部完成格式化，避免调用方手动拼接字符串。
 * 宏 API（EXT_LOG_INFO 等）通过 LogFactory 持有此类实例。
 */
class VariadicLogHandle : public LogHandle {
 public:
  using LogHandle::LogHandle;

  /** @brief 带源码位置的格式化日志接口。 */
  template <typename... Args>
  void Log(SourceLocation loc, LogLevel lvl, fmt::format_string<Args...> fmt, Args&&... args) {
    Log_(loc, lvl, fmt, std::forward<Args>(args)...);
  }

  /** @brief 不带源码位置的格式化日志接口（位置留空）。 */
  template <typename... Args>
  void Log(LogLevel lvl, fmt::format_string<Args...> fmt, Args&&... args) {
    Log(SourceLocation{}, lvl, fmt, std::forward<Args>(args)...);
  }

 private:
  /** @brief 实际格式化并分发：先用 fmt 格式化到栈缓冲区，再构造 LogMsg 分发给 Sink。 */
  template <typename... Args>
  void Log_(SourceLocation loc, LogLevel lvl, fmt::basic_string_view<char> fmt, Args&&... args) {
    if (!ShouldLog_(lvl)) {
      return;
    }
    fmt::basic_memory_buffer<char, 256> buf;
    fmt::detail::vformat_to(buf, fmt, fmt::make_format_args(std::forward<Args>(args)...));
    LogMsg msg(loc, lvl, StringView(buf.data(), buf.size()));
    LogHandle::Log_(msg);
  }
};

}  // namespace logger
