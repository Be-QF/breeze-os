/* Sample PE32 program for Breeze OS: uses a tiny kernel32 shim. */

typedef unsigned long DWORD;
typedef int BOOL;

__declspec(dllimport) void ExitProcess(DWORD code);
__declspec(dllimport) void* GetStdHandle(int which);
__declspec(dllimport) BOOL WriteFile(void* file, const void* buffer, DWORD length,
                                     DWORD* written, void* overlapped);
__declspec(dllimport) DWORD GetTickCount(void);
__declspec(dllimport) void Sleep(DWORD milliseconds);

static DWORD text_length(const char* text) {
    DWORD n = 0;
    while (text[n] != '\0') {
        ++n;
    }
    return n;
}

static void print(const char* text) {
    DWORD written = 0;
    void* out = GetStdHandle(-11);
    WriteFile(out, text, text_length(text), &written, 0);
}

void _start(void) {
    print("[win32] Hello from a PE32 program on Breeze OS!\n");
    print("[win32] This image uses the kernel32 import table.\n");
    Sleep(10);
    DWORD ticks = GetTickCount();
    char digits[12];
    int index = 0;
    if (ticks == 0) {
        digits[index++] = '0';
    }
    while (ticks > 0) {
        digits[index++] = (char)('0' + ticks % 10);
        ticks /= 10;
    }
    print("[win32] GetTickCount() = ");
    for (int i = index - 1; i >= 0; --i) {
        char one[2];
        one[0] = digits[i];
        one[1] = '\0';
        print(one);
    }
    print(" ms\n");
    ExitProcess(0);
    for (;;) {
    }
}
