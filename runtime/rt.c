#ifdef _WIN32
#define _WIN32_WINNT 0x0602 // GetCurrentThreadStackLimits
#endif
#include <errno.h>
#include <setjmp.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef _WIN32
#include <sys/resource.h>
#endif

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

static char *copy_string(const char *text);

// Records a catchable error. The caller returns a harmless dummy value and the generated code branches away.
static void raise(const char *format, ...)
{
    char buffer[256];
    va_list args;
    va_start(args, format);
    vsnprintf(buffer, sizeof buffer, format, args);
    va_end(args);
    nl_error_tag = -1;
    nl_error = copy_string(buffer);
}

static char dummy_slot[16];
static char dummy_text[] = "";

// Garbage collector: mark and sweep, never moves anything. Every heap value is a block with a small header; the
// roots are the machine stack (scanned conservatively, so a word that points anywhere inside a block keeps it alive),
// the registers (spilled by setjmp), the program's global variables and the pending error.
typedef struct Block
{
    struct Block *next;
    size_t size;
    unsigned char mark;
    unsigned char refs; // the block may hold pointers to other blocks, so its words are scanned
} Block;

#define HEADER 32 // sizeof(Block) rounded up so the data stays 16-byte aligned
#define MIN_THRESHOLD ((size_t)1 << 20)

static Block *blocks;
static size_t allocated_since_gc;
static size_t live_bytes;
static size_t threshold = MIN_THRESHOLD;
static int gc_stress;
static char *stack_base;
int64_t nl_stack_limit; // generated code raises "stack overflow" when a frame lies below this address
static void *const *global_roots;
static int64_t global_count;

static Block **sorted;
static size_t sorted_count;
static Block **mark_stack;
static size_t mark_count, mark_capacity;

static void *block_data(Block *block)
{
    return (char *)block + HEADER;
}

static int compare_blocks(const void *a, const void *b)
{
    uintptr_t x = (uintptr_t)*(Block *const *)a, y = (uintptr_t)*(Block *const *)b;
    return x < y ? -1 : x > y;
}

// The collector reads every word of the stack, including other frames' redzones, on purpose.
#define NO_ASAN __attribute__((no_sanitize("address")))

NO_ASAN static void scan_word(uintptr_t word)
{
    size_t low = 0, high = sorted_count;
    while (low < high)
    {
        size_t middle = (low + high) / 2;
        if ((uintptr_t)block_data(sorted[middle]) <= word)
            low = middle + 1;
        else
            high = middle;
    }
    if (low == 0)
        return;
    Block *block = sorted[low - 1];
    if (word >= (uintptr_t)block_data(block) + block->size || block->mark)
        return;
    block->mark = 1;
    if (!block->refs)
        return;
    if (mark_count == mark_capacity)
    {
        mark_capacity = mark_capacity ? mark_capacity * 2 : 1024;
        mark_stack = realloc(mark_stack, mark_capacity * sizeof *mark_stack);
        if (!mark_stack)
            nl_uncaught_exit("out of memory");
    }
    mark_stack[mark_count++] = block;
}

NO_ASAN static void scan_range(const char *from, const char *to)
{
    uintptr_t start = ((uintptr_t)from + 7) & ~(uintptr_t)7;
    for (uintptr_t at = start; at + sizeof(uintptr_t) <= (uintptr_t)to; at += sizeof(uintptr_t))
        scan_word(*(const uintptr_t *)at);
}

NO_ASAN __attribute__((noinline)) static void scan_stack(void)
{
    char marker;
    scan_range(&marker, stack_base);
}

NO_ASAN static void collect(void)
{
    if (!stack_base)
        return;
    size_t count = 0;
    for (Block *block = blocks; block; block = block->next)
        ++count;
    sorted = malloc((count + 1) * sizeof *sorted);
    if (!sorted)
        return;
    sorted_count = 0;
    for (Block *block = blocks; block; block = block->next)
        sorted[sorted_count++] = block;
    qsort(sorted, sorted_count, sizeof *sorted, compare_blocks);

    jmp_buf registers;
    setjmp(registers);
    scan_stack();
    for (int64_t i = 0; i < global_count; ++i)
        scan_word(*(const uintptr_t *)global_roots[i]);
    scan_word((uintptr_t)nl_error);
    while (mark_count)
    {
        Block *block = mark_stack[--mark_count];
        scan_range(block_data(block), (char *)block_data(block) + block->size);
    }

    live_bytes = 0;
    for (Block **link = &blocks; *link;)
    {
        Block *block = *link;
        if (block->mark)
        {
            block->mark = 0;
            live_bytes += block->size;
            link = &block->next;
        }
        else
        {
            *link = block->next;
            free(block);
        }
    }
    free(sorted);
    sorted = NULL;
    allocated_since_gc = 0;
    threshold = live_bytes > MIN_THRESHOLD ? live_bytes : MIN_THRESHOLD;
}

