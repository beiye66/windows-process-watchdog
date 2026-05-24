// Lesson 01: 第一个 WinAPI 程序
// 目标：认识 windows.h、WinAPI 类型、第一个 WinAPI 调用

#include <windows.h>   // 所有 WinAPI 的总入口头文件
#include <stdio.h>     // 标准 C 的 printf（先用熟悉的）

// MessageBoxW 在 user32.dll 里，链接 user32.lib 才能找到符号
// #pragma comment 是 MSVC 特有的指令，告诉链接器"额外链接这个库"
#pragma comment(lib, "user32.lib")

int main()
{
    // GetCurrentProcessId() 返回当前进程的 PID
    // DWORD 是 WinAPI 自定义的类型，本质上 = unsigned long (32位无符号整数)
    DWORD pid = GetCurrentProcessId();

    // GetCurrentThreadId() 返回当前线程的 TID
    // 注意：每个进程内部都有至少 1 个线程，main 函数运行在"主线程"上
    DWORD tid = GetCurrentThreadId();

    printf("Hello from WinAPI!\n");
    printf("Process ID (PID): %lu\n", pid);
    printf("Thread ID  (TID): %lu\n", tid);

    // MessageBoxW 是经典 WinAPI 调用，弹出一个对话框
    // 参数：
    //   1. hWnd      - 父窗口句柄，NULL 表示无父窗口
    //   2. lpText    - 显示的文本（注意 L"..." 是宽字符串）
    //   3. lpCaption - 窗口标题
    //   4. uType     - 标志位组合，决定按钮和图标
    MessageBoxW(
        NULL,
        L"This is a WinAPI MessageBox.\nPress OK to exit.",
        L"Lesson 01",
        MB_OK | MB_ICONINFORMATION
    );

    return 0;
}
