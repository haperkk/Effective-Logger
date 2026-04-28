#pragma once

#include <memory>

namespace logger {

class VariadicLogHandle;

/**
 * @brief 全局日志句柄工厂，单例模式。
 *
 * 持有一个 VariadicLogHandle 的共享指针，供宏 API（EXT_LOG_INFO 等）
 * 通过 GetLogHandle() 获取并调用。
 * 使用前需调用 SetLogHandle() 注册一个已配置好 Sink 的 handle。
 */
class LogFactory {
 public:
  LogFactory(const LogFactory&) = delete;
  LogFactory& operator=(const LogFactory&) = delete;

  /** @brief 获取单例实例。 */
  static LogFactory& Instance();

  /** @brief 获取当前注册的日志句柄，未注册时返回 nullptr。 */
  VariadicLogHandle* GetLogHandle();

  /** @brief 注册全局日志句柄，替换之前的注册（线程不安全，应在启动时调用）。 */
  void SetLogHandle(std::shared_ptr<VariadicLogHandle> log_handle);

 private:
  LogFactory();

 private:
  std::shared_ptr<VariadicLogHandle> log_handle_;  ///< 全局日志句柄
};

}  // namespace logger