// base: the frame address of main, the top of everything the program keeps on the stack (outside Windows).
void nl_gc_init(char *base, void *const *roots, int64_t count)
{
    stack_base = base;
#ifdef _WIN32
    // The frame address on Windows x64 can sit below some of main's locals, so scan up to the top of the thread's stack.
    ULONG_PTR low, high;
    GetCurrentThreadStackLimits(&low, &high);
    stack_base = (char *)high;
#endif
    global_roots = roots;
    global_count = count;
    size_t stack_size = 8u << 20;
#ifdef _WIN32
    nl_stack_limit = (int64_t)low;
    stack_size = 0;
#else
    struct rlimit limit;
    if (getrlimit(RLIMIT_STACK, &limit) == 0 && limit.rlim_cur != RLIM_INFINITY)
        stack_size = (size_t)limit.rlim_cur;
#endif
    if (stack_size)
        nl_stack_limit = (int64_t)(base - stack_size);
    nl_stack_limit += 256 << 10; // room for the runtime itself when the error is raised
    const char *stress = getenv("NL_GC_STRESS");
    gc_stress = stress && stress[0] == '1';
}

void nl_gc(void)
{
    collect();
}

int64_t nl_memory_used(void)
{
    return (int64_t)live_bytes + (int64_t)allocated_since_gc;
}

// All heap values come from here. A block with refs starts zeroed and is scanned for pointers.
static void *alloc_block(size_t size, int refs)
{
    if (gc_stress || allocated_since_gc >= threshold)
        collect();
    Block *block = refs ? calloc(1, HEADER + size) : malloc(HEADER + size);
    if (!block)
    {
        collect();
        block = refs ? calloc(1, HEADER + size) : malloc(HEADER + size);
    }
    if (!block)
        nl_uncaught_exit("out of memory");
    block->next = blocks;
    block->size = size;
    block->mark = 0;
    block->refs = (unsigned char)refs;
    blocks = block;
    allocated_since_gc += size;
    return block_data(block);
}

static void *nl_alloc(size_t size)
{
    return alloc_block(size, 0);
}

