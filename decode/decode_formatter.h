#pragma once

#include <string>

#include "effective_msg.pb.h"

/**
 * @brief 日志解码格式化器，将 EffectiveMsg（Protobuf 消息）转换为可读文本。
 *
 * 支持自定义输出模式（pattern），通过 SetPattern() 指定格式字符串，
 * 格式占位符说明：
 *   %l  日志级别（V/D/I/W/E/F）
 *   %D  时间戳（日期时间，格式 YYYY-MM-DD HH:MM:SS）
 *   %S  时间戳（秒）
 *   %M  时间戳（毫秒）
 *   %p  进程 ID
 *   %t  线程 ID
 *   %#  源码行号
 *   %F  源文件名
 *   %f  函数名
 *   %v  日志内容
 *
 * 示例：SetPattern("[%l][%D:%S][%p:%t][%F:%f:%#]%v")
 */
class DecodeFormatter {
 public:
  /** @brief 设置输出格式模式，解析占位符并编译为格式化器链。 */
  void SetPattern(const std::string& pattern);

  /** @brief 将一条 EffectiveMsg 按当前模式格式化，结果追加到 dest。 */
  void Format(const EffectiveMsg& msg, std::string& dest);
};
