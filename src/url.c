#include "s2m.h"

#include <string.h>

static int has_scheme(const char *s)
{
    const char *p = strstr(s, "://");
    if (p == NULL)
        return 0;
    if (p == s)
        return 0;
    return 1;
}

static int normalize_path(const char *in, char *out, int cap)
{
    int o = 0;
    int i = 0;
    int absolute = in[0] == '/';
    if (absolute && o < cap - 1)
        out[o++] = '/';
    while (in[i] != 0) {
        int start, len;
        while (in[i] == '/')
            i++;
        start = i;
        while (in[i] != 0 && in[i] != '/')
            i++;
        len = i - start;
        if (len == 0)
            continue;
        if (len == 1 && in[start] == '.')
            continue;
        if (len == 2 && in[start] == '.' && in[start + 1] == '.') {
            if (o > (absolute ? 1 : 0)) {
                if (o > 0 && out[o - 1] == '/')
                    o--;
                while (o > (absolute ? 1 : 0) && out[o - 1] != '/')
                    o--;
            }
            continue;
        }
        if (o > 0 && out[o - 1] != '/' && o < cap - 1)
            out[o++] = '/';
        if (o + len < cap - 1) {
            memcpy(out + o, in + start, (size_t)len);
            o += len;
        }
    }
    if (o == 0 && cap > 1) {
        out[o++] = '/';
    }
    out[o] = 0;
    return o;
}

int s2m_url_join(const char *base, const char *rel, char *out, int cap)
{
    const char *sep;
    char scheme[16];
    char auth[256];
    char path[1024];
    int alen, plen;
    if (base == NULL || rel == NULL || out == NULL || cap <= 0)
        return -1;
    if (has_scheme(rel)) {
        if ((int)strlen(rel) >= cap)
            return -1;
        strcpy(out, rel);
        return 0;
    }
    sep = strstr(base, "://");
    if (sep == NULL) {
        if (rel[0] == '/') {
            if ((int)strlen(rel) >= cap)
                return -1;
            strcpy(out, rel);
            return 0;
        }
        if ((int)(strlen(base) + strlen(rel)) + 2 >= cap)
            return -1;
        strcpy(out, base);
        if (base[0] != 0 && out[strlen(out) - 1] != '/')
            strcat(out, "/");
        strcat(out, rel);
        return 0;
    }
    alen = (int)(sep - base);
    if (alen >= (int)sizeof(scheme))
        alen = (int)sizeof(scheme) - 1;
    memcpy(scheme, base, (size_t)alen);
    scheme[alen] = 0;
    {
        const char *a = sep + 3;
        const char *slash = strchr(a, '/');
        int n = slash != NULL ? (int)(slash - a) : (int)strlen(a);
        if (n >= (int)sizeof(auth))
            return -1;
        memcpy(auth, a, (size_t)n);
        auth[n] = 0;
        if (slash != NULL) {
            strncpy(path, slash, sizeof(path) - 1);
            path[sizeof(path) - 1] = 0;
        } else {
            strcpy(path, "/");
        }
    }
    if (rel[0] == '#') {
        char *hash = strchr(path, '#');
        if (hash != NULL)
            *hash = 0;
        if ((int)(strlen(scheme) + 3 + strlen(auth) + strlen(path) + strlen(rel)) >= cap)
            return -1;
        sprintf(out, "%s://%s%s%s", scheme, auth, path, rel);
        return 0;
    }
    if (rel[0] == '?') {
        char *q = strchr(path, '?');
        char *h = strchr(path, '#');
        if (q != NULL)
            *q = 0;
        else if (h != NULL)
            *h = 0;
        if ((int)(strlen(scheme) + 3 + strlen(auth) + strlen(path) + strlen(rel)) >= cap)
            return -1;
        sprintf(out, "%s://%s%s%s", scheme, auth, path, rel);
        return 0;
    }
    if (rel[0] == '/' && rel[1] == '/') {
        if ((int)(strlen(scheme) + 3 + strlen(rel)) >= cap)
            return -1;
        sprintf(out, "%s:%s", scheme, rel);
        return 0;
    }
    if (rel[0] == '/') {
        if ((int)(strlen(scheme) + 3 + strlen(auth) + strlen(rel)) >= cap)
            return -1;
        sprintf(out, "%s://%s%s", scheme, auth, rel);
        return 0;
    }
    {
        char dir[1024];
        char joined[2048];
        char norm[2048];
        char *slash = strrchr(path, '/');
        if (slash != NULL) {
            int n = (int)(slash - path) + 1;
            if (n >= (int)sizeof(dir))
                n = (int)sizeof(dir) - 1;
            memcpy(dir, path, (size_t)n);
            dir[n] = 0;
        } else {
            strcpy(dir, "/");
        }
        if ((int)(strlen(dir) + strlen(rel)) >= (int)sizeof(joined))
            return -1;
        strcpy(joined, dir);
        strcat(joined, rel);
        plen = normalize_path(joined, norm, (int)sizeof(norm));
        (void)plen;
        if ((int)(strlen(scheme) + 3 + strlen(auth) + strlen(norm)) >= cap)
            return -1;
        sprintf(out, "%s://%s%s", scheme, auth, norm);
        return 0;
    }
}
