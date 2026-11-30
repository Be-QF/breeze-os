/* Sample Win32 GUI program for Breeze OS.
 * It creates a window, paints text through the GDI shim and then ends its
 * message loop; the kernel shows the window until Esc is pressed. */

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
__declspec(dllimport) DWORD DefWindowProcA(HANDLE window, UINT message, DWORD wparam,
                                          DWORD lparam);
__declspec(dllimport) DWORD MessageBoxA(HANDLE window, const char* text, const char* caption,
                                        UINT type);
__declspec(dllimport) HANDLE BeginPaint(HANDLE window, PaintStruct* paint);
__declspec(dllimport) BOOL EndPaint(HANDLE window, const PaintStruct* paint);
__declspec(dllimport) BOOL TextOutA(HANDLE dc, int x, int y, const char* text, int length);
__declspec(dllimport) void ExitProcess(DWORD code);

static int text_len(const char* text) {
    int n = 0;
    while (text[n] != '\0') {
        ++n;
    }
    return n;
}

static void print(HANDLE dc, int x, int y, const char* text) {
    TextOutA(dc, x, y, text, text_len(text));
}

void _start(void) {
    RegisterClassA(0);
    HANDLE window = CreateWindowExA(0, "BreezeWindow", "Win32 GUI Demo", 0, 60, 60, 420,
                                    220, 0, 0, 0, 0);
    ShowWindow(window, 1);

    Message message;
    while (GetMessageA(&message, 0, 0, 0)) {
        TranslateMessage(&message);
        DispatchMessageA(&message);
    }

    PaintStruct paint;
    HANDLE dc = BeginPaint(window, &paint);
    print(dc, 16, 18, "Hello from a real Win32 GUI program!");
    print(dc, 16, 44, "user32.dll : RegisterClass / CreateWindowEx / GetMessage");
    print(dc, 16, 68, "gdi32.dll  : BeginPaint / TextOut / EndPaint");
    print(dc, 16, 100, "This window is drawn by the Breeze kernel GDI shim.");
    print(dc, 16, 132, "Press Esc to close the window and return to the shell.");
    EndPaint(window, &paint);
    ExitProcess(0);
    for (;;) {
    }
}
