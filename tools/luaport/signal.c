#include <signal.h>

void (*signal(int number, void (*handler)(int)))(int) {
    (void)number;
    return handler;
}

int raise(int number) {
    (void)number;
    return 0;
}
