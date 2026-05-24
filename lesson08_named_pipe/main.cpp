// Lesson 08: 进程间通信 —— 命名管道 (Named Pipe)
// 目标：实现一个 echo server,客户端发什么消息,服务端原样回去

#include <windows.h>
#include <stdio.h>
#include <string.h>

// 命名管道的标准路径格式: \\.\pipe\管道名
// "\\" 是本机, 也可以是 "\\远程机器名\pipe\xxx" (跨机器, 不常用)
// 注意 C 字符串里反斜杠要双写
#define PIPE_NAME L"\\\\.\\pipe\\WinProjectDemo"
#define BUFFER_SIZE 1024

// ============================================================
// 服务端: 创建管道, 等连接, 读消息, 回 echo
// ============================================================
int RunServer()
{
    printf("[Server] 创建命名管道: \\\\.\\pipe\\WinProjectDemo\n");

    // CreateNamedPipeW 参数:
    //   lpName              - 管道名
    //   dwOpenMode          - 方向 + 模式
    //   dwPipeMode          - 数据流的"形态" (byte stream / message)
    //   nMaxInstances       - 最多多少个客户端能同时连
    //   nOutBufferSize      - 输出缓冲大小 (字节)
    //   nInBufferSize       - 输入缓冲大小
    //   nDefaultTimeOut     - 默认超时 (0 = 50ms)
    //   lpSecurityAttributes- 安全属性
    HANDLE hPipe = CreateNamedPipeW(
        PIPE_NAME,
        PIPE_ACCESS_DUPLEX,                              // 双向读写
        PIPE_TYPE_MESSAGE | PIPE_READMODE_MESSAGE | PIPE_WAIT,  // 消息模式 + 阻塞
        1,                                               // 同时只允许 1 个客户端
        BUFFER_SIZE,
        BUFFER_SIZE,
        0,
        NULL
    );

    if (hPipe == INVALID_HANDLE_VALUE) {
        printf("CreateNamedPipe FAILED, err=%lu\n", GetLastError());
        return 1;
    }

    printf("[Server] 等待客户端连接... (此函数会阻塞)\n");

    // ConnectNamedPipe: 阻塞, 直到有客户端 CreateFile 上来
    BOOL connected = ConnectNamedPipe(hPipe, NULL);

    // 特殊情况: 客户端"超快", 在 ConnectNamedPipe 调用前就连上了
    // 这种情况返回 FALSE, 但 GetLastError = ERROR_PIPE_CONNECTED, 也是成功
    if (!connected && GetLastError() != ERROR_PIPE_CONNECTED) {
        printf("ConnectNamedPipe FAILED, err=%lu\n", GetLastError());
        CloseHandle(hPipe);
        return 1;
    }

    printf("[Server] 客户端已连接\n");

    // === 读客户端消息 ===
    // 注意: 管道也是 HANDLE, 用 ReadFile 即可 (跟文件操作完全一样)
    char buf[BUFFER_SIZE] = { 0 };
    DWORD bytesRead = 0;
    if (ReadFile(hPipe, buf, sizeof(buf) - 1, &bytesRead, NULL)) {
        buf[bytesRead] = 0;   // C 字符串结尾
        printf("[Server] 收到 %lu 字节: %s\n", bytesRead, buf);

        // === 回 echo (带前缀) ===
        char reply[BUFFER_SIZE];
        int replyLen = snprintf(reply, sizeof(reply), "[Echo] %s", buf);

        DWORD bytesWritten = 0;
        WriteFile(hPipe, reply, (DWORD)replyLen, &bytesWritten, NULL);
        printf("[Server] 回复了 %lu 字节\n", bytesWritten);
    }

    // === 收尾 ===
    // FlushFileBuffers: 确保所有数据真的发出去 (类似 fflush)
    // DisconnectNamedPipe: 主动断开客户端
    // CloseHandle: 释放管道 HANDLE
    FlushFileBuffers(hPipe);
    DisconnectNamedPipe(hPipe);
    CloseHandle(hPipe);
    printf("[Server] 连接已断开, 退出\n");

    return 0;
}

// ============================================================
// 客户端: 连接到管道, 发消息, 读响应
// ============================================================
int RunClient(const char* message)
{
    printf("[Client] 连接管道: \\\\.\\pipe\\WinProjectDemo\n");

    // 客户端用 CreateFileW 打开管道 (是不是很像打开普通文件?)
    HANDLE hPipe = CreateFileW(
        PIPE_NAME,
        GENERIC_READ | GENERIC_WRITE,    // 读+写
        0,                                // 不共享
        NULL,
        OPEN_EXISTING,                    // 必须已存在 (服务端要先创建好)
        0,
        NULL
    );

    if (hPipe == INVALID_HANDLE_VALUE) {
        DWORD err = GetLastError();
        printf("CreateFile FAILED, err=%lu (是否先启动 server?)\n", err);
        return 1;
    }

    // 把管道客户端也切到消息模式 (跟 server 一致)
    DWORD mode = PIPE_READMODE_MESSAGE;
    SetNamedPipeHandleState(hPipe, &mode, NULL, NULL);

    printf("[Client] 连接成功, 发送: %s\n", message);

    // === 发消息 ===
    DWORD bytesWritten = 0;
    WriteFile(hPipe, message, (DWORD)strlen(message), &bytesWritten, NULL);

    // === 读服务端响应 ===
    char buf[BUFFER_SIZE] = { 0 };
    DWORD bytesRead = 0;
    if (ReadFile(hPipe, buf, sizeof(buf) - 1, &bytesRead, NULL)) {
        buf[bytesRead] = 0;
        printf("[Client] 收到响应: %s\n", buf);
    }

    CloseHandle(hPipe);
    return 0;
}

int main(int argc, char* argv[])
{
    SetConsoleOutputCP(CP_UTF8);

    if (argc < 2) {
        printf("用法:\n");
        printf("  main.exe server         启动服务端, 等客户端连接\n");
        printf("  main.exe client <消息>  作为客户端连上, 发消息\n");
        return 1;
    }

    if (strcmp(argv[1], "server") == 0) {
        return RunServer();
    }

    if (strcmp(argv[1], "client") == 0) {
        const char* msg = (argc >= 3) ? argv[2] : "Hello";
        return RunClient(msg);
    }

    printf("未知模式: %s\n", argv[1]);
    return 1;
}
