#include <errno.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>

// Source files are UTF-8; without this a console on a legacy code page prints Ukrainian text as garbage.
__attribute__((constructor)) static void use_utf8_console(void)
{
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);
}
#endif

static void panic(const char *format, ...)
{
    va_list args;
    va_start(args, format);
    fputs("runtime error: ", stderr);
    vfprintf(stderr, format, args);
    fputc('\n', stderr);
    exit(1);
}

// All heap values come from here and are never freed in this version.
static void *nl_alloc(size_t size)
{
    void *memory = malloc(size);
    if (!memory)
        panic("out of memory");
    return memory;
}

static char *copy_string(const char *text)
{
    size_t size = strlen(text) + 1;
    char *result = nl_alloc(size);
    memcpy(result, text, size);
    return result;
}

static void fail(const char *what, const char *text)
{
    panic("%s '%s'", what, text);
}

void nl_print_int(int64_t value)
{
    printf("%lld", (long long)value);
}

void nl_print_float(double value)
{
    printf("%.15g", value);
}

void nl_print_bool(int value)
{
    fputs(value ? "true" : "false", stdout);
}

void nl_print_char(int value)
{
    putchar(value);
}

void nl_print_str(const char *text)
{
    fputs(text, stdout);
}

void nl_print_newline(void)
{
    putchar('\n');
}

char *nl_input(void)
{
    char buffer[4096];
    if (!fgets(buffer, sizeof buffer, stdin))
        return copy_string("");
    buffer[strcspn(buffer, "\r\n")] = '\0';
    return copy_string(buffer);
}

int64_t nl_to_int(const char *text)
{
    char *end;
    errno = 0;
    long long value = strtoll(text, &end, 10);
    if (end == text || *end != '\0' || errno == ERANGE)
        fail("invalid integer", text);
    return value;
}

double nl_to_float(const char *text)
{
    char *end;
    errno = 0;
    double value = strtod(text, &end);
    if (end == text || *end != '\0' || errno == ERANGE)
        fail("invalid float", text);
    return value;
}

char *nl_int_to_str(int64_t value)
{
    char buffer[32];
    snprintf(buffer, sizeof buffer, "%lld", (long long)value);
    return copy_string(buffer);
}

char *nl_float_to_str(double value)
{
    char buffer[64];
    snprintf(buffer, sizeof buffer, "%.15g", value);
    return copy_string(buffer);
}

char *nl_bool_to_str(int value)
{
    return copy_string(value ? "true" : "false");
}

char *nl_char_to_str(int value)
{
    char buffer[2] = {(char)value, '\0'};
    return copy_string(buffer);
}

int nl_str_eq(const char *a, const char *b)
{
    return strcmp(a, b) == 0;
}

char *nl_str_concat(const char *a, const char *b)
{
    size_t la = strlen(a), lb = strlen(b);
    char *result = nl_alloc(la + lb + 1);
    memcpy(result, a, la);
    memcpy(result + la, b, lb + 1);
    return result;
}

int64_t nl_str_len(const char *text)
{
    return (int64_t)strlen(text);
}

char *nl_substring(const char *text, int64_t start, int64_t count)
{
    int64_t length = (int64_t)strlen(text);
    if (start < 0 || count < 0 || start > length || count > length - start)
        panic("substring out of range: start %lld, count %lld, length %lld", (long long)start, (long long)count,
              (long long)length);
    char *result = nl_alloc((size_t)count + 1);
    memcpy(result, text + start, (size_t)count);
    result[count] = '\0';
    return result;
}

int64_t nl_index_of(const char *text, const char *needle)
{
    const char *found = strstr(text, needle);
    return found ? (int64_t)(found - text) : -1;
}

char *nl_repeat(const char *text, int64_t times)
{
    if (times < 0)
        panic("repeat count must not be negative, got %lld", (long long)times);
    size_t length = strlen(text);
    char *result = nl_alloc(length * (size_t)times + 1);
    for (int64_t i = 0; i < times; ++i)
        memcpy(result + length * (size_t)i, text, length);
    result[length * (size_t)times] = '\0';
    return result;
}
