# Effective Logger — 项目概览

高性能 C++ 日志库，目标吞吐量 100K+ 条/秒，支持压缩、加密和跨平台（Windows / Linux）。

---

## 快速上手

```cpp
// 1. 创建 Sink（高性能文件 Sink）
logger::AsyncFileSink::Conf conf;
conf.dir         = "./logs";
conf.prefix      = "myapp";
conf.pub_key     = "<服务端 ECDH 公钥 hex>";
conf.single_size = logger::megabytes{4};
conf.total_size  = logger::megabytes{100};
auto sink = std::make_shared<logger::AsyncFileSink>(conf);

// 2. 创建 Handle 并注册到全局工厂
auto handle = std::make_shared<logger::VariadicLogHandle>(sink);
EXT_LOGGER_INIT(handle);

// 3. 写日志
EXT_LOG_INFO("hello {}", "world");
EXT_LOG_ERROR("error code: {}", 42);

// 4. 程序退出前 Flush
sink->Flush();
```

---

## 数据流

```
Log 调用
  → VariadicLogHandle::Log()   (fmt 格式化)
  → LogHandle::Log_()          (分发给 Sink 列表)
  → AsyncFileSink::Log()
      → ProtobufFormatter      (序列化为 Protobuf 二进制)
      → ZstdCompress           (流式压缩，~80% 压缩率)
      → AESCrypt               (AES-CBC 加密)
      → MMapBuffer (master)    (零拷贝写入 mmap 缓冲区)
  → [master 使用率 > 80%]
      → 原子交换 master/slave
      → 后台 Strand 线程将 slave 刷盘
          → ChunkHeader + ItemHeader + 数据体 → .log 文件
```

---

## 目录结构

```
effective-logger/
├── logger/                  # 库核心
│   ├── log_handle.h/cc      # LogHandle：Sink 管理 + 级别过滤
│   ├── log_variadic_handle.h# VariadicLogHandle：fmt 格式化扩展
│   ├── log_factory.h/cc     # LogFactory：全局单例句柄注册
│   ├── log_msg.h/cc         # LogMsg：日志消息结构体
│   ├── logger.h             # 宏 API：EXT_LOG_INFO / LOG_LOGGER_* 等
│   ├── sinks/
│   │   ├── sink.h           # LogSink 抽象接口
│   │   ├── async_file_sink.h/cc  # 高性能文件 Sink（双缓冲 + 压缩 + 加密）
│   │   └── console_sink.h/cc    # 控制台 Sink（调试用）
│   ├── formatter/
│   │   ├── formatter.h      # Formatter 抽象接口
│   │   ├── protobuf_formatter.h/cc  # Protobuf 二进制格式化器
│   │   └── default_formatter.h/cc  # 纯文本格式化器
│   ├── compress/
│   │   ├── compress.h       # Compression 抽象接口
│   │   ├── zstd_compress.h/cc   # Zstd 压缩（推荐，速度快）
│   │   └── zlib_compress.h/cc   # Zlib 压缩（兼容性备选）
│   ├── crypt/
│   │   ├── crypt.h          # Crypt 抽象接口 + ECDH 工具函数
│   │   ├── aes_crypt.h/cc   # AES-CBC 加密实现
│   │   └── crypt.cc         # ECDH 密钥生成 / 共享密钥计算
│   ├── mmap/
│   │   ├── mmap_buffer.h/cc # MMapBuffer：内存映射缓冲区（崩溃恢复）
│   │   ├── mmap_win.cc      # Windows 平台实现
│   │   └── mmap_linux.cc    # Linux 平台实现
│   ├── context/
│   │   ├── thread_pool.h/cc # ThreadPool：固定大小线程池
│   │   ├── executor.h/cc    # Executor：Strand 调度 + 延迟/周期任务
│   │   └── context.h/cc     # Context：全局 Executor 单例 + 宏 API
│   └── proto/
│       └── effective_msg.proto  # 日志消息 Protobuf 定义（构建时生成 .pb.cc）
├── decode/                  # 独立解码工具
│   ├── decode.cc            # main：读文件 → 解密 → 解压 → 格式化输出
│   └── decode_formatter.h/cc    # DecodeFormatter：自定义 pattern 格式化
├── example/                 # 使用示例
│   ├── logger_example.cc    # 直接使用 LogHandle
│   └── macro_logger_example.cc  # 使用宏 API
├── test/                    # 单元测试（Google Test）
│   ├── test_mmap_buffer.cc
│   ├── test_compression.cc
│   ├── test_crypt.cc
│   ├── test_formatter.cc
│   ├── test_thread_pool.cc
│   └── test_async_file_sink.cc
└── script/
    ├── build_windows.py     # Windows 构建脚本（VS 2022）
    └── build_linux.py       # Linux 构建脚本
```

