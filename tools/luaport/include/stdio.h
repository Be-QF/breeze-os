#pragma once

#include <stddef.h>
#include <stdarg.h>

typedef struct BreezeFile FILE;

extern FILE* stdin;
extern FILE* stdout;
extern FILE* stderr;

#define EOF (-1)
#define BUFSIZ 512

int printf(const char* format, ...);
int fprintf(FILE* stream, const char* format, ...);
int vfprintf(FILE* stream, const char* format, va_list arguments);
int sprintf(char* buffer, const char* format, ...);
int snprintf(char* buffer, size_t size, const char* format, ...);
int vsnprintf(char* buffer, size_t size, const char* format, va_list arguments);
int vsprintf(char* buffer, const char* format, va_list arguments);
int fputs(const char* text, FILE* stream);
int puts(const char* text);
int putchar(int character);
int fputc(int character, FILE* stream);
void fflush(FILE* stream);

FILE* fopen(const char* path, const char* mode);
int fclose(FILE* stream);
size_t fread(void* buffer, size_t size, size_t count, FILE* stream);
size_t fwrite(const void* buffer, size_t size, size_t count, FILE* stream);
int fseek(FILE* stream, long offset, int origin);
long ftell(FILE* stream);
int feof(FILE* stream);
int getc(FILE* stream);
int ungetc(int character, FILE* stream);
FILE* freopen(const char* path, const char* mode, FILE* stream);
int ferror(FILE* stream);

#define SEEK_SET 0
#define SEEK_CUR 1
#define SEEK_END 2
