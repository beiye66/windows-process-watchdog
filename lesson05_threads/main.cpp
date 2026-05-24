// Lesson 05: 多线程基础 —— CreateThread + WaitForMultipleObjects
// 目标：认识 Windows 线程模型、线程函数签名、并发执行的观察

#include <windows.h>
#include <stdio.h>

#define NUM_WORKERS 3

// ============================================================
// 线程函数签名(必须严格遵守)：
//   DWORD WINAPI 函数名(LPVOID lpParam)
//
// 解释：
//   WINAPI = __stdcall, 一种"调用约定"(参数压栈和清理的方式)
//   DWORD  = 线程的"退出码", 通过 GetExitCodeThread 可查询
//   LPVOID = void*, CreateThread 时传进来的任意指针参数
// ============================================================
DWORD WINAPI Worker(LPVOID lpParam)
{
    // 把 LPVOID 还原成我们传入的整数
    // 注意中间要先转 intptr_t 再转 int, 避免"指针到 int"的警告
    int workerId = (int)(intptr_t)lpParam;
    DWORD tid = GetCurrentThreadId();

    for (int i = 0; i < 5; ++i) {
        printf("[Worker %d  TID=%lu]  step %d\n", workerId, tid, i);
        Sleep(100);  // 暂停 100 毫秒, 模拟在做事
    }

    // 这个返回值会成为线程的"退出码"
    return (DWORD)(workerId * 100);
}

int main()
{
    SetConsoleOutputCP(CP_UTF8);

    HANDLE hThreads[NUM_WORKERS];

    // === 第1步：启动 3 个工作线程 ===
    for (int i = 0; i < NUM_WORKERS; ++i) {
        hThreads[i] = CreateThread(
            NULL,                          // lpThreadAttributes  - 安全属性, NULL = 默认
            0,                             // dwStackSize         - 栈大小, 0 = 用默认(通常 1MB)
            Worker,                        // lpStartAddress      - 线程函数
            (LPVOID)(intptr_t)(i + 1),     // lpParameter         - 传给线程函数的参数
            0,                             // dwCreationFlags     - 创建标志, 0 = 立即开始运行
            NULL                           // lpThreadId          - 输出 TID, 不需要可传 NULL
        );

        if (hThreads[i] == NULL) {
            printf("CreateThread #%d FAILED, err=%lu\n", i, GetLastError());
            return 1;
        }
    }

    printf(">>> Main: 3 个工作线程已启动, 现在等它们全部结束...\n\n");

    // === 第2步：等待所有线程结束 ===
    //
    // WaitForMultipleObjects 一次等多个内核对象，比循环 WaitForSingleObject 更高效
    //
    // 参数：
    //   nCount:       对象数量
    //   lpHandles:    HANDLE 数组
    //   bWaitAll:     TRUE = 等"全部"触发, FALSE = 等"任意一个"触发
    //   dwMilliseconds: 超时, INFINITE = 死等
    //
    // 上限：MAXIMUM_WAIT_OBJECTS = 64，更多就要分组等
    WaitForMultipleObjects(NUM_WORKERS, hThreads, TRUE, INFINITE);

    printf("\n>>> Main: 所有 worker 已退出，收集退出码:\n");

    // === 第3步：拿到每个线程的退出码，并关闭 HANDLE ===
    for (int i = 0; i < NUM_WORKERS; ++i) {
        DWORD exitCode = 0;
        GetExitCodeThread(hThreads[i], &exitCode);
        printf("  Worker %d: exit code = %lu\n", i + 1, exitCode);

        // 不关 = 句柄泄漏(老朋友了)
        CloseHandle(hThreads[i]);
    }

    return 0;
}
