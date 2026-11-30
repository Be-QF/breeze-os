/* Win32 message-loop demo: receives WM_KEYDOWN until WM_CLOSE. */
typedef unsigned long DWORD;
typedef int BOOL;
typedef void* HANDLE;
typedef unsigned int UINT;

typedef struct Message {
    HANDLE hwnd;
    UINT message;
    DWORD wParam;
    DWORD lParam;
    DWORD time;
    DWORD pt_x;
    DWORD pt_y;
} Message;

typedef struct PaintStruct {
    HANDLE hdc;
    int fErase;
    int rc_left;
    int rc_top;
    int rc_right;
    int rc_bottom;
} PaintStruct;

__declspec(dllimport) DWORD RegisterClassA(const void* cls);
__declspec(dllimport) HANDLE CreateWindowExA(DWORD ex_style, const char* class_name,
                                            const char* title, DWORD style, int x, int y,
                                            int width, int height, HANDLE parent,
                                            HANDLE menu, HANDLE instance, void* param);
__declspec(dllimport) BOOL ShowWindow(HANDLE window, int command);
__declspec(dllimport) BOOL GetMessageA(Message* message, HANDLE window, UINT first,
                                       UINT last);
__declspec(dllimport) BOOL TranslateMessage(const Message* message);
__declspec(dllimport) DWORD DispatchMessageA(const Message* message);
__declspec(dllimport) HANDLE BeginPaint(HANDLE window, PaintStruct* paint);
__declspec(dllimport) BOOL EndPaint(HANDLE window, const PaintStruct* paint);
__declspec(dllimport) BOOL TextOutA(HANDLE dc, int x, int y, const char* text, int length);
__declspec(dllimport) void ExitProcess(DWORD code);

#define WM_CLOSE 0x0010
#define WM_KEYDOWN 0x0100
#define WM_CHAR 0x0102

static int text_len(const char* text) {
    int n = 0;
    while (text[n] != '\0') {
        ++n;
    }
    return n;
}

static int g_counter;
static char g_last_key;

static void number_to_text(int value, char* buffer) {
    char digits[12];
    int count = 0;
    if (value == 0) {
        digits[count++] = '0';
    }
    while (value > 0) {
        digits[count++] = (char)('0' + value % 10);
        value /= 10;
    }
    int out = 0;
    while (count > 0) {
        buffer[out++] = digits[--count];
    }
    buffer[out] = '\0';
}

static void draw(HANDLE window) {
    PaintStruct paint;
    HANDLE dc = BeginPaint(window, &paint);
    TextOutA(dc, 16, 18, "Win32 message loop demo", text_len("Win32 message loop demo"));
    TextOutA(dc, 16, 46, "Each key press is delivered as WM_KEYDOWN.", 42);
    char line[64];
    int length = 0;
    const char* prefix = "Keys received: ";
    while (*prefix) {
        line[length++] = *prefix++;
    }
    char number[12];
    number_to_text(g_counter, number);
    for (int i = 0; number[i]; ++i) {
        line[length++] = number[i];
    }
    TextOutA(dc, 16, 82, line, length);
    const char* last = "Last key: ";
    length = 0;
    while (*last) {
        line[length++] = *last++;
    }
    if (g_last_key) {
        line[length++] = g_last_key;
    } else {
        line[length++] = '-';
    }
    TextOutA(dc, 16, 108, line, length);
    TextOutA(dc, 16, 144, "Press keys, then Esc to close the window.", 41);
    EndPaint(window, &paint);
}

void _start(void) {
    RegisterClassA(0);
    HANDLE window = CreateWindowExA(0, "BreezeWindow", "Win32 Message Loop", 0, 120, 90,
                                    520, 330, 0, 0, 0, 0);
    ShowWindow(window, 1);
    draw(window);

    Message message;
    while (GetMessageA(&message, 0, 0, 0)) {
        TranslateMessage(&message);
        DispatchMessageA(&message);
        if (message.message == WM_CLOSE) {
            break;
        }
        if (message.message == WM_KEYDOWN) {
            ++g_counter;
            if (message.wParam >= 32 && message.wParam < 127) {
                g_last_key = (char)message.wParam;
            }
            draw(window);
        }
    }
    ExitProcess(0);
    for (;;) {
    }
}
