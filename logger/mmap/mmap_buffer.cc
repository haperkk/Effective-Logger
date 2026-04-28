#include "mmap/mmap_buffer.h"

#include <string.h>

#include "utils/file_util.h"
#include "utils/sys_util.h"

namespace logger {

// 默认初始映射大小：512KB，足够容纳数百条日志
static constexpr size_t kDefaultCapacity = 512 * 1024;

MMapBuffer::MMapBuffer(fpath file_path)
    : file_path_(std::move(file_path)), handle_(nullptr), capacity_(0) {
  // 若文件已存在（如进程崩溃后重启），以文件大小为基准恢复映射
  size_t file_size = fs::GetFileSize(file_path_);
  size_t dst_size = std::max(file_size, kDefaultCapacity);
  Reserve_(dst_size);
  Init_();
}

MMapBuffer::~MMapBuffer() {
  Sync_();
  Unmap_();
}

void MMapBuffer::Init_() {
  FileHeader* header = Header_();
  if (!header) {
    return;
  }
  // magic 不合法说明是新文件或损坏文件，重置为初始状态
  if (header->magic != FileHeader::kMagic) {
    header->magic = FileHeader::kMagic;
    header->size = 0;
  }
}

void MMapBuffer::Resize(size_t new_size) {
  if (!IsValid_()) {
    return;
  }
  EnsureCapacity_(new_size);
  Header_()->size = new_size;
}

void MMapBuffer::Clear() {
  if (!IsValid_()) {
    return;
  }
  // 仅重置计数，不清除文件内容，避免不必要的写操作
  Header_()->size = 0;
}

uint8_t* MMapBuffer::Data() const {
  if (!IsValid_()) {
    return nullptr;
  }
  // 跳过文件头，返回有效数据区起始地址
  return static_cast<uint8_t*>(handle_) + sizeof(FileHeader);
}

double MMapBuffer::GetRatio() const {
  if (!IsValid_()) {
    return 0.0;
  }
  return static_cast<double>(Size()) / (Capacity_() - sizeof(FileHeader));
}

void MMapBuffer::Push(const void* data, size_t size) {
  if (!IsValid_()) {
    return;
  }
  size_t new_size = Size() + size;
  EnsureCapacity_(new_size);
  memcpy(Data() + Size(), data, size);
  Header_()->size = new_size;
}

size_t MMapBuffer::Size() const {
  if (!IsValid_()) {
    return 0;
  }
  return Header_()->size;
}

MMapBuffer::FileHeader* MMapBuffer::Header_() const {
  if (!handle_) {
    return nullptr;
  }
  if (capacity_ < sizeof(FileHeader)) {
    return nullptr;
  }
  return static_cast<FileHeader*>(handle_);
}

bool MMapBuffer::IsValid_() const {
  FileHeader* header = Header_();
  if (!header) {
    return false;
  }
  return header->magic == FileHeader::kMagic;
}

// 将请求大小向上对齐到系统页大小，避免 mmap 映射非页对齐大小
static size_t AlignToPageSize_(size_t size) {
  size_t page_size = GetPageSize();
  return (size + page_size - 1) / page_size * page_size;
}

void MMapBuffer::Reserve_(size_t new_size) {
  if (new_size <= capacity_) {
    return;
  }
  new_size = AlignToPageSize_(new_size);
  if (new_size == capacity_) {
    return;
  }
  Unmap_();
  TryMap_(new_size);
  capacity_ = new_size;
}

void MMapBuffer::EnsureCapacity_(size_t new_size) {
  // 实际需要的空间 = 有效数据 + 文件头
  size_t real_size = new_size + sizeof(FileHeader);
  if (real_size <= capacity_) {
    return;
  }
  // 按页步进扩容，避免频繁重映射
  auto dst_capacity = capacity_;
  while (dst_capacity < real_size) {
    dst_capacity += GetPageSize();
  }
  Reserve_(dst_capacity);
}

}  // namespace logger
