#pragma once

#include <filesystem>
#include <memory>

namespace logger {

/**
 * @brief 基于内存映射文件（mmap）的缓冲区。
 *
 * 将一个文件映射到进程虚拟地址空间，提供零拷贝的顺序写入能力。
 * 文件头存储 magic 校验值和有效数据长度，进程崩溃后重新映射可恢复数据。
 *
 * 线程安全：不保证，调用方需自行加锁。
 */
class MMapBuffer {
 public:
  using fpath = std::filesystem::path;

  /**
   * @brief 构造并映射指定路径的文件。若文件已存在则恢复其中的有效数据。
   * @param file_path 映射文件路径
   */
  explicit MMapBuffer(fpath file_path);

  /** @brief 析构时同步数据到磁盘并解除内存映射。 */
  ~MMapBuffer();

  MMapBuffer(const MMapBuffer&) = delete;
  MMapBuffer& operator=(const MMapBuffer&) = delete;

  /**
   * @brief 将有效数据长度设置为 new_size，必要时扩容映射区域。
   * @param new_size 新的有效数据字节数
   */
  void Resize(size_t new_size);

  /** @brief 返回有效数据区起始指针（跳过文件头）。 */
  uint8_t* Data() const;

  /** @brief 返回当前有效数据字节数。 */
  size_t Size() const;

  /** @brief 将有效数据长度归零（不清除文件内容，仅重置计数）。 */
  void Clear();

  /**
   * @brief 向缓冲区末尾追加数据，必要时自动扩容。
   * @param data  数据指针
   * @param size  数据字节数
   */
  void Push(const void* data, size_t size);

  /**
   * @brief 返回有效数据占可用容量的比例（0.0 ~ 1.0）。
   *        用于判断是否需要触发主从缓冲区交换。
   */
  double GetRatio() const;

  /** @brief 缓冲区是否为空（有效数据长度为 0）。 */
  bool Empty() const { return Size() == 0; }

 private:
  /**
   * @brief 文件头结构，存储在映射文件的起始位置。
   *
   * magic 用于校验文件是否由本系统写入；
   * size  记录有效数据字节数，进程重启后据此恢复写入位置。
   */
  struct FileHeader {
    static constexpr uint32_t kMagic = 0xdeadbeef;
    uint32_t magic = kMagic;
    uint32_t size;
  };

 private:
  /** @brief 将映射区域扩容到至少 new_size 字节（按页对齐）。 */
  void Reserve_(size_t new_size);

  /** @brief 确保映射区域能容纳 new_size 字节的有效数据（含文件头）。 */
  void EnsureCapacity_(size_t new_size);

  size_t Capacity_() const noexcept { return capacity_; }

  /** @brief 创建文件并建立内存映射，返回是否成功。 */
  bool TryMap_(size_t capacity);

  /** @brief 解除当前内存映射。 */
  void Unmap_();

  /** @brief 将映射区域的脏页强制刷回磁盘（用于关键数据持久化）。 */
  void Sync_();

  /** @brief 检查文件头 magic 是否合法。 */
  bool IsValid_() const;

  /** @brief 返回文件头指针。 */
  FileHeader* Header_() const;

  /** @brief 初始化文件头：若 magic 不合法则重置为初始状态。 */
  void Init_();

 private:
  fpath   file_path_;  ///< 映射文件路径
  void*   handle_;     ///< 映射区域起始地址（含文件头）
  size_t  capacity_;   ///< 当前映射区域总字节数（含文件头）
};

}  // namespace logger
