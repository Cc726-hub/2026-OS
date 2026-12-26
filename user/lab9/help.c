#include <stdarg.h>
#include "help.h"

void
sys_exit(int code)
{
    syscall(SYS_exit, code);
    __builtin_unreachable();
}

int
same_string(const char *left, const char *right)
{
    while (*left && *left == *right) {
        left++;
        right++;
    }
    return *left == *right;
}

static void
put_string(int fd, const char *text)
{
    const char *end = text;
    while (*end)
        end++;
    sys_write(fd, end - text, text);
}

void
require(int condition, const char *message)
{
    if (!condition) {
        put_string(STDERR, message);
        put_string(STDOUT, "\n");
        sys_exit(1);
    }
}

static void
put_int(int fd, int value)
{
    char bytes[12];
    unsigned pos = sizeof(bytes);
    unsigned magnitude = value < 0 ? 0U - (unsigned)value : (unsigned)value;
    do {
        bytes[--pos] = '0' + magnitude % 10;
        magnitude /= 10;
    } while (magnitude);
    if (value < 0)
        bytes[--pos] = '-';
    sys_write(fd, sizeof(bytes) - pos, bytes + pos);
}

void
fprintf(int fd, const char *format, ...)
{
    va_list args;
    va_start(args, format);
    while (*format) {
        const char *start = format;
        while (*format && *format != '%')
            format++;
        if (format != start)
            sys_write(fd, format - start, start);
        if (!*format || !*++format)
            break;
        if (*format == 's')
            put_string(fd, va_arg(args, const char *));
        else if (*format == 'd')
            put_int(fd, va_arg(args, int));
        else if (*format == '%')
            sys_write(fd, 1, format);
        format++;
    }
    va_end(args);
}

void
print_fstat(const file_stat_t *info, const char *name)
{
    static const char *const types[] = {"data", "dir", "device"};
    const char *type = info->type <= INODE_TYPE_DEVICE ? types[info->type] : "unknown";
    fprintf(STDOUT, "file %s: type = %s, inum = %d, nlink = %d, size = %d, offset = %d\n",
            name, type, (int)info->inode_num, (int)info->nlink,
            (int)info->size, (int)info->offset);
}

void
print_dentries(const dentry_t *entries, long len, const char *name)
{
    fprintf(STDOUT, "directory %s:\n", name);
    for (unsigned i = 0; i < len / (long)sizeof(*entries); i++)
        fprintf(STDOUT, "dentry %d: inum = %d, name = %s\n",
                (int)i, (int)entries[i].inode_num, entries[i].name);
}
