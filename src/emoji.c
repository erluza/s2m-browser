#include "emoji.h"
#include "emoji16.h"

int s2m_emoji_index(unsigned int cp)
{
    int i;
    for (i = 0; i < S2M_EMOJI_COUNT; ++i)
        if (s2m_emoji_cp[i] == cp)
            return i;
    return -1;
}

const unsigned int *s2m_emoji_pixels(int index)
{
    if (index < 0 || index >= S2M_EMOJI_COUNT)
        return 0;
    return s2m_emoji_px[index];
}
