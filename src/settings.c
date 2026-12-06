#include "settings.h"
#include "route.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <sys/stat.h>

static char *trim(char *s)
{
    char *e;
    while (*s && isspace((unsigned char)*s))
        s++;
    e = s + strlen(s);
    while (e > s && isspace((unsigned char)e[-1]))
        *--e = 0;
    return s;
}

void s2m_settings_defaults(S2M_Settings *s)
{
    memset(s, 0, sizeof(*s));
    s->images = 1;
    s->dark = 1;
    s->scrollbar = 1;
    s->network_on_boot = 1;
    s->aspect = 1;
    s->start_mode = 0;
    s->proxy_mode = S2M_PROXY_HTTPS;
    snprintf(s->home, sizeof(s->home), "http://info.cern.ch/");
    snprintf(s->proxy, sizeof(s->proxy), "auto");
}

static const S2M_Bookmark kDefaultBookmarks[] = {
    {"CERN - The first website", "http://info.cern.ch/"},
    {"Example Domain", "http://example.com/"},
    {"S2M index", "s2m://index"},
    {"The Old Net Lite", "http://theoldnet.com/lite"},
};

void s2m_profile_init(S2M_Profile *p)
{
    size_t i;
    memset(p, 0, sizeof(*p));
    s2m_settings_defaults(&p->settings);
    snprintf(p->storage, sizeof(p->storage), "memory");
    p->nbookmarks = 0;
    for (i = 0; i < sizeof(kDefaultBookmarks) / sizeof(kDefaultBookmarks[0]); ++i)
        s2m_profile_bookmark_add(p, kDefaultBookmarks[i].title,
                                 kDefaultBookmarks[i].url);
}

#ifdef S2M_HOST
static const char *const kBases[] = {"s2m-data/", NULL};
#else
static const char *const kBases[] = {
    "host:", "mc0:/S2M/", "mass:/S2M/", NULL
};
#endif

static void make_base(const char *base)
{
    if (base == NULL)
        return;
#ifdef S2M_HOST
    mkdir("s2m-data", 0777);
#else
    if (strcmp(base, "mass:/S2M/") == 0)
        mkdir("mass:/S2M", 0777);
    else if (strcmp(base, "mc0:/S2M/") == 0)
        mkdir("mc0:/S2M", 0777);
#endif
}

static int read_text(const char *path, char *buf, int cap)
{
    FILE *f = fopen(path, "rb");
    int n;
    if (f == NULL)
        return -1;
    n = (int)fread(buf, 1, (size_t)cap - 1, f);
    fclose(f);
    if (n < 0)
        n = 0;
    buf[n] = 0;
    return n;
}

static void parse_settings(S2M_Settings *s, const char *buf)
{
    const char *p = buf;
    while (*p) {
        char line[1024];
        const char *eol = strchr(p, '\n');
        int n = eol != NULL ? (int)(eol - p) : (int)strlen(p);
        if (n >= (int)sizeof(line))
            n = (int)sizeof(line) - 1;
        memcpy(line, p, (size_t)n);
        line[n] = 0;
        if (line[0] != '#' && line[0] != ';') {
            char *eq = strchr(line, '=');
            if (eq != NULL) {
                char *key, *val;
                *eq = 0;
                key = trim(line);
                val = trim(eq + 1);
                if (strcmp(key, "images") == 0)
                    s->images = atoi(val) != 0;
                else if (strcmp(key, "dark") == 0)
                    s->dark = atoi(val) != 0;
                else if (strcmp(key, "scrollbar") == 0)
                    s->scrollbar = atoi(val) != 0;
                else if (strcmp(key, "network") == 0)
                    s->network_on_boot = atoi(val) != 0;
                else if (strcmp(key, "aspect") == 0)
                    s->aspect = atoi(val) != 0;
                else if (strcmp(key, "start_mode") == 0)
                    s->start_mode = atoi(val);
                else if (strcmp(key, "home") == 0)
                    snprintf(s->home, sizeof(s->home), "%s", val);
                else if (strcmp(key, "proxy") == 0)
                    snprintf(s->proxy, sizeof(s->proxy), "%s", val);
                else if (strcmp(key, "proxy_mode") == 0)
                    s->proxy_mode = atoi(val);
                else if (strcmp(key, "last_url") == 0)
                    snprintf(s->last_url, sizeof(s->last_url), "%s", val);
            }
        }
        if (eol == NULL)
            break;
        p = eol + 1;
    }
    if (s->start_mode < 0 || s->start_mode > 2)
        s->start_mode = 0;
    if (s->proxy_mode < S2M_PROXY_OFF || s->proxy_mode > S2M_PROXY_ALL)
        s->proxy_mode = S2M_PROXY_HTTPS;
}

