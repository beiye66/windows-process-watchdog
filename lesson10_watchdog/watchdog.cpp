// Lesson 10: 整合 - Windows Process Watchdog
// 把前 9 课的所有模块拼成一个能跑的进程监控工具

#include <windows.h>
#include <tlhelp32.h>
#include <stdio.h>
#include <string.h>
#include <stdarg.h>

#define PIPE_NAME  L"\\\\.\\pipe\\WinProjectWatchdog"
#define LOG_FILE   L"watchdog.log"

// === 监控的目标进程名单 (写死简化, 真实项目可从配置文件读) ===
const wchar_t* g_monitoredProcesses[] = {
    L"explorer.exe",
    L"cmd.exe",
    L"notepad.exe",
};
const int NUM_MONITORED =
    sizeof(g_monitoredProcesses) / sizeof(g_monitoredProcesses[0]);

// === 全局共享资源 ===
HANDLE            g_shutdownEvent = NULL;
HANDLE            g_hLogFile      = INVALID_HANDLE_VALUE;
CRITICAL_SECTION  g_logCS;

// ============================================================
// 线程安全日志 (来自 Lesson 09, 升级为可变参数版)
// 同时输出到文件和控制台
// ============================================================
void Log(const char* fmt, ...)
{
    SYSTEMTIME st;
    GetLocalTime(&st);
    DWORD tid = GetCurrentThreadId();

    char message[512];
    va_list args;
    va_start(args, fmt);
    vsnprintf(message, sizeof(message), fmt, args);
    va_end(args);

    char line[700];
    int len = snprintf(line, sizeof(line),
        "[%02d:%02d:%02d.%03d] [TID=%lu] %s\r\n",
        st.wHour, st.wMinute, st.wSecond, st.wMilliseconds,
        tid, message);

    EnterCriticalSection(&g_logCS);

    DWORD written = 0;
    WriteFile(g_hLogFile, line, (DWORD)len, &written, NULL);
    fwrite(line, 1, len, stdout);
    fflush(stdout);

    LeaveCriticalSection(&g_logCS);
}

// ============================================================
// 用 ToolHelp32 快照 (Lesson 03) 判断指定进程是否在运行
// ============================================================
BOOL IsProcessRunning(const wchar_t* targetName)
{
    HANDLE hSnap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (hSnap == INVALID_HANDLE_VALUE) return FALSE;

    PROCESSENTRY32W pe;
    pe.dwSize = sizeof(pe);

    BOOL found = FALSE;
    if (Process32FirstW(hSnap, &pe)) {
        do {
            if (_wcsicmp(pe.szExeFile, targetName) == 0) {  // 不分大小写比较
                found = TRUE;
                break;
            }
        } while (Process32NextW(hSnap, &pe));
    }

    CloseHandle(hSnap);
    return found;
}

// ============================================================
// Monitor 工作线程: 监控一个特定进程, 每秒轮询, 状态变化时记日志
// (融合 Lesson 05 的多线程 + Lesson 07 的优雅退出模式)
// ============================================================
DWORD WINAPI MonitorWorker(LPVOID lpParam)
{
    const wchar_t* procName = (const wchar_t*)lpParam;

    // 宽字符进程名转 UTF-8, 给日志用
    char nameBuf[64];
    WideCharToMultiByte(CP_UTF8, 0, procName, -1,
                        nameBuf, sizeof(nameBuf), NULL, NULL);

    Log("Monitor 启动, 目标: %s", nameBuf);

    BOOL lastState = IsProcessRunning(procName);
    Log("初始状态 [%s]: %s", nameBuf, lastState ? "RUNNING" : "STOPPED");

    while (1) {
        // ★ Lesson 07 经典模式: 等 1 秒 OR 收到关闭信号
        DWORD r = WaitForSingleObject(g_shutdownEvent, 1000);
        if (r == WAIT_OBJECT_0) {
            Log("Monitor 退出: %s", nameBuf);
            return 0;
        }

        // 时间到, 做一次状态检查
        BOOL curState = IsProcessRunning(procName);
        if (curState != lastState) {
            Log(">>> 状态变化 [%s]: %s -> %s",
                nameBuf,
                lastState ? "RUNNING" : "STOPPED",
                curState  ? "RUNNING" : "STOPPED");
            lastState = curState;
        }
    }
}

// ============================================================
// 命名管道服务线程 (来自 Lesson 08, 升级为可被 shutdown 打断)
// 接收命令: "status" / "shutdown"
// ============================================================
DWORD WINAPI PipeServerThread(LPVOID)
{
    Log("PipeServer 启动, 监听 \\\\.\\pipe\\WinProjectWatchdog");

    while (1) {
        HANDLE hPipe = CreateNamedPipeW(
            PIPE_NAME,
            PIPE_ACCESS_DUPLEX | FILE_FLAG_OVERLAPPED,   // ★ 异步模式
            PIPE_TYPE_MESSAGE | PIPE_READMODE_MESSAGE | PIPE_WAIT,
            1, 1024, 1024, 0, NULL);

        if (hPipe == INVALID_HANDLE_VALUE) {
            Log("CreateNamedPipe 失败, err=%lu", GetLastError());
            return 1;
        }

        // 异步连接: 立刻返回, 完成时 ov.hEvent 触发
        OVERLAPPED ov = { 0 };
        ov.hEvent = CreateEventW(NULL, TRUE, FALSE, NULL);
        ConnectNamedPipe(hPipe, &ov);

        // ★ 同时等"客户端来了"和"shutdown了" - 谁先到执行谁的分支
        HANDLE waits[2] = { ov.hEvent, g_shutdownEvent };
        DWORD r = WaitForMultipleObjects(2, waits, FALSE, INFINITE);

        if (r == WAIT_OBJECT_0 + 1) {
            // shutdown 先到, 取消 pending 的 I/O, 退出
            CancelIo(hPipe);
            CloseHandle(ov.hEvent);
            CloseHandle(hPipe);
            Log("PipeServer 退出");
            return 0;
        }

        // 客户端连上了
        CloseHandle(ov.hEvent);

        // 读命令
        char buf[256] = { 0 };
        DWORD br = 0;
        if (ReadFile(hPipe, buf, sizeof(buf) - 1, &br, NULL)) {
            buf[br] = 0;
            Log("收到命令: %s", buf);

            const char* reply = "OK";
            if (strcmp(buf, "shutdown") == 0) {
                reply = "shutting down...";
                SetEvent(g_shutdownEvent);          // 触发关闭
            } else if (strcmp(buf, "status") == 0) {
                reply = "watchdog is running";
            } else {
                reply = "unknown command";
            }

            DWORD bw = 0;
            WriteFile(hPipe, reply, (DWORD)strlen(reply), &bw, NULL);
        }

        FlushFileBuffers(hPipe);
        DisconnectNamedPipe(hPipe);
        CloseHandle(hPipe);
    }
}