static void *nl_alloc_refs(size_t size)
{
    return alloc_block(size, 1);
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

// Writes a code point as UTF-8 and returns the number of bytes; anything that is not a code point becomes U+FFFD.
static int encode_utf8(int32_t point, char out[4])
{
    if (point < 0 || point > 0x10FFFF || (point >= 0xD800 && point <= 0xDFFF))
        point = 0xFFFD;
    if (point < 0x80)
    {
        out[0] = (char)point;
        return 1;
    }
    if (point < 0x800)
    {
        out[0] = (char)(0xC0 | point >> 6);
        out[1] = (char)(0x80 | (point & 0x3F));
        return 2;
    }
    if (point < 0x10000)
    {
        out[0] = (char)(0xE0 | point >> 12);
        out[1] = (char)(0x80 | (point >> 6 & 0x3F));
        out[2] = (char)(0x80 | (point & 0x3F));
        return 3;
    }
    out[0] = (char)(0xF0 | point >> 18);
    out[1] = (char)(0x80 | (point >> 12 & 0x3F));
    out[2] = (char)(0x80 | (point >> 6 & 0x3F));
    out[3] = (char)(0x80 | (point & 0x3F));
    return 4;
}

// Reads the code point starting at text and stores its byte count. A malformed sequence is U+FFFD of one byte.
static int32_t decode_utf8(const char *text, int *size)
{
    const unsigned char *p = (const unsigned char *)text;
    int extra = p[0] < 0x80 ? 0 : (p[0] >> 5) == 6 ? 1 : (p[0] >> 4) == 14 ? 2 : (p[0] >> 3) == 30 ? 3 : -1;
    *size = 1;
    if (extra < 0)
        return 0xFFFD;
    int32_t point = extra == 0 ? p[0] : p[0] & (0x3F >> extra);
    for (int i = 1; i <= extra; ++i)
    {
        if ((p[i] & 0xC0) != 0x80)
            return 0xFFFD;
        point = (point << 6) | (p[i] & 0x3F);
    }
    *size = extra + 1;
    return point;
}

static int64_t char_count(const char *text)
{
    int64_t count = 0;
    for (const unsigned char *p = (const unsigned char *)text; *p; ++p)
        count += (*p & 0xC0) != 0x80;
    return count;
}

// Byte offset of the character with the given index, or -1 when the string is shorter.
static int64_t byte_offset(const char *text, int64_t index)
{
    int64_t chars = 0;
    for (int64_t i = 0;; ++i)
    {
        int is_start = (text[i] & 0xC0) != 0x80;
        if (is_start && chars == index)
            return i;
        if (!text[i])
            return -1;
        chars += is_start;
    }
}

void nl_print_char(int value)
{
    char buffer[5];
    buffer[encode_utf8(value, buffer)] = '\0';
    fputs(buffer, stdout);
}

void nl_print_str(const char *text)
{
    fputs(text, stdout);
}

void nl_print_newline(void)
{
    putchar('\n');
}

// Replaces every malformed byte with U+FFFD so that strings are always valid UTF-8.
static char *valid_utf8(const char *text)
{
    char *result = nl_alloc(strlen(text) * 3 + 1);
    char *out = result;
    while (*text)
    {
        int size;
        int32_t point = decode_utf8(text, &size);
        if (point == 0xFFFD && size == 1)
            out += encode_utf8(point, out);
        else
        {
            memcpy(out, text, (size_t)size);
            out += size;
        }
        text += size;
    }
    *out = '\0';
    return result;
}

#ifdef _WIN32
// A real console hands out UTF-16 through ReadConsoleW; fgets on it cannot return Cyrillic reliably.
static int read_console_line(char *buffer, size_t size)
{
    HANDLE in = GetStdHandle(STD_INPUT_HANDLE);
    DWORD mode;
    if (!GetConsoleMode(in, &mode))
        return 0;
    wchar_t wide[2048];
    DWORD count = 0;
    if (!ReadConsoleW(in, wide, 2047, &count, NULL))
        return -1;
    int bytes = WideCharToMultiByte(CP_UTF8, 0, wide, (int)count, buffer, (int)size - 1, NULL, NULL);
    buffer[bytes > 0 ? bytes : 0] = '\0';
    return count > 0 ? 1 : -1;
}
#endif

char *nl_input(void)
{
    char buffer[4096];
#ifdef _WIN32
    int console = read_console_line(buffer, sizeof buffer);
    if (console < 0)
        return copy_string("");
    if (console == 0 && !fgets(buffer, sizeof buffer, stdin))
        return copy_string("");
#else
    if (!fgets(buffer, sizeof buffer, stdin))
        return copy_string("");
#endif
    buffer[strcspn(buffer, "\r\n")] = '\0';
    return valid_utf8(buffer);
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
    char buffer[5];
    buffer[encode_utf8(value, buffer)] = '\0';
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
    return char_count(text);
}

char *nl_substring(const char *text, int64_t start, int64_t count)
{
    int64_t length = char_count(text);
    if (start < 0 || count < 0 || start > length || count > length - start)
    {
        raise("substring out of range: start %lld, count %lld, length %lld", (long long)start, (long long)count,
              (long long)length);
        return dummy_text;
    }
    int64_t from = byte_offset(text, start);
    int64_t to = byte_offset(text, start + count);
    char *result = nl_alloc((size_t)(to - from) + 1);
    memcpy(result, text + from, (size_t)(to - from));
    result[to - from] = '\0';
    return result;
}

int64_t nl_index_of(const char *text, const char *needle)
{
    const char *found = strstr(text, needle);
    if (!found)
        return -1;
    int64_t index = 0;
    for (const char *p = text; p < found; ++p)
        index += (*p & 0xC0) != 0x80;
    return index;
}

char *nl_repeat(const char *text, int64_t times)
{
    if (times < 0)
    {
        raise("repeat count must not be negative, got %lld", (long long)times);
        return dummy_text;
    }
    size_t length = strlen(text);
    if (length && (uint64_t)times > (SIZE_MAX / 4) / length)
    {
        raise("repeat result is too large: %lld times", (long long)times);
        return dummy_text;
    }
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

// Strings and nested lists hold pointers, the other element kinds are plain numbers.
static char *list_data_alloc(int64_t kind, size_t size)
{
    return kind >= 4 ? nl_alloc_refs(size) : nl_alloc(size);
}

NlList *nl_list_new(int64_t length, int64_t elem_size, int64_t kind)
{
    NlList *list = nl_alloc_refs(sizeof *list);
    list->length = length;
    list->capacity = length;
    list->elem_size = elem_size;
    list->kind = kind;
    list->data = list_data_alloc(kind, (size_t)(length * elem_size) + 1);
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
        if (list->capacity > INT64_MAX / 2 / list->elem_size)
        {
            raise("list is too large: %lld elements", (long long)list->length);
            return dummy_slot;
        }
        int64_t capacity = list->capacity ? list->capacity * 2 : 4;
        char *data = list_data_alloc(list->kind, (size_t)(capacity * list->elem_size));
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

int32_t nl_str_at(const char *text, int64_t index)
{
    int64_t offset = index < 0 ? -1 : byte_offset(text, index);
    if (offset < 0 || !text[offset])
    {
        raise("index %lld out of range for string of length %lld", (long long)index, (long long)char_count(text));
        return 0;
    }
    int size;
    return decode_utf8(text + offset, &size);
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
        int64_t kind = list->kind;
        const char *target; // outlives the block below: item may point at it
        if (kind >= 10)
        {
            target = *(const char *const *)item;
            if (!target)
            {
                buffer_add(buffer, "null");
                continue;
            }
            kind -= 10;
            if (kind < 4)
                item = target; // the box holds the value; strings and nested lists are the pointer itself
            else
                item = (const char *)&target;
        }
        switch (kind)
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
            buffer_add(buffer, nl_char_to_str(*(const int32_t *)item));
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

void *nl_box(int64_t bits)
{
    int64_t *box = nl_alloc(sizeof *box);
    *box = bits;
    return box;
}

// An object is a type tag followed by 8-byte field slots, all zero until the compiled code fills them.
void *nl_object_new(int64_t size, int64_t tag)
{
    int64_t *object = nl_alloc_refs((size_t)size);
    memset(object, 0, (size_t)size);
    object[0] = tag;
    return object;
}
