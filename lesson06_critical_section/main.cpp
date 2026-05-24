// Lesson 06: 竞态条件 与 Critical Section
// 目标：亲眼看到 race condition，并用 CRITICAL_SECTION 修复

#include <windows.h>
#include <stdio.h>

#define NUM_THREADS            4
#define INCREMENTS_PER_THREAD  100000

// === 全局共享变量 ===
// 多线程同时访问的"危险品"
long g_counter = 0;

// === Critical Section: 一种轻量级线程互斥原语 ===
// 临界区(critical section)的本质：一把"锁", 同一时刻只允许 1 个线程进入临界区代码
CRITICAL_SECTION g_cs;

// ============================================================
// 不加锁的工作线程: 演示 race condition
// ============================================================
DWORD WINAPI WorkerUnsafe(LPVOID lpParam)
{
    for (int i = 0; i < INCREMENTS_PER_THREAD; ++i) {
        g_counter++;   // 三步操作(读-改-写), 不是原子的!
    }
    return 0;
}

// ============================================================
// 加锁的工作线程: 用 CRITICAL_SECTION 保护
// ============================================================
DWORD WINAPI WorkerSafe(LPVOID lpParam)
{
    for (int i = 0; i < INCREMENTS_PER_THREAD; ++i) {
        // 进入临界区: 如果别的线程已经在里面, 当前线程会阻塞
        EnterCriticalSection(&g_cs);

        g_counter++;   // 现在这一行是"独占的"

        // 离开临界区: 释放锁, 让其他线程有机会进入
        LeaveCriticalSection(&g_cs);
    }
    return 0;
}

// ============================================================
// 实验框架: 启动 N 个线程跑 worker, 等他们全部结束
// ============================================================
void RunExperiment(const char* name, LPTHREAD_START_ROUTINE worker)
{
    g_counter = 0;
    HANDLE threads[NUM_THREADS];

    for (int i = 0; i < NUM_THREADS; ++i) {
        threads[i] = CreateThread(NULL, 0, worker, NULL, 0, NULL);
    }
    WaitForMultipleObjects(NUM_THREADS, threads, TRUE, INFINITE);
    for (int i = 0; i < NUM_THREADS; ++i) CloseHandle(threads[i]);

    long expected = (long)NUM_THREADS * INCREMENTS_PER_THREAD;
    printf("=== %s ===\n", name);
    printf("  期望值: %ld\n", expected);
    printf("  实际值: %ld\n", g_counter);
    printf("  差异:   %ld  (%s)\n\n",
           expected - g_counter,
           (expected == g_counter) ? "OK" : "丢失更新!");
}

int main()
{
    SetConsoleOutputCP(CP_UTF8);

    // === 实验1: 不加锁, 大概率出错 ===
    RunExperiment("实验1: 不加锁 (Race Condition)", WorkerUnsafe);

    // === 实验2: 加锁, 应该完全正确 ===
    InitializeCriticalSection(&g_cs);   // 必须先初始化
    RunExperiment("实验2: 加 CRITICAL_SECTION", WorkerSafe);
    DeleteCriticalSection(&g_cs);        // 用完销毁(释放内核资源)

    return 0;
}