---

## 核心模块详解

### AsyncFileSink — 双缓冲异步文件写入

- **双缓冲**：`master_cache_`（写入）和 `slave_cache_`（刷盘）通过原子交换解耦生产者与 I/O。
- **触发条件**：master 使用率超过 80% 时自动触发交换 + 后台刷盘。
- **文件轮转**：单文件超过 `single_size` 时新建文件；总占用超过 `total_size` 时按时间淘汰最旧文件。
- **崩溃恢复**：MMapBuffer 文件头记录有效数据长度，重启时自动恢复未刷盘数据。

### MMapBuffer — 内存映射缓冲区

- 文件头（`FileHeader`）存储 magic + 有效数据长度，进程崩溃后重新映射可恢复数据。
- 容量按系统页大小对齐，不足时自动扩容（`Reserve_`）。
- 析构时调用 `Sync_()` + `Unmap_()` 保证数据落盘。

### Executor — Strand 调度器

- 每个 `TaskRunnerTag` 对应一个单线程 `ThreadPool`（即 Strand），保证同 tag 任务串行执行。
- `DelayedTaskScheduler` 维护优先队列，到期后将任务投递到目标 Strand（而非在 timer 线程直接执行）。
- 宏 API：`POST_TASK(tag, fn)`、`WAIT_TASK_IDLE(tag)`、`POST_REPEATED_TASK(tag, fn, delta, n)`。

### 加密方案

- **密钥协商**：ECDH（secp256r1），客户端生成临时密钥对，与服务端公钥计算共享密钥。
- **加密算法**：AES-CBC，共享密钥作为 AES 密钥材料。
- **解密**：使用服务端私钥 + 日志文件中存储的客户端公钥还原共享密钥，再解密。

---

## 构建

```bash
# Windows（需要 Visual Studio 2022）
python script/build_windows.py           # 仅构建库和示例
python script/build_windows.py --test    # 同时构建单元测试

# Linux
python script/build_linux.py
```

构建产物：
- `logger`（静态库）
- `logger_example`、`macro_logger_example`（示例可执行文件）
- `decoder`（解码工具）
- `logger_tests`（单元测试，仅 `--test` 时生成）

---

## 解码日志文件

```bash
./decoder <加密日志文件.log> <服务端私钥hex> <输出文件.txt>
```

输出格式由 `DecodeFormatter::SetPattern()` 控制，默认：`[%l][%D:%S][%p:%t][%F:%f:%#]%v`

---

## 依赖（均 vendored 在 `logger/third_party/`）

| 库 | 版本 | 用途 |
|---|---|---|
| fmt | 11.0.2 | 格式化字符串（header-only） |
| protobuf | 21.8 | 日志消息序列化 |
| zstd | 1.5.6 | 高性能压缩 |
| zlib | 1.2.13 | 兼容性压缩备选 |
| CryptoPP | 8.9.0 | ECDH + AES 加密 |
| Google Test | 1.14.0 | 单元测试（FetchContent 下载） |