// ============================================================
// Ctrl+C 处理器 (Windows 的"信号"机制)
// ============================================================
BOOL WINAPI CtrlHandler(DWORD ctrlType)
{
    if (ctrlType == CTRL_C_EVENT     ||
        ctrlType == CTRL_BREAK_EVENT ||
        ctrlType == CTRL_CLOSE_EVENT)
    {
        Log("收到中断信号, 触发优雅退出...");
        SetEvent(g_shutdownEvent);
        return TRUE;    // 告诉 OS"我处理了, 别用默认行为干掉进程"
    }
    return FALSE;
}

// ============================================================
// 客户端模式: 给运行中的 watchdog 发命令
// ============================================================
int RunClient(const char* cmd)
{
    HANDLE hPipe = CreateFileW(PIPE_NAME,
                                GENERIC_READ | GENERIC_WRITE,
                                0, NULL, OPEN_EXISTING, 0, NULL);
    if (hPipe == INVALID_HANDLE_VALUE) {
        printf("连不上 watchdog, err=%lu (是否在运行?)\n", GetLastError());
        return 1;
    }

    DWORD bw = 0;
    WriteFile(hPipe, cmd, (DWORD)strlen(cmd), &bw, NULL);

    char reply[256] = { 0 };
    DWORD br = 0;
    ReadFile(hPipe, reply, sizeof(reply) - 1, &br, NULL);
    reply[br] = 0;

    printf("发送: %s\n", cmd);
    printf("响应: %s\n", reply);

    CloseHandle(hPipe);
    return 0;
}

// ============================================================
// Main
// ============================================================
int main(int argc, char* argv[])
{
    SetConsoleOutputCP(CP_UTF8);

    // 客户端模式 (发命令的子命令)
    if (argc >= 3 && strcmp(argv[1], "cmd") == 0) {
        return RunClient(argv[2]);
    }

    // === 服务端模式 ===
    printf("=== Process Watchdog 启动 ===\n");
    printf("监控: explorer.exe, cmd.exe, notepad.exe\n");
    printf("\n操作:\n");
    printf("  打开/关闭 notepad 看状态变化\n");
    printf("  另开 cmd: watchdog.exe cmd status    查状态\n");
    printf("  另开 cmd: watchdog.exe cmd shutdown  优雅停止\n");
    printf("  或按 Ctrl+C 优雅停止\n");
    printf("=============================\n\n");

    // 1. 打开日志文件 (Lesson 09)
    g_hLogFile = CreateFileW(LOG_FILE,
                              FILE_APPEND_DATA, FILE_SHARE_READ, NULL,
                              OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (g_hLogFile == INVALID_HANDLE_VALUE) {
        printf("打开日志失败, err=%lu\n", GetLastError());
        return 1;
    }

    // 2. 初始化日志锁 (Lesson 06)
    InitializeCriticalSection(&g_logCS);

    // 3. 创建 shutdown event (Lesson 07)
    g_shutdownEvent = CreateEventW(NULL, TRUE, FALSE, NULL);

    // 4. 注册 Ctrl+C 处理器
    SetConsoleCtrlHandler(CtrlHandler, TRUE);

    Log("============== Watchdog 启动 ==============");

    // 5. 启动命名管道服务线程 (Lesson 08)
    HANDLE hPipeThread = CreateThread(NULL, 0, PipeServerThread, NULL, 0, NULL);

    // 6. 启动 N 个 monitor 线程 (Lesson 05)
    HANDLE monitors[16];
    for (int i = 0; i < NUM_MONITORED; ++i) {
        monitors[i] = CreateThread(NULL, 0, MonitorWorker,
                                    (LPVOID)g_monitoredProcesses[i], 0, NULL);
    }

    // 7. 等所有 monitor 线程退出 (会被 shutdown event 触发)
    WaitForMultipleObjects(NUM_MONITORED, monitors, TRUE, INFINITE);

    // 8. 给 pipe 线程 5 秒善后, 否则强制继续
    WaitForSingleObject(hPipeThread, 5000);

    Log("============== Watchdog 关闭 ==============");

    // 9. 清理所有资源
    for (int i = 0; i < NUM_MONITORED; ++i) CloseHandle(monitors[i]);
    CloseHandle(hPipeThread);
    CloseHandle(g_shutdownEvent);

    FlushFileBuffers(g_hLogFile);
    CloseHandle(g_hLogFile);

    DeleteCriticalSection(&g_logCS);

    printf("\nWatchdog 已退出, 日志保存在 watchdog.log\n");
    return 0;
}
