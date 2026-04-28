#include "formatter/protobuf_formatter.h"

#include <chrono>

#include "effective_msg.pb.h"
#include "utils/sys_util.h"

namespace logger {

void ProtobufFormatter::Format(const LogMsg& msg, MemoryBuf* dest) {
  EffectiveMsg proto_msg;

  // 填充结构化元数据字段
  proto_msg.set_level(static_cast<int>(msg.level));
  proto_msg.set_timestamp(
      std::chrono::duration_cast<std::chrono::milliseconds>(
          std::chrono::system_clock::now().time_since_epoch())
          .count());
  proto_msg.set_pid(static_cast<int32_t>(GetProcessId()));
  proto_msg.set_tid(static_cast<int32_t>(GetThreadId()));
  proto_msg.set_line(msg.location.line);
  proto_msg.set_file_name(msg.location.file_name.data(), msg.location.file_name.size());
  proto_msg.set_func_name(msg.location.func_name.data(), msg.location.func_name.size());
  proto_msg.set_log_info(msg.message.data(), msg.message.size());

  // 序列化为二进制，dest 被 resize 到精确大小
  size_t len = proto_msg.ByteSizeLong();
  dest->resize(len);
  proto_msg.SerializeToArray(dest->data(), static_cast<int>(len));
}

}  // namespace logger