static void clean_field(char *s, int cap)
{
    int i, o = 0;
    for (i = 0; s[i] && o < cap - 1; ++i) {
        unsigned char c = (unsigned char)s[i];
        if (c == '\t' || c == '\r' || c == '\n')
            c = ' ';
        s[o++] = (char)c;
    }
    s[o] = 0;
}

static void load_bookmarks(S2M_Profile *p, const char *path)
{
    char buf[65536];
    char *p2;
    if (read_text(path, buf, (int)sizeof(buf)) < 0)
        return;
    p->nbookmarks = 0;
    p2 = buf;
    while (*p2 && p->nbookmarks < S2M_MAX_BOOKMARKS) {
        char *eol = strchr(p2, '\n');
        char *tab;
        S2M_Bookmark *b;
        if (eol != NULL)
            *eol = 0;
        tab = strchr(p2, '\t');
        b = &p->bookmarks[p->nbookmarks];
        if (tab != NULL) {
            *tab = 0;
            snprintf(b->title, sizeof(b->title), "%s", trim(p2));
            snprintf(b->url, sizeof(b->url), "%s", trim(tab + 1));
        } else {
            snprintf(b->url, sizeof(b->url), "%s", trim(p2));
            b->title[0] = 0;
        }
        clean_field(b->title, (int)sizeof(b->title));
        clean_field(b->url, (int)sizeof(b->url));
        if (b->url[0] != 0)
            p->nbookmarks++;
        if (eol == NULL)
            break;
        p2 = eol + 1;
    }
}

static void load_history(S2M_Profile *p, const char *path)
{
    char buf[65536];
    char *p2;
    if (read_text(path, buf, (int)sizeof(buf)) < 0)
        return;
    p->nhistory = 0;
    p2 = buf;
    while (*p2 && p->nhistory < S2M_MAX_HISTORY) {
        char *eol = strchr(p2, '\n');
        char *u;
        if (eol != NULL)
            *eol = 0;
        u = trim(p2);
        if (*u) {
            snprintf(p->history[p->nhistory], sizeof(p->history[0]), "%s", u);
            clean_field(p->history[p->nhistory], (int)sizeof(p->history[0]));
            p->nhistory++;
        }
        if (eol == NULL)
            break;
        p2 = eol + 1;
    }
}

int s2m_profile_load(S2M_Profile *p)
{
    size_t i;
    s2m_profile_init(p);
    for (i = 0; kBases[i] != NULL; ++i) {
        char path[512];
        char buf[32768];
        snprintf(path, sizeof(path), "%ssettings.ini", kBases[i]);
        if (read_text(path, buf, (int)sizeof(buf)) >= 0) {
            parse_settings(&p->settings, buf);
            snprintf(p->storage, sizeof(p->storage), "%s", kBases[i]);
            snprintf(path, sizeof(path), "%sbookmarks.txt", kBases[i]);
            load_bookmarks(p, path);
            snprintf(path, sizeof(path), "%shistory.txt", kBases[i]);
            load_history(p, path);
            return 0;
        }
    }
    return -1;
}

static int write_settings(const char *base, const S2M_Profile *p)
{
    char path[512];
    FILE *f;
    make_base(base);
    snprintf(path, sizeof(path), "%ssettings.ini", base);
    f = fopen(path, "wb");
    if (f == NULL)
        return -1;
    fprintf(f, "images=%d\n", p->settings.images ? 1 : 0);
    fprintf(f, "dark=%d\n", p->settings.dark ? 1 : 0);
    fprintf(f, "scrollbar=%d\n", p->settings.scrollbar ? 1 : 0);
    fprintf(f, "network=%d\n", p->settings.network_on_boot ? 1 : 0);
    fprintf(f, "aspect=%d\n", p->settings.aspect ? 1 : 0);
    fprintf(f, "start_mode=%d\n", p->settings.start_mode);
    fprintf(f, "home=%s\n", p->settings.home);
    fprintf(f, "proxy=%s\n", p->settings.proxy);
    fprintf(f, "proxy_mode=%d\n", p->settings.proxy_mode);
    fprintf(f, "last_url=%s\n", p->settings.last_url);
    fclose(f);
    return 0;
}

