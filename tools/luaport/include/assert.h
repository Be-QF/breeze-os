#pragma once

void __assert_fail(const char* expression, const char* file, int line,
                   const char* function);

#define assert(expression) \
    ((expression) ? (void)0 : __assert_fail(#expression, __FILE__, __LINE__, __func__))
