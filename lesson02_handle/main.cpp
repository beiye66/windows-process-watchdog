// Lesson 02: HANDLE —— Windows 的核心概念
// 目标：理解 HANDLE、OpenProcess、CloseHandle、句柄泄漏

#include <windows.h>
#include <stdio.h>

#pragma comment(lib, "user32.lib")

int main()
{
    // === 第1步：拿到自己的 PID ===
    DWORD pid = GetCurrentProcessId();
    printf("[1] My PID = %lu\n", pid);

    // === 第2步：用 PID 向内核申请一个真实 HANDLE ===
    //
    // OpenProcess 参数说明：
    //   dwDesiredAccess: 你想用这个 HANDLE 做什么？(权限申请)
    //                    PROCESS_QUERY_LIMITED_INFORMATION = 只读基本信息
    //                    这是最小够用权限，符合"最小权限原则"
    //   bInheritHandle:  子进程是否继承？这里 FALSE
    //   dwProcessId:     目标进程的 PID
    HANDLE hProcess = OpenProcess(
        PROCESS_QUERY_LIMITED_INFORMATION,
        FALSE,
        pid
    );

    if (hProcess == NULL) {
        // GetLastError 是 WinAPI 的标准错误查询机制
        // 类似 Linux 的 errno，但用函数获取（线程局部存储）
        DWORD err = GetLastError();
        printf("OpenProcess FAILED, error code = %lu\n", err);
        return 1;
    }

    // HANDLE 本质是一个指针大小的不透明值
    // 打印它的值，让你"看到"它的样子
    printf("[2] Got HANDLE = 0x%p\n", hProcess);

    // === 第3步：用 HANDLE 查询进程信息 ===
    //
    // QueryFullProcessImageNameW 通过 HANDLE 查询可执行文件完整路径
    // 这一步证明：HANDLE 不只是个 ID，它带有"能力"——能操作内核对象
    // WCHAR定义一个用来存放 Windows 宽字符路径的数组，并且全部清空为 0
    WCHAR exePath[MAX_PATH] = { 0 };
    DWORD pathLen = MAX_PATH;
    // 如果 查询进程exe路径 成功， 打印宽字符串路径
    if (QueryFullProcessImageNameW(hProcess, 0, exePath, &pathLen)) {
        wprintf(L"[3] My executable path: %s\n", exePath);
    } else {
        printf("[3] QueryFullProcessImageNameW failed, err=%lu\n", GetLastError());
    }

    // === 第4步：关闭 HANDLE，把"门票"还给内核 ===
    //
    // 关键！如果不关，就是 HANDLE 泄漏——长期运行的程序会越用越多句柄，
    // 最终耗尽内核资源（默认每进程上限约 16384 个句柄）
    if (CloseHandle(hProcess)) {
        printf("[4] CloseHandle OK\n");
    }

    return 0;
}




