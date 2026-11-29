#include "s2m.h"

#include <string.h>

static void dump_text(FILE *out, S2M_Str s)
{
    int i;
    fputc('"', out);
    for (i = 0; i < s.len; ++i) {
        unsigned char c = (unsigned char)s.p[i];
        if (c == '"' || c == '\\') {
            fputc('\\', out);
            fputc(c, out);
        } else if (c >= 32 && c < 127) {
            fputc(c, out);
        } else if (c >= 160) {
            fputc(c, out);
        } else if (c == '\n') {
            fputs("\\n", out);
        } else if (c == '\t') {
            fputs("\\t", out);
        } else {
            fprintf(out, "\\x%02x", c);
        }
    }
    fputc('"', out);
}

void s2m_dump_layout(const S2M_Layout *l, FILE *out)
{
    int i;
    fprintf(out, "LAYOUT width=%d height=%d runs=%d links=%d rects=%d hrefs=%d images=%d truncated=%d\n",
            l->width, l->height, l->nruns, l->nlinks, l->nrects, l->nhrefs,
            l->nimages, l->truncated);
    for (i = 0; i < l->nruns; ++i) {
        const S2M_Run *r = &l->runs[i];
        fprintf(out, "RUN x=%d y=%d w=%d c=%06x b=%d u=%d s=%d link=%d ",
                r->x, r->y, r->w, (unsigned)(r->color & 0xFFFFFF), r->bold, r->underline,
                r->scale, r->href);
        dump_text(out, r->text);
        fputc('\n', out);
    }
    for (i = 0; i < l->nrects; ++i) {
        const S2M_Rect *r = &l->rects[i];
        fprintf(out, "RECT x=%d y=%d w=%d h=%d c=%06x kind=%d\n",
                r->x, r->y, r->w, r->h, (unsigned)(r->color & 0xFFFFFF), r->kind);
    }
    for (i = 0; i < l->nimages; ++i) {
        const S2M_Image *im = &l->images[i];
        fprintf(out, "IMG x=%d y=%d w=%d h=%d sw=%d sh=%d\n",
                im->x, im->y, im->w, im->h, im->sw, im->sh);
    }
    for (i = 0; i < l->nlinks; ++i) {
        const S2M_Link *k = &l->links[i];
        fprintf(out, "LINK x=%d y=%d w=%d h=%d ", k->x, k->y, k->w, k->h);
        dump_text(out, k->href);
        fputc('\n', out);
    }
    for (i = 0; i < l->nfields; ++i) {
        const S2M_FieldRect *f = &l->fields[i];
        fprintf(out, "FIELD x=%d y=%d w=%d h=%d type=%d index=%d checked=%d ",
                f->x, f->y, f->w, f->h, f->type, f->index, f->checked);
        dump_text(out, f->text);
        fputc('\n', out);
    }
}
