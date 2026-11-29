/* Sample Breeze OS program: RAMFS file I/O through int 0x80. */
static inline int syscall(int number, int a, int b, int c) {
    int result;
    __asm__ volatile("int $0x80" : "=a"(result) : "a"(number), "b"(a), "c"(b), "d"(c)
                     : "memory");
    return result;
}

static int str_len(const char* text) {
    int n = 0;
    while (text[n] != '\0') {
        ++n;
    }
    return n;
}

static void print(const char* text) {
    syscall(1, (int)text, str_len(text), 0);
}

void _start(void) {
    const char* name = "elf-note.txt";
    const char* message = "written by fileio.elf through int 0x80\n";
    print("[fileio] open for write\n");
    int handle = syscall(5, (int)name, 1, 0);
    if (handle < 0) {
        print("[fileio] open failed\n");
        syscall(2, 1, 0, 0);
    }
    const int written = syscall(7, handle, (int)message, str_len(message));
    syscall(8, handle, 0, 0);
    print("[fileio] bytes written: ");
    char digits[8];
    int index = 0;
    int value = written;
    if (value == 0) {
        digits[index++] = '0';
    }
    while (value > 0) {
        digits[index++] = (char)('0' + value % 10);
        value /= 10;
    }
    for (int i = index - 1; i >= 0; --i) {
        char one[2];
        one[0] = digits[i];
        one[1] = '\0';
        print(one);
    }
    print("\n[fileio] reading it back:\n");

    handle = syscall(5, (int)name, 0, 0);
    if (handle < 0) {
        print("[fileio] reopen failed\n");
        syscall(2, 1, 0, 0);
    }
    char buffer[128];
    const int length = syscall(6, handle, (int)buffer, sizeof(buffer) - 1);
    syscall(8, handle, 0, 0);
    if (length > 0) {
        buffer[length] = '\0';
        print("  ");
        print(buffer);
    }
    print("[fileio] done, exit code 0\n");
    syscall(2, 0, 0, 0);
    for (;;) {
    }
}
