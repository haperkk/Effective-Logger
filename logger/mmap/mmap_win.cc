#include "mmap/mmap_buffer.h"

#include <windows.h>

namespace logger {

// RAII 包装 Windows HANDLE，析构时自动调用 CloseHandle
class WinHandleDeleter {
 public:
  void operator()(HANDLE h) {
    if (h != NULL && h != INVALID_HANDLE_VALUE)
      CloseHandle(h);
  }
};

using WinHandlePtr = std::unique_ptr<std::remove_pointer_t<HANDLE>, WinHandleDeleter>;

bool MMapBuffer::TryMap_(size_t capacity) {
  // 打开或创建文件（OPEN_ALWAYS：存在则打开，不存在则创建）
  WinHandlePtr file_handle(CreateFileW(file_path_.wstring().c_str(),
                                       GENERIC_READ | GENERIC_WRITE,
                                       0, NULL,
                                       OPEN_ALWAYS,
                                       FILE_ATTRIBUTE_NORMAL, NULL));
  if (file_handle.get() == INVALID_HANDLE_VALUE) {
    return false;
  }

  // 创建文件映射对象，PAGE_READWRITE 允许读写
  WinHandlePtr file_mapping_handle;
  file_mapping_handle.reset(
      CreateFileMapping(file_handle.get(), NULL, PAGE_READWRITE, 0, (DWORD)capacity, NULL));
  if (!file_mapping_handle.get()) {
    return false;
  }

  // 将文件映射到进程虚拟地址空间
  handle_ = MapViewOfFile(file_mapping_handle.get(), FILE_MAP_ALL_ACCESS, 0, 0, capacity);
  return handle_ != NULL;
}

void MMapBuffer::Unmap_() {
  if (handle_) {
    UnmapViewOfFile(handle_);
  }
  handle_ = NULL;
}

void MMapBuffer::Sync_() {
  // FlushViewOfFile 将脏页写回磁盘，保证数据持久化
  if (handle_) {
    FlushViewOfFile(handle_, capacity_);
  }
}

}  // namespace logger