static int write_bookmarks(const char *base, const S2M_Profile *p)
{
    char path[512];
    FILE *f;
    int i;
    snprintf(path, sizeof(path), "%sbookmarks.txt", base);
    f = fopen(path, "wb");
    if (f == NULL)
        return -1;
    for (i = 0; i < p->nbookmarks; ++i)
        fprintf(f, "%s\t%s\n", p->bookmarks[i].title, p->bookmarks[i].url);
    fclose(f);
    return 0;
}

static int write_history(const char *base, const S2M_Profile *p)
{
    char path[512];
    FILE *f;
    int i;
    snprintf(path, sizeof(path), "%shistory.txt", base);
    f = fopen(path, "wb");
    if (f == NULL)
        return -1;
    for (i = 0; i < p->nhistory; ++i)
        fprintf(f, "%s\n", p->history[i]);
    fclose(f);
    return 0;
}

int s2m_profile_save(const S2M_Profile *p)
{
    size_t i;
    for (i = 0; kBases[i] != NULL; ++i) {
        if (write_settings(kBases[i], p) == 0) {
            write_bookmarks(kBases[i], p);
            write_history(kBases[i], p);
            return 0;
        }
    }
    return -1;
}

int s2m_profile_bookmark_find(const S2M_Profile *p, const char *url)
{
    int i;
    for (i = 0; i < p->nbookmarks; ++i)
        if (strcmp(p->bookmarks[i].url, url) == 0)
            return i;
    return -1;
}

int s2m_profile_bookmark_add(S2M_Profile *p, const char *title, const char *url)
{
    int i;
    if (url == NULL || *url == 0)
        return -1;
    i = s2m_profile_bookmark_find(p, url);
    if (i < 0) {
        if (p->nbookmarks >= S2M_MAX_BOOKMARKS)
            return -1;
        i = p->nbookmarks++;
    }
    snprintf(p->bookmarks[i].title, sizeof(p->bookmarks[i].title), "%s",
             title != NULL && *title ? title : url);
    snprintf(p->bookmarks[i].url, sizeof(p->bookmarks[i].url), "%s", url);
    clean_field(p->bookmarks[i].title, (int)sizeof(p->bookmarks[i].title));
    clean_field(p->bookmarks[i].url, (int)sizeof(p->bookmarks[i].url));
    return i;
}

int s2m_profile_bookmark_remove(S2M_Profile *p, int index)
{
    int i;
    if (index < 0 || index >= p->nbookmarks)
        return -1;
    for (i = index; i + 1 < p->nbookmarks; ++i)
        p->bookmarks[i] = p->bookmarks[i + 1];
    p->nbookmarks--;
    return 0;
}

void s2m_profile_history_add(S2M_Profile *p, const char *url)
{
    int i;
    if (url == NULL || *url == 0)
        return;
    for (i = 0; i < p->nhistory; ++i)
        if (strcmp(p->history[i], url) == 0)
            break;
    if (i == p->nhistory) {
        if (p->nhistory >= S2M_MAX_HISTORY) {
            for (i = S2M_MAX_HISTORY - 1; i > 0; --i)
                snprintf(p->history[i], sizeof(p->history[0]), "%s",
                         p->history[i - 1]);
        } else {
            for (i = p->nhistory; i > 0; --i)
                snprintf(p->history[i], sizeof(p->history[0]), "%s",
                         p->history[i - 1]);
            p->nhistory++;
        }
    } else {
        for (; i > 0; --i)
            snprintf(p->history[i], sizeof(p->history[0]), "%s",
                     p->history[i - 1]);
    }
    snprintf(p->history[0], sizeof(p->history[0]), "%s", url);
    clean_field(p->history[0], (int)sizeof(p->history[0]));
}

void s2m_profile_history_clear(S2M_Profile *p)
{
    p->nhistory = 0;
}

void s2m_profile_reset(S2M_Profile *p)
{
    char storage[160];
    snprintf(storage, sizeof(storage), "%s", p->storage);
    s2m_profile_init(p);
    snprintf(p->storage, sizeof(p->storage), "%s", storage);
}
