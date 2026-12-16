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

// The pending NikLang error, or NULL. Compiled code checks it after every call that can fail.
char *nl_error;
// -1 when the pending error is a string message, otherwise the class number of the thrown object.
int64_t nl_error_tag;
// Name of each class by class number, filled in by the compiled program so an uncaught object can be named.
const char *const *nl_class_names;

static void nl_uncaught_exit(const char *message)
{
    fflush(stdout);
    fprintf(stderr, "runtime error: %s\n", message);
    exit(1);
}

void nl_uncaught(void)
{
    if (nl_error_tag < 0)
        nl_uncaught_exit(nl_error);
    char buffer[160];
    snprintf(buffer, sizeof buffer, "uncaught %s", nl_class_names[nl_error_tag]);
    nl_uncaught_exit(buffer);
}

// Records a catchable error. The caller returns a harmless dummy value and the generated code branches away.
static void raise(const char *format, ...)
{
    char buffer[256];
    va_list args;
    va_start(args, format);
    vsnprintf(buffer, sizeof buffer, format, args);
    va_end(args);
    nl_error_tag = -1;
    size_t size = strlen(buffer) + 1;
    nl_error = malloc(size);
    if (!nl_error)
        nl_uncaught_exit("out of memory");
    memcpy(nl_error, buffer, size);
}

static char dummy_slot[16];
static char dummy_text[] = "";

// All heap values come from here and are never freed in this version.
static void *nl_alloc(size_t size)
{
    void *memory = malloc(size);
    if (!memory)
        nl_uncaught_exit("out of memory");
    return memory;
}

static char *copy_string(const char *text)
{
    size_t size = strlen(text) + 1;
    char *result = nl_alloc(size);
    memcpy(result, text, size);
    return result;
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
    {
        raise("invalid integer '%s'", text);
        return 0;
    }
    return value;
}

double nl_to_float(const char *text)
{
    char *end;
    errno = 0;
    double value = strtod(text, &end);
    if (end == text || *end != '\0' || errno == ERANGE)
    {
        raise("invalid float '%s'", text);
        return 0;
    }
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

// Compares bytes, so order follows UTF-8 code points.
int64_t nl_str_cmp(const char *a, const char *b)
{
    int result = strcmp(a, b);
    return result < 0 ? -1 : result > 0;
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
    {
        raise("substring out of range: start %lld, count %lld, length %lld", (long long)start, (long long)count,
              (long long)length);
        return dummy_text;
    }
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
    {
        raise("repeat count must not be negative, got %lld", (long long)times);
        return dummy_text;
    }
    size_t length = strlen(text);
    char *result = nl_alloc(length * (size_t)times + 1);
    for (int64_t i = 0; i < times; ++i)
        memcpy(result + length * (size_t)i, text, length);
    result[length * (size_t)times] = '\0';
    return result;
}

// Arrays and lists share one layout. A fixed array simply never calls push or pop.
typedef struct
{
    int64_t length;
    int64_t capacity;
    int64_t elem_size;
    int64_t kind; // 0 int, 1 float, 2 bool, 3 char, 4 string, 5 nested array or list
    char *data;
} NlList;

NlList *nl_list_new(int64_t length, int64_t elem_size, int64_t kind)
{
    NlList *list = nl_alloc(sizeof *list);
    list->length = length;
    list->capacity = length;
    list->elem_size = elem_size;
    list->kind = kind;
    list->data = nl_alloc((size_t)(length * elem_size) + 1);
    memset(list->data, 0, (size_t)(length * elem_size) + 1);
    return list;
}

void *nl_elem(NlList *list, int64_t index)
{
    if (index < 0 || index >= list->length)
    {
        raise("index %lld out of range for length %lld", (long long)index, (long long)list->length);
        return dummy_slot;
    }
    return list->data + index * list->elem_size;
}

int64_t nl_list_len(NlList *list)
{
    return list->length;
}

void *nl_list_push(NlList *list)
{
    if (list->length == list->capacity)
    {
        int64_t capacity = list->capacity ? list->capacity * 2 : 4;
        char *data = nl_alloc((size_t)(capacity * list->elem_size));
        memcpy(data, list->data, (size_t)(list->length * list->elem_size));
        list->data = data;
        list->capacity = capacity;
    }
    return list->data + list->length++ * list->elem_size;
}

void *nl_list_pop(NlList *list)
{
    if (list->length == 0)
    {
        raise("pop from an empty list");
        return dummy_slot;
    }
    return list->data + --list->length * list->elem_size;
}

char nl_str_at(const char *text, int64_t index)
{
    int64_t length = (int64_t)strlen(text);
    if (index < 0 || index >= length)
    {
        raise("index %lld out of range for string of length %lld", (long long)index, (long long)length);
        return 0;
    }
    return text[index];
}

typedef struct
{
    char *text;
    size_t length;
    size_t capacity;
} Buffer;

static void buffer_add(Buffer *buffer, const char *text)
{
    size_t size = strlen(text);
    if (buffer->length + size + 1 > buffer->capacity)
    {
        size_t capacity = (buffer->length + size + 1) * 2;
        char *grown = nl_alloc(capacity);
        memcpy(grown, buffer->text, buffer->length);
        buffer->text = grown;
        buffer->capacity = capacity;
    }
    memcpy(buffer->text + buffer->length, text, size + 1);
    buffer->length += size;
}

static void list_to_buffer(const NlList *list, Buffer *buffer)
{
    buffer_add(buffer, "[");
    for (int64_t i = 0; i < list->length; ++i)
    {
        if (i)
            buffer_add(buffer, ", ");
        const char *item = list->data + i * list->elem_size;
        switch (list->kind)
        {
        case 0:
            buffer_add(buffer, nl_int_to_str(*(const int64_t *)item));
            break;
        case 1:
            buffer_add(buffer, nl_float_to_str(*(const double *)item));
            break;
        case 2:
            buffer_add(buffer, *item ? "true" : "false");
            break;
        case 3:
            buffer_add(buffer, "'");
            buffer_add(buffer, nl_char_to_str(*item));
            buffer_add(buffer, "'");
            break;
        case 4:
            buffer_add(buffer, "\"");
            buffer_add(buffer, *(const char *const *)item);
            buffer_add(buffer, "\"");
            break;
        default:
            list_to_buffer(*(const NlList *const *)item, buffer);
        }
    }
    buffer_add(buffer, "]");
}

char *nl_list_to_str(const NlList *list)
{
    Buffer buffer = {nl_alloc(16), 0, 16};
    buffer.text[0] = '\0';
    list_to_buffer(list, &buffer);
    return buffer.text;
}

// An object is a type tag followed by 8-byte field slots, all zero until the compiled code fills them.
void *nl_object_new(int64_t size, int64_t tag)
{
    int64_t *object = nl_alloc((size_t)size);
    memset(object, 0, (size_t)size);
    object[0] = tag;
    return object;
}
