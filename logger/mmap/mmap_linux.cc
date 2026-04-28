#include "mmap/mmap_buffer.h"

#include <fcntl.h>
#include <sys/mman.h>
#include <unistd.h>

#include "defer.h"

namespace logger {

bool MMapBuffer::TryMap_(size_t capacity) {
  // O_CREAT：文件不存在时创建；S_IRWXU：所有者可读写执行
  int fd = open(file_path_.string().c_str(), O_RDWR | O_CREAT, S_IRWXU);
  // RAII：无论后续是否成功，函数返回时都关闭 fd
  LOG_DEFER {
    if (fd != -1) {
      close(fd);
    }
  };

  if (fd == -1) {
    return false;
  }
  // 预分配文件大小，mmap 要求文件大小 >= 映射大小
  ftruncate(fd, capacity);

  // MAP_SHARED：写入立即反映到文件（page cache），进程崩溃后数据不丢失
  handle_ = mmap(NULL, capacity, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
  return handle_ != MAP_FAILED;
}

void MMapBuffer::Unmap_() {
  if (handle_) {
    munmap(handle_, capacity_);
  }
  handle_ = NULL;
}

void MMapBuffer::Sync_() {
  // MS_SYNC：同步刷盘，调用返回后数据已写入磁盘
  if (handle_) {
    msync(handle_, capacity_, MS_SYNC);
  }
}

}  // namespace logger
