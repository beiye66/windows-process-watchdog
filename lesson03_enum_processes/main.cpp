// Lesson 03: 枚举系统中所有进程
// 目标：学会 ToolHelp32 Snapshot API、迭代器模式、Windows 宽字符控制台输出

#include <windows.h>
#include <tlhelp32.h>      // ToolHelp32 函数和 PROCESSENTRY32W 结构
#include <stdio.h>
#include <io.h>            // _setmode
#include <fcntl.h>         // _O_U16TEXT

int main()
{
    // === 准备工作：让控制台支持宽字符输出 ===
    //
    // Windows 内部所有字符串都是 UTF-16（宽字符），但控制台默认期待窄字符。
    // 不设置这个的话，进程名里的中文会显示成 ? 或乱码。
    // 设置后只能用 wprintf，不能再混用 printf。
    _setmode(_fileno(stdout), _O_U16TEXT);

    // === 第1步：创建系统进程的"快照" ===
    //
    // CreateToolhelp32Snapshot 参数：
    //   dwFlags:      想要快照什么？TH32CS_SNAPPROCESS = 所有进程
    //                 (其他常用：TH32CS_SNAPTHREAD, TH32CS_SNAPMODULE)
    //   th32ProcessID: 进程快照传 0 表示"所有"
    HANDLE hSnap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);

    // 注意：失败时返回 INVALID_HANDLE_VALUE（= (HANDLE)-1），不是 NULL！
    // 这是 WinAPI 的坑：不同 API 用不同的"失败值"，必须查文档
    if (hSnap == INVALID_HANDLE_VALUE) {
        fwprintf(stderr, L"CreateToolhelp32Snapshot FAILED, err=%lu\n", GetLastError());
        return 1;
    }

    // === 第2步：准备接收数据的结构体 ===
    //
    // 经典 WinAPI 模式：调用方分配结构体，先填 dwSize（"我的版本号"）
    // 这样将来 Windows 给结构体加字段时，老程序仍能正确工作（前向兼容）
    PROCESSENTRY32W pe;
    pe.dwSize = sizeof(pe);   // 不设这个，Process32FirstW 会直接失败！

    // === 第3步：迭代遍历 ===
    //
    // 经典迭代器模式：FirstW 拿第一个 → 循环用 NextW 拿后续
    // 不再有下一个时，NextW 返回 FALSE，循环结束
    int count = 0;
    if (Process32FirstW(hSnap, &pe)) {
        wprintf(L"%-8s %-8s %s\n", L"PID", L"PPID", L"Name");
        wprintf(L"---------------------------------------------\n");
        do {
            wprintf(L"%-8lu %-8lu %s\n",
                    pe.th32ProcessID,        // 进程 ID
                    pe.th32ParentProcessID,  // 父进程 ID
                    pe.szExeFile);           // 进程名（只有 exe 文件名，不含路径）
            ++count;
        } while (Process32NextW(hSnap, &pe));
    }

    // === 第4步：关闭快照句柄 ===
    // Snapshot 也是个 HANDLE，必须 CloseHandle 释放
    CloseHandle(hSnap);

    wprintf(L"\nTotal: %d processes\n", count);
    return 0;
}
