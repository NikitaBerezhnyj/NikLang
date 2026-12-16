#include <errno.h>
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

static char *copy_string(const char *text)
{
    size_t size = strlen(text) + 1;
    char *result = malloc(size);
    memcpy(result, text, size);
    return result;
}

static void fail(const char *what, const char *text)
{
    fprintf(stderr, "runtime error: %s '%s'\n", what, text);
    exit(1);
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
