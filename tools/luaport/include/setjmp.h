#pragma once

typedef int jmp_buf[6];

int setjmp(jmp_buf environment);
void longjmp(jmp_buf environment, int value) __attribute__((noreturn));
