#include "core/string.h"

/* Kernel string library — no libc dependency.
 * These are called by GCC's -ffreestanding code-generation paths too. */

void *memcpy(void *dst, const void *src, size_t n) {
    uint8_t       *d = (uint8_t *)dst;
    const uint8_t *s = (const uint8_t *)src;
    while (n--) *d++ = *s++;
    return dst;
}

void *memmove(void *dst, const void *src, size_t n) {
    uint8_t       *d = (uint8_t *)dst;
    const uint8_t *s = (const uint8_t *)src;
    if (d < s) {
        while (n--) *d++ = *s++;
    } else {
        d += n; s += n;
        while (n--) *--d = *--s;
    }
    return dst;
}

void *memset(void *dst, int c, size_t n) {
    uint8_t *d = (uint8_t *)dst;
    while (n--) *d++ = (uint8_t)c;
    return dst;
}

int memcmp(const void *a, const void *b, size_t n) {
    const uint8_t *p = (const uint8_t *)a;
    const uint8_t *q = (const uint8_t *)b;
    while (n--) {
        if (*p != *q) return (int)*p - (int)*q;
        p++; q++;
    }
    return 0;
}

size_t strlen(const char *s) {
    size_t n = 0;
    while (*s++) n++;
    return n;
}

size_t strnlen(const char *s, size_t max) {
    size_t n = 0;
    while (n < max && *s++) n++;
    return n;
}

int strcmp(const char *a, const char *b) {
    while (*a && (*a == *b)) { a++; b++; }
    return (unsigned char)*a - (unsigned char)*b;
}

int strncmp(const char *a, const char *b, size_t n) {
    while (n-- && *a && (*a == *b)) { a++; b++; }
    if (n == (size_t)-1) return 0;
    return (unsigned char)*a - (unsigned char)*b;
}

char *strcpy(char *dst, const char *src) {
    char *d = dst;
    while ((*d++ = *src++));
    return dst;
}

char *strncpy(char *dst, const char *src, size_t n) {
    char *d = dst;
    while (n && (*d++ = *src++)) n--;
    while (n--) *d++ = '\0';
    return dst;
}

char *strchr(const char *s, int c) {
    while (*s) {
        if (*s == (char)c) return (char *)s;
        s++;
    }
    return (c == '\0') ? (char *)s : NULL;
}

char *strrchr(const char *s, int c) {
    const char *last = NULL;
    while (*s) {
        if (*s == (char)c) last = s;
        s++;
    }
    return (c == '\0') ? (char *)s : (char *)last;
}

/* strtol: convert string to long integer (base 8, 10, or 16) */
long strtol(const char *s, char **endptr, int base) {
    long  result = 0;
    int   sign   = 1;

    while (*s == ' ' || *s == '\t') s++;

    if (*s == '-') { sign = -1; s++; }
    else if (*s == '+') { s++; }

    if (base == 0 || base == 16) {
        if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) {
            base = 16; s += 2;
        }
    }
    if (base == 0 && *s == '0') { base = 8; s++; }
    if (base == 0) base = 10;

    while (*s) {
        int digit;
        if (*s >= '0' && *s <= '9')      digit = *s - '0';
        else if (*s >= 'a' && *s <= 'f') digit = *s - 'a' + 10;
        else if (*s >= 'A' && *s <= 'F') digit = *s - 'A' + 10;
        else break;
        if (digit >= base) break;
        result = result * base + digit;
        s++;
    }
    if (endptr) *endptr = (char *)s;
    return result * sign;
}

unsigned long strtoul(const char *s, char **endptr, int base) {
    return (unsigned long)strtol(s, endptr, base);
}

int snprintf(char *buf, size_t size, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(buf, size, fmt, ap);
    va_end(ap);
    return n;
}

/* Minimal vsnprintf — supports %c %s %d %u %x %p %% with width and zero-padding */
int vsnprintf(char *buf, size_t size, const char *fmt, va_list ap) {
    size_t pos = 0;

#define EMIT(c) do { if (pos + 1 < size) buf[pos++] = (c); } while (0)

    while (*fmt) {
        if (*fmt != '%') { EMIT(*fmt++); continue; }
        fmt++;

        /* Flags */
        bool zero_pad = false;
        if (*fmt == '0') { zero_pad = true; fmt++; }

        /* Width */
        int width = 0;
        while (*fmt >= '0' && *fmt <= '9') { width = width * 10 + (*fmt++ - '0'); }

        /* Specifier */
        switch (*fmt++) {
            case 'c': {
                char c = (char)va_arg(ap, int);
                EMIT(c);
                break;
            }
            case 's': {
                const char *s = va_arg(ap, const char *);
                if (!s) s = "(null)";
                while (*s) EMIT(*s++);
                break;
            }
            case 'd': {
                long val = va_arg(ap, long);
                char tmp[24]; int len = 0;
                if (val < 0) { EMIT('-'); val = -val; }
                if (val == 0) { tmp[len++] = '0'; }
                while (val > 0) { tmp[len++] = '0' + (int)(val % 10); val /= 10; }
                for (int i = len; i < width; i++) EMIT(zero_pad ? '0' : ' ');
                for (int i = len - 1; i >= 0; i--) EMIT(tmp[i]);
                break;
            }
            case 'u': {
                unsigned long val = va_arg(ap, unsigned long);
                char tmp[24]; int len = 0;
                if (val == 0) { tmp[len++] = '0'; }
                while (val > 0) { tmp[len++] = '0' + (int)(val % 10); val /= 10; }
                for (int i = len; i < width; i++) EMIT(zero_pad ? '0' : ' ');
                for (int i = len - 1; i >= 0; i--) EMIT(tmp[i]);
                break;
            }
            case 'x':
            case 'X': {
                unsigned long val = va_arg(ap, unsigned long);
                const char *hex = (*(fmt-1) == 'X') ? "0123456789ABCDEF"
                                                     : "0123456789abcdef";
                char tmp[18]; int len = 0;
                if (val == 0) { tmp[len++] = '0'; }
                while (val > 0) { tmp[len++] = hex[val & 0xF]; val >>= 4; }
                for (int i = len; i < width; i++) EMIT(zero_pad ? '0' : ' ');
                for (int i = len - 1; i >= 0; i--) EMIT(tmp[i]);
                break;
            }
            case 'p': {
                uintptr_t val = (uintptr_t)va_arg(ap, void *);
                EMIT('0'); EMIT('x');
                char tmp[18]; int len = 0;
                if (val == 0) { tmp[len++] = '0'; }
                while (val > 0) { tmp[len++] = "0123456789abcdef"[val & 0xF]; val >>= 4; }
                while (len < 16) tmp[len++] = '0';  /* always full 16-digit pointer */
                for (int i = len - 1; i >= 0; i--) EMIT(tmp[i]);
                break;
            }
            case '%':
                EMIT('%');
                break;
            default:
                EMIT('?');
                break;
        }
    }

    if (size > 0) buf[pos < size ? pos : size - 1] = '\0';
    return (int)pos;

#undef EMIT
}
