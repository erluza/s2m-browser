#include "s2m.h"

#include <string.h>
#include <strings.h>
#include "emoji.h"

void s2m_arena_init(S2M_Arena *a, void *buf, size_t cap)
{
    a->base = (unsigned char *)buf;
    a->cap = cap;
    a->used = 0;
    a->high = 0;
}

void s2m_arena_reset(S2M_Arena *a)
{
    a->used = 0;
}

void *s2m_arena_alloc(S2M_Arena *a, size_t n)
{
    size_t off = (a->used + 7u) & ~(size_t)7u;
    void *p;
    if (n == 0)
        n = 1;
    if (off > a->cap || n > a->cap - off)
        return NULL;
    p = a->base + off;
    a->used = off + n;
    if (a->used > a->high)
        a->high = a->used;
    memset(p, 0, n);
    return p;
}

size_t s2m_arena_used(const S2M_Arena *a)
{
    return a->used;
}

size_t s2m_arena_high(const S2M_Arena *a)
{
    return a->high;
}

S2M_Str s2m_str(const char *p, int len)
{
    S2M_Str s;
    s.p = p;
    s.len = len;
    return s;
}

S2M_Str s2m_str_dup(S2M_Arena *a, const char *p, int len)
{
    S2M_Str s;
    char *q;
    if (len < 0)
        len = 0;
    q = (char *)s2m_arena_alloc(a, (size_t)len + 1);
    if (q == NULL) {
        s.p = "";
        s.len = 0;
        return s;
    }
    if (len > 0 && p != NULL)
        memcpy(q, p, (size_t)len);
    q[len] = 0;
    s.p = q;
    s.len = len;
    return s;
}

int s2m_streq(S2M_Str s, const char *z)
{
    int n;
    if (z == NULL || s.p == NULL)
        return 0;
    n = (int)strlen(z);
    return s.len == n && memcmp(s.p, z, (size_t)n) == 0;
}

int s2m_str_ieq(S2M_Str s, const char *z)
{
    int n;
    if (z == NULL || s.p == NULL)
        return 0;
    n = (int)strlen(z);
    return s.len == n && strncasecmp(s.p, z, (size_t)n) == 0;
}

int s2m_str_cmp(S2M_Str a, S2M_Str b)
{
    int n = a.len < b.len ? a.len : b.len;
    int c = n > 0 ? memcmp(a.p, b.p, (size_t)n) : 0;
    if (c != 0)
        return c;
    return a.len - b.len;
}

int s2m_isspace(int c)
{
    return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f' ||
           c == '\v' || c == 0xA0;
}

/* Decode UTF-8 into Latin-1. Unsupported code points become '?'. */
int s2m_utf8_to_latin1(const char *src, int len, char *dst, int cap)
{
    int i = 0, o = 0;
    while (i < len) {
        unsigned char c = (unsigned char)src[i];
        unsigned int cp;
        int extra;
        if (c < 0x80) {
            cp = c;
            extra = 0;
        } else if ((c & 0xE0) == 0xC0) {
            cp = c & 0x1F;
            extra = 1;
        } else if ((c & 0xF0) == 0xE0) {
            cp = c & 0x0F;
            extra = 2;
        } else if ((c & 0xF8) == 0xF0) {
            cp = c & 0x07;
            extra = 3;
        } else {
            cp = '?';
            extra = 0;
        }
        if (i + extra >= len)
            cp = '?';
        else {
            int k;
            for (k = 1; k <= extra; ++k) {
                unsigned char cc = (unsigned char)src[i + k];
                if ((cc & 0xC0) != 0x80) {
                    cp = '?';
                    break;
                }
                cp = (cp << 6) | (unsigned int)(cc & 0x3F);
            }
        }
        i += extra + 1;
        if (cp < 0x20 && cp != '\n' && cp != '\t' && cp != '\r')
            cp = ' ';
        if (cp == 0x2013 || cp == 0x2014)
            cp = '-';
        else if (cp == 0x2018 || cp == 0x2019)
            cp = '\'';
        else if (cp == 0x201C || cp == 0x201D)
            cp = '"';
        else if (cp == 0x2022)
            cp = '*';
        else if (cp == 0x2026)
            cp = '.';
        else if (cp == 0x20AC)
            cp = 'E';
        else if (cp >= 0x80 && cp < 0xA0)
            cp = '?';
        if (cp > 0xFF) {
            int ej = s2m_emoji_index(cp);
            if (ej >= 0) {
                if (o < cap - 2) {
                    dst[o++] = 0x1F;
                    dst[o++] = (char)(ej + 1);
                }
                continue;
            }
            cp = '?';
        }
        if (o < cap - 1)
            dst[o++] = (char)cp;
        else
            break;
    }
    if (cap > 0)
        dst[o] = 0;
    return o;
}
