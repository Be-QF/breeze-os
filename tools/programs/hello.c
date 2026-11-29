/* Sample Breeze OS program: writes a message with the int 0x80 ABI. */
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
    print("[hello] Hello from an ELF program running on Breeze OS!\n");
    print("[hello] This binary was compiled outside the kernel.\n");
    print("[hello] syscalls: write=1  exit=2  clear=3  ticks=4\n");
    syscall(2, 0, 0, 0);
    for (;;) {
    }
}
