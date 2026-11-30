#pragma once

#include <stddef.h>

#define EXIT_SUCCESS 0
#define EXIT_FAILURE 1
#define RAND_MAX 32767

void* malloc(size_t size);
void* calloc(size_t count, size_t size);
void* realloc(void* pointer, size_t size);
void free(void* pointer);

void abort(void) __attribute__((noreturn));
void exit(int code) __attribute__((noreturn));
int atexit(void (*function)(void));

int abs(int value);
long labs(long value);
double strtod(const char* text, char** end);
long strtol(const char* text, char** end, int base);
unsigned long strtoul(const char* text, char** end, int base);
int atoi(const char* text);
double atof(const char* text);
int system(const char* command);
char* getenv(const char* name);
int rand(void);
void srand(unsigned int seed);
