// Lesson 05b: WAIT_TIMEOUT 与 STILL_ACTIVE (259)
// 目标：理解 wait 超时的语义，以及线程未结束时 GetExitCodeThread 返回什么

#include <windows.h>
#include <stdio.h>

// 一个故意"慢"的工作线程：要忙 5 秒才结束
DWORD WINAPI LongRunningWorker(LPVOID lpParam)
{
    DWORD tid = GetCurrentThreadId();
    printf("[Worker TID=%lu] 开始工作, 预计 5 秒后完成...\n", tid);

    Sleep(5000);  // 模拟 5 秒的耗时任务

    printf("[Worker TID=%lu] 工作完成, 返回 42\n", tid);
    return 42;    // 真正的退出码
}

int main()
{
    SetConsoleOutputCP(CP_UTF8);

    // === 启动一个会跑 5 秒的工作线程 ===
    HANDLE hThread = CreateThread(NULL, 0, LongRunningWorker, NULL, 0, NULL);
    if (hThread == NULL) {
        printf("CreateThread FAILED, err=%lu\n", GetLastError());
        return 1;
    }

    printf(">>> Main: 工作线程已启动 (预计 5 秒)\n");
    printf(">>> Main: 但我只愿意等 1 秒, 看会发生什么...\n\n");

    // === 关键：故意给一个短超时 (1 秒), 制造 WAIT_TIMEOUT 场景 ===
    DWORD waitResult = WaitForSingleObject(hThread, 1000);

    // 根据返回值分支
    switch (waitResult) {
        case WAIT_OBJECT_0:
            printf(">>> Main: 线程提前结束了 (意外)\n");
            break;

        case WAIT_TIMEOUT:
            printf(">>> Main: WaitForSingleObject 返回 WAIT_TIMEOUT (%lu)\n", WAIT_TIMEOUT);
            printf(">>> Main: 线程还在跑, 我偷偷查一下它现在的退出码...\n");
            {
                DWORD exitCode = 0;
                GetExitCodeThread(hThread, &exitCode);
                printf(">>> Main: GetExitCodeThread = %lu (0x%lX)\n", exitCode, exitCode);

                if (exitCode == STILL_ACTIVE) {
                    printf(">>> Main: 这个值是 STILL_ACTIVE, 含义: '线程还活着, 没有真正的退出码'\n\n");
                }
            }
            break;

        case WAIT_FAILED:
            printf(">>> Main: Wait FAILED, err=%lu\n", GetLastError());
            return 1;
    }

    // === 继续用 INFINITE 真正等它跑完 ===
    printf(">>> Main: 现在用 INFINITE 死等它结束...\n");
    WaitForSingleObject(hThread, INFINITE);

    DWORD finalExitCode = 0;
    GetExitCodeThread(hThread, &finalExitCode);
    printf(">>> Main: 线程已退出, 真正的退出码 = %lu\n", finalExitCode);

    CloseHandle(hThread);
    return 0;
}
