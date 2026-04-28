#pragma once

#include "formatter/formatter.h"

namespace logger {

/**
 * @brief 基于 Protobuf 的日志格式化器。
 *
 * 将 LogMsg 序列化为 EffectiveMsg（Protobuf 二进制格式），
 * 携带 level、timestamp（ms）、pid、tid、line、file_name、func_name、log_info。
 *
 * 相比纯文本格式，Protobuf 序列化体积更小、解析更快、字段扩展向后兼容。
 */
class ProtobufFormatter : public Formatter {
 public:
  /**
   * @brief 将 LogMsg 序列化为 Protobuf 二进制，写入 dest。
   * @param msg   待格式化的日志消息
   * @param dest  输出缓冲区（会被 resize 到序列化后的大小）
   */
  void Format(const LogMsg& msg, MemoryBuf* dest) override;
};

// 向后兼容别名，避免破坏已有引用
using EffectiveFormatter = ProtobufFormatter;

}  // namespace logger
