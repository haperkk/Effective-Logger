#pragma once

#include "log_common.h"
#include "log_msg.h"

namespace logger {

/**
 * @brief 日志格式化器抽象接口。
 *
 * 负责将 LogMsg 转换为字节流写入 MemoryBuf，供 Sink 后续压缩/加密/写盘。
 * 实现类：ProtobufFormatter（Protobuf 二进制）、DefaultFormatter（纯文本）。
 */
class Formatter {
 public:
  virtual ~Formatter() = default;

  /**
   * @brief 将日志消息格式化并写入目标缓冲区。
   * @param msg   待格式化的日志消息
   * @param dest  输出缓冲区（实现类负责 resize）
   */
  virtual void Format(const LogMsg& msg, MemoryBuf* dest) = 0;
};

}  // namespace logger
