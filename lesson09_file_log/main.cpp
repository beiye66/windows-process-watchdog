// Lesson 09: 文件 I/O + 线程安全日志模块
// 目标：CreateFile / WriteFile, 同步 I/O, 多线程并发写日志

#include <windows.h>
#include <stdio.h>
#include <string.h>

#define NUM_WORKERS       4
#define LINES_PER_WORKER  20
#define LOG_FILE          L"app.log"

// === 全局日志资源 ===
HANDLE             g_hLogFile = INVALID_HANDLE_VALUE;
CRITICAL_SECTION   g_logCS;     // 保证写文件原子性

// ============================================================
// 写一行日志 (线程安全)
// 输出格式: [yyyy-mm-dd HH:MM:SS.mmm] [TID=xxx] message
// ============================================================
void WriteLog(const char* message)
{
    // === 1. 格式化整行 (在临界区外, 减少锁的持有时间) ===
    SYSTEMTIME st;
    GetLocalTime(&st);   // 获取本地时间, 比 GetSystemTime (UTC) 适合日志

    DWORD tid = GetCurrentThreadId();

    char line[512];
    int len = snprintf(line, sizeof(line),
        "[%04d-%02d-%02d %02d:%02d:%02d.%03d] [TID=%lu] %s\r\n",
        st.wYear, st.wMonth, st.wDay,
        st.wHour, st.wMinute, st.wSecond, st.wMilliseconds,
        tid, message);

    // === 2. 加锁后 WriteFile, 保证整行作为一个整体写入 ===
    //
    // 为什么必须加锁?
    //   两个线程都调 WriteFile, 底层 OS 不保证"一行"是原子的:
    //   可能 A 写了一半, B 插队写了 5 字节, A 再写后半部分
    //   结果日志文件里就是"AAAABBBBBAAAA" 这种乱码行
    //
    // 加锁后, 同一时刻只有一个线程在 WriteFile
    EnterCriticalSection(&g_logCS);

    DWORD bytesWritten = 0;
    WriteFile(g_hLogFile, line, (DWORD)len, &bytesWritten, NULL);

    LeaveCriticalSection(&g_logCS);
}

// ============================================================
// Worker 线程: 各自往日志写 N 行
// ============================================================
DWORD WINAPI Worker(LPVOID lpParam)
{
    int workerId = (int)(intptr_t)lpParam;

    for (int i = 0; i < LINES_PER_WORKER; ++i) {
        char msg[128];
        snprintf(msg, sizeof(msg),
                 "Worker %d 报告: 第 %d 条记录", workerId, i);
        WriteLog(msg);
        Sleep(5);   // 让多个线程更有机会"撞车"
    }
    return 0;
}

int main()
{
    SetConsoleOutputCP(CP_UTF8);

    // === 第1步: 打开/创建日志文件 ===
    //
    // CreateFile 参数 (经典7参数, 别被吓到, 拆开看就懂):
    //
    //   lpFileName            - 文件路径
    //   dwDesiredAccess       - 想干嘛 (跟 OpenProcess 申请权限一样)
    //                           FILE_APPEND_DATA = 只能追加 (比 GENERIC_WRITE 安全)
    //   dwShareMode           - 文件被打开期间, 别人能不能也打开?
    //                           FILE_SHARE_READ = 允许别人同时读 (比如用记事本看)
    //                           ★ Windows 默认是独占! 不传 share 标志就锁死了
    //   lpSecurityAttributes  - 安全属性, 一般 NULL
    //   dwCreationDisposition - 文件存在/不存在时怎么办?
    //                           OPEN_ALWAYS = 存在就打开, 不存在就新建
    //                           其他常见: CREATE_NEW (必须新建), TRUNCATE_EXISTING 等
    //   dwFlagsAndAttributes  - 文件属性 + I/O 模式标志
    //                           FILE_ATTRIBUTE_NORMAL = 普通文件
    //                           可叠加: FILE_FLAG_OVERLAPPED (异步 I/O), FILE_FLAG_NO_BUFFERING 等
    //   hTemplateFile         - 模板文件, 几乎从不用, NULL
    g_hLogFile = CreateFileW(
        LOG_FILE,
        FILE_APPEND_DATA,
        FILE_SHARE_READ,
        NULL,
        OPEN_ALWAYS,
        FILE_ATTRIBUTE_NORMAL,
        NULL
    );

    if (g_hLogFile == INVALID_HANDLE_VALUE) {
        printf("打开日志文件失败, err=%lu\n", GetLastError());
        return 1;
    }
    printf("日志文件已打开: app.log\n");

    // === 第2步: 初始化日志锁 ===
    InitializeCriticalSection(&g_logCS);

    // === 第3步: 写一条"分隔线" 标记本次运行 ===
    WriteLog("================ 程序启动 ================");

    // === 第4步: 启动 worker, 并发写日志 ===
    HANDLE threads[NUM_WORKERS];
    for (int i = 0; i < NUM_WORKERS; ++i) {
        threads[i] = CreateThread(NULL, 0, Worker,
                                   (LPVOID)(intptr_t)(i + 1), 0, NULL);
    }
    printf("%d 个 worker 已启动, 每个写 %d 行...\n",
           NUM_WORKERS, LINES_PER_WORKER);

    // 等所有 worker 干完
    WaitForMultipleObjects(NUM_WORKERS, threads, TRUE, INFINITE);
    for (int i = 0; i < NUM_WORKERS; ++i) CloseHandle(threads[i]);

    WriteLog("================ 程序结束 ================");

    // === 第5步: 清理 ===
    DeleteCriticalSection(&g_logCS);

    // FlushFileBuffers: 强制把 OS 缓存里的数据写到磁盘
    // 不调也最终会落盘, 但调一下保证程序结束时数据"真"安全
    FlushFileBuffers(g_hLogFile);
    CloseHandle(g_hLogFile);

    printf("完成! 共写入 %d 行业务日志, 用记事本打开 app.log 查看\n",
           NUM_WORKERS * LINES_PER_WORKER);
    return 0;
}
