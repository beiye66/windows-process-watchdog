# Windows Process Watchdog

> 基于 Win32 API 的轻量级进程监控守护工具
> 同时也是一个完整的 Windows 系统编程学习项目, 从 HelloWorld 一步一步搭到最终成品

## 功能

- 实时监控指定进程的存活状态 (每秒轮询, 状态变化即落盘记录)
- 每个被监控进程独立 worker 线程, 线程数可扩展
- 命名管道命令接口, 支持外部客户端发送 `status` / `shutdown` 命令
- 线程安全日志模块, 同时输出到文件和控制台
- 支持 `Ctrl+C` 或 pipe 命令两种方式优雅退出, 无资源泄漏

## 架构

![architecture](docs/architecture.png)

主进程 `watchdog.exe` 启动后:

- **N 个 Monitor 线程** — 每个负责一个目标进程的状态轮询
- **1 个 Pipe 服务线程** — 监听命名管道, 接收外部命令
- **主线程** — 等所有 worker 退出后清理资源

所有线程共享一个 Manual-Reset Event (`g_shutdownEvent`) 作为关闭广播信号。
`Ctrl+C` handler 和 Pipe 服务线程 (收到 `shutdown` 命令时) 都可触发该 Event,
所有 Monitor 线程在 `WaitForSingleObject(event, timeout)` 处响应退出。

## 技术亮点

| 模块 | 用到的 API | 设计点 |
|---|---|---|
| 进程枚举 | `CreateToolhelp32Snapshot` / `Process32FirstW` | 快照模式保证遍历一致性 |
| 多线程 | `CreateThread` + `WaitForMultipleObjects` | join 模式确保资源安全释放 |
| 互斥同步 | `CRITICAL_SECTION` | 用户态实现, 比 Mutex 快, 进程内最佳选择 |
| 通知同步 | `CreateEventW` + `SetEvent` | Manual-Reset 实现 1 对 N 广播 |
| IPC | `CreateNamedPipeW` (OVERLAPPED) + `CreateFileW` | 异步 `ConnectNamedPipe` 可被 shutdown 打断 |
| 文件 I/O | `CreateFileW` (`FILE_APPEND_DATA` + `FILE_SHARE_READ`) | 追加写, 允许日志被其他进程并发读取 |
| 控制台事件 | `SetConsoleCtrlHandler` | 拦截 `Ctrl+C` 触发优雅退出 |

## 项目结构

```
WIN-Project/
├── README.md
├── .gitignore
├── docs/
│   └── architecture.png
├── lesson01_hello_winapi/      // 第一个 WinAPI 程序
├── lesson02_handle/            // HANDLE 概念
├── lesson03_enum_processes/    // 进程枚举
├── lesson04_create_process/    // CreateProcess + Wait
├── lesson05_threads/           // 多线程基础
├── lesson05b_still_active/     // STILL_ACTIVE 陷阱
├── lesson06_critical_section/  // 竞态条件 + Critical Section
├── lesson07_event_shutdown/    // Event 优雅关闭
├── lesson08_named_pipe/        // 命名管道 IPC
├── lesson09_file_log/          // 文件 I/O + 日志
└── lesson10_watchdog/          // ★ 整合: Process Watchdog 主项目
    └── watchdog.cpp
```

每个 `lessonXX` 子目录都是一个独立可编译的小程序, 是该模块的最小演示。
`lesson10_watchdog` 把前 9 课的所有模块整合成完整服务。

## 编译

**环境要求**:
- Windows 10 / 11
- Visual Studio Build Tools 2022 或更新 (MSVC + Windows SDK)

**编译主项目** (从 Developer Command Prompt 启动):

```cmd
cd lesson10_watchdog
cl /utf-8 watchdog.cpp /Fewatchdog.exe
```

各 lesson 子目录单独编译:

```cmd
cd lesson03_enum_processes
cl /utf-8 main.cpp
```

`/utf-8` 让 MSVC 按 UTF-8 解析源文件 (解决中文注释在中文 Windows 上的代码页冲突)。

## 使用

**启动监控服务**:

```cmd
watchdog.exe
```

会打印启动信息, 然后进入循环, 状态变化时实时输出到控制台 + 写入 `watchdog.log`。

**外部命令** (另开 cmd 窗口):

```cmd
watchdog.exe cmd status      # 查询状态
watchdog.exe cmd shutdown    # 触发优雅关闭
```

**直接退出**:

在 watchdog 运行的窗口按 `Ctrl+C`, 同样触发优雅关闭流程。

**手动测试状态检测**:

监控启动后, 打开记事本, 1 秒内日志会打印:

```
>>> 状态变化 [notepad.exe]: STOPPED -> RUNNING
```

关闭记事本同样能看到反向变化。

## 关键设计权衡

1. **`WaitForSingleObject(event, timeout)`** — 一个调用同时实现"睡眠"和"可中断", 比 `Sleep(N) + 单独检查标志位` 在收到 shutdown 信号时响应快百毫秒到数百毫秒
2. **日志锁粒度** — 字符串格式化放在临界区外, 只在 `WriteFile` 前 `EnterCriticalSection`, 减少持锁时间, 降低线程竞争
3. **Pipe 异步连接** — `ConnectNamedPipe` 用 OVERLAPPED 模式, 服务线程同时等"新连接"和"关闭信号" (`WaitForMultipleObjects`), 避免阻塞导致无法响应 shutdown
4. **句柄严格关闭** — 进程 / 线程 / Event / Pipe / File 所有 HANDLE 在 owner 退出前 `CloseHandle`, 无泄漏

## 已知限制

- 监控进程列表硬编码在源码 (生产环境应从配置文件或 pipe 命令动态增删)
- 单 worker 单进程模型不适合监控 >64 个目标 (受 `MAXIMUM_WAIT_OBJECTS` 限制), 应改为单 worker 扫快照对比变化
- 命名管道同时只接受 1 个客户端 (用 `PIPE_UNLIMITED_INSTANCES` + 线程池可解)
- 未实现日志文件轮转 (长期运行文件会无限增长)

## 涉及的核心知识点

进程 / 线程模型 · HANDLE 与内核对象 · WinAPI 调用约定 (`W` vs `A`) · 同步原语对比 (Critical Section / Mutex / Event / Semaphore) · 同步 vs 异步 I/O (Overlapped / IOCP 概念) · 编译与链接 (`.lib` / `.dll` / 导入库) · Unicode 与代码页 · 优雅关闭模式 · 句柄泄漏防范

## License

MIT
