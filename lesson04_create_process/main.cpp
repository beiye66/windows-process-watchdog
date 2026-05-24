// Lesson 04: 启动子进程 + 等待退出
// 目标：CreateProcessW、WaitForSingleObject、GetExitCodeProcess

#include <windows.h>
#include <stdio.h>

int main()
{
    // 让控制台按 UTF-8 解读输出，否则中文会乱码（源文件本身是 UTF-8）
    SetConsoleOutputCP(CP_UTF8);

    // === 第1步：准备两个结构体 ===
    //
    // STARTUPINFOW: 告诉 Windows "怎么启动"子进程（窗口位置、标题、stdio 重定向等）
    //               大多数情况下全填 0，只设 cb 字段（结构体大小，又是版本号机制）
    STARTUPINFOW si = { 0 };
    si.cb = sizeof(si);

    // PROCESS_INFORMATION: 输出参数，Windows 把新进程的信息填这里
    PROCESS_INFORMATION pi = { 0 };

    // === 第2步：准备命令行 ===
    //
    // 注意：CreateProcessW 的第二个参数必须是"可写"的 wchar_t 数组！
    // 不能直接传 const wchar_t* 或字面量 L"..."
    // 原因：函数内部可能会临时修改这个 buffer（历史遗留设计）
    //
    // 为什么用 cmd.exe 而不是 notepad？
    //   Windows 11 的 notepad.exe 只是个"启动器"，会立刻拉起 UWP 版记事本然后自己退出
    //   导致 WaitForSingleObject 立刻返回。cmd.exe 是经典 Win32 程序，行为可控
    //
    // /k = "执行命令后保持窗口不退出"，title 设置窗口标题
    wchar_t cmdLine[] = L"cmd.exe /k title Close-me-to-continue";

    // === 第3步：启动进程 ===
    BOOL ok = CreateProcessW(
        NULL,                // lpApplicationName   - 应用程序名(NULL = 从 cmdLine 解析)
        cmdLine,             // lpCommandLine       - 命令行(可写 buffer)
        NULL,                // lpProcessAttributes - 进程安全属性
        NULL,                // lpThreadAttributes  - 线程安全属性
        FALSE,               // bInheritHandles     - 子进程是否继承父进程的句柄
        CREATE_NEW_CONSOLE,  // dwCreationFlags     - 给子进程一个独立的新控制台窗口
        NULL,                // lpEnvironment       - 环境变量(NULL = 继承父进程的)
        NULL,                // lpCurrentDirectory  - 工作目录(NULL = 继承)
        &si,                 // lpStartupInfo       - 输入：启动信息
        &pi                  // lpProcessInformation- 输出：进程/线程的 HANDLE 和 ID
    );

    if (!ok) {
        printf("CreateProcessW FAILED, err=%lu\n", GetLastError());
        return 1;
    }

    // === 第4步：查看启动结果 ===
    printf("Child process launched:\n");
    printf("  Process HANDLE: 0x%p\n", pi.hProcess);
    printf("  Thread  HANDLE: 0x%p\n", pi.hThread);
    printf("  PID:            %lu\n", pi.dwProcessId);
    printf("  Main TID:       %lu\n", pi.dwThreadId);
    printf("\n=> 新的 cmd 窗口已弹出。手动关闭它（输入 exit 回车 或 点右上角 X），本程序会接着往下走...\n\n");

    // === 第5步：等待子进程退出 ===
    //
    // WaitForSingleObject 是 Windows 最核心的同步函数
    // 它会"阻塞当前线程"，直到目标对象进入"已触发(signaled)"状态
    //
    // 对进程 HANDLE 来说，"已触发" = 进程已退出
    //
    // 参数：
    //   hHandle:        等待的内核对象
    //   dwMilliseconds: 超时时间（毫秒），INFINITE = 无限等
    //
    // 返回值：
    //   WAIT_OBJECT_0  = 等到了（对象触发）
    //   WAIT_TIMEOUT   = 超时
    //   WAIT_FAILED    = 出错（查 GetLastError）
    DWORD waitResult = WaitForSingleObject(pi.hProcess, INFINITE);

    if (waitResult == WAIT_OBJECT_0) {
        printf("Child process has exited.\n");

        // 拿到退出码（main 函数 return 的值）
        DWORD exitCode = 0;
        GetExitCodeProcess(pi.hProcess, &exitCode);
        printf("Exit code: %lu\n", exitCode);
    }

    // === 第6步：关闭两个 HANDLE ===
    //
    // 注意！CreateProcessW 返回了 2 个 HANDLE，必须各关一次
    // 漏关任何一个都是句柄泄漏
    //
    // 关键认知：关闭 HANDLE 不会结束进程！只是释放"对它的引用"
    // 进程本身已经退出了，关 HANDLE 只是清理父进程这边的"门票"
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);

    return 0;
}
