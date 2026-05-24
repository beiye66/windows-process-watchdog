// Lesson 07: Event 与 优雅关闭模式 (Graceful Shutdown)
// 目标：用 Event 实现"主线程通知 worker 退出"这个生产级常见模式

#include <windows.h>
#include <stdio.h>

#define NUM_WORKERS 3

// === 全局: 关闭信号 ===
// Event 是 HANDLE 类型, 跟之前学的进程/线程/快照一样, 也是内核对象
HANDLE g_shutdownEvent;

// ============================================================
// Worker 线程: 循环干活, 但每轮都查一下"该不该退出了"
// ============================================================
DWORD WINAPI Worker(LPVOID lpParam)
{
    int workerId = (int)(intptr_t)lpParam;
    DWORD tid = GetCurrentThreadId();
    int rounds = 0;

    while (1) {
        // ★ 关键模式: WaitForSingleObject(event, 超时)
        //
        // 这一个调用同时做了 2 件事:
        //   1. 等 500 ms (相当于 Sleep)
        //   2. 期间如果 shutdownEvent 被触发, 立刻提前返回
        //
        // 比 "Sleep(500) + 单独查 event" 更优雅, 关闭响应更快
        DWORD r = WaitForSingleObject(g_shutdownEvent, 500);

        if (r == WAIT_OBJECT_0) {
            // event 已触发 = 收到关闭信号
            printf("[Worker %d  TID=%lu] 收到关闭信号, 退出 (共完成 %d 轮)\n",
                   workerId, tid, rounds);
            return 0;
        }

        // WAIT_TIMEOUT: 没收到信号, 做下一轮工作
        ++rounds;
        printf("[Worker %d  TID=%lu] 第 %d 轮: 模拟轮询某进程状态...\n",
               workerId, tid, rounds);
    }
}

int main()
{
    SetConsoleOutputCP(CP_UTF8);

    // === 第1步: 创建 Event (手动重置, 初始未触发) ===
    //
    // 参数:
    //   lpEventAttributes - 安全属性, NULL = 默认
    //   bManualReset      - TRUE = 手动重置 (通知所有 worker)
    //   bInitialState     - FALSE = 一开始未触发
    //   lpName            - 名字, NULL = 匿名 (命名的话可跨进程共享)
    g_shutdownEvent = CreateEventW(NULL, TRUE, FALSE, NULL);
    if (!g_shutdownEvent) {
        printf("CreateEvent FAILED, err=%lu\n", GetLastError());
        return 1;
    }

    // === 第2步: 启动 3 个 worker ===
    HANDLE threads[NUM_WORKERS];
    for (int i = 0; i < NUM_WORKERS; ++i) {
        threads[i] = CreateThread(NULL, 0, Worker,
                                   (LPVOID)(intptr_t)(i + 1), 0, NULL);
    }

    printf(">>> Main: 3 个 worker 已启动, 会一直循环\n");
    printf(">>> Main: 我先睡 3 秒, 然后发关闭信号...\n\n");

    Sleep(3000);

    printf("\n>>> Main: 3 秒到, 调用 SetEvent 通知所有 worker 关闭\n\n");

    // === 第3步: 触发 Event ===
    // 手动重置的 Event 一旦 Set, 就一直保持触发状态
    // 所有正在 wait 的线程都会立刻"看到"
    SetEvent(g_shutdownEvent);

    // === 第4步: 等所有 worker 干净退出 ===
    WaitForMultipleObjects(NUM_WORKERS, threads, TRUE, INFINITE);

    // === 第5步: 清理资源 ===
    for (int i = 0; i < NUM_WORKERS; ++i) {
        CloseHandle(threads[i]);
    }
    CloseHandle(g_shutdownEvent);

    printf(">>> Main: 所有 worker 已优雅退出, 程序结束\n");
    return 0;
}
