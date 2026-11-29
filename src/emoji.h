#ifndef S2M_EMOJI_H
#define S2M_EMOJI_H

/* Text tokens are 0x1F followed by (index + 1), so neither byte is NUL. */
int s2m_emoji_index(unsigned int cp);
const unsigned int *s2m_emoji_pixels(int index);

#endif
