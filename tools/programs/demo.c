/* Sample Breeze OS program: prints a small banner and the timer ticks. */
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

static void print_int(int value) {
    char buffer[16];
    int index = 0;
    if (value == 0) {
        buffer[index++] = '0';
    }
    while (value > 0 && index < 15) {
        buffer[index++] = (char)('0' + value % 10);
        value /= 10;
    }
    for (int i = 0; i < index / 2; ++i) {
        char tmp = buffer[i];
        buffer[i] = buffer[index - 1 - i];
        buffer[index - 1 - i] = tmp;
    }
    buffer[index] = '\0';
    print(buffer);
}

void _start(void) {
    print("  ____                      \n");
    print(" | __ ) _ __ ___  ___ _______ \n");
    print(" |  _ \\| '__/ _ \\/ _ \\_  / _ \\\n");
    print(" | |_) | | |  __/  __// /  __/\n");
    print(" |____/|_|  \\___|\\___/___\\___|\n");
    print("\n");
    print("Breeze OS program demo: ticks = ");
    print_int(syscall(4, 0, 0, 0));
    print("\n");
    syscall(2, 0, 0, 0);
    for (;;) {
    }
}
