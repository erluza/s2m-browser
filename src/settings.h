#ifndef S2M_SETTINGS_H
#define S2M_SETTINGS_H

#define S2M_MAX_BOOKMARKS 64
#define S2M_MAX_HISTORY 32

typedef struct S2M_Bookmark {
    char title[96];
    char url[512];
} S2M_Bookmark;

typedef struct S2M_Settings {
    int images;          /* load and draw <img> */
    int dark;            /* dark page/hull theme */
    int scrollbar;       /* draw the page scrollbar */
    int network_on_boot; /* bring up DHCP during the loading screen */
    int aspect;          /* 0 = 4:3, 1 = 16:9 */
    int start_mode;      /* 0 start page, 1 last URL, 2 home */
    int proxy_mode;      /* 0 off, 1 https via proxy, 2 all via proxy */
    char home[512];
    char proxy[256];     /* "auto" or host[:port]; empty = none */
    char last_url[512];
} S2M_Settings;

typedef struct S2M_Profile {
    S2M_Settings settings;
    S2M_Bookmark bookmarks[S2M_MAX_BOOKMARKS];
    int nbookmarks;
    char history[S2M_MAX_HISTORY][512];
    int nhistory;
    char storage[160];
} S2M_Profile;

void s2m_settings_defaults(S2M_Settings *s);
void s2m_profile_init(S2M_Profile *p);
int s2m_profile_load(S2M_Profile *p);
int s2m_profile_save(const S2M_Profile *p);

int s2m_profile_bookmark_find(const S2M_Profile *p, const char *url);
int s2m_profile_bookmark_add(S2M_Profile *p, const char *title, const char *url);
int s2m_profile_bookmark_remove(S2M_Profile *p, int index);
void s2m_profile_history_add(S2M_Profile *p, const char *url);
void s2m_profile_history_clear(S2M_Profile *p);
void s2m_profile_reset(S2M_Profile *p);

#endif
