#ifndef S2M_PS2_NET_H
#define S2M_PS2_NET_H

int s2m_ps2_net_init(char *err, int errcap);
void s2m_ps2_net_set_proxy(const char *proxy);
void s2m_ps2_net_clear_cookies(void);
int s2m_ps2_net_ready(void);
void s2m_ps2_net_info(char *buf, int cap);
int s2m_ps2_http_get(const char *url, unsigned char **body, int *len,
                     char *final_url, int final_cap, char *err, int errcap);
int s2m_ps2_http_post(const char *url, const char *post_body,
                      unsigned char **body, int *len,
                      char *final_url, int final_cap, char *err, int errcap);

#endif
