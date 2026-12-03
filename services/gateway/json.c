#include "json.h"

#include <string.h>

typedef struct cursor {
    const char *p, *end;
} cursor_t;

static void space(cursor_t *c)
{
    while (c->p < c->end && (*c->p == ' ' || *c->p == '\t' || *c->p == '\r' || *c->p == '\n')) c->p++;
}

static int take(cursor_t *c, char ch)
{
    space(c);
    if (c->p >= c->end || *c->p != ch) return -1;
    c->p++;
    return 0;
}

static int string(cursor_t *c, char *out, size_t size)
{
    size_t n = 0;
    if (take(c, '"') != 0) return -1;
    while (c->p < c->end && *c->p != '"') {
        unsigned char ch = (unsigned char)*c->p++;
        if (ch < 0x20 || ch > 0x7e || ch == '\\' || n + 1 >= size) return -1;
        out[n++] = (char)ch;
    }
    out[n] = '\0';
    return take(c, '"');
}

static int number(cursor_t *c, long *out)
{
    long v = 0;
    int digits = 0;
    space(c);
    while (c->p < c->end && *c->p >= '0' && *c->p <= '9') {
        v = v * 10 + (*c->p++ - '0');
        if (++digits > 9) return -1;
    }
    *out = v;
    return digits ? 0 : -1;
}

int json_read_object(const char *body, size_t len, json_field_t *fields, int nfields)
{
    cursor_t c = { body, body + len };
    for (int i = 0; i < nfields; i++) fields[i].seen = 0;
    if (take(&c, '{') != 0) return -1;
    space(&c);
    if (c.p < c.end && *c.p == '}') {
        c.p++;
    } else {
        for (;;) {
            char name[24];
            json_field_t *f = NULL;
            if (string(&c, name, sizeof name) != 0 || take(&c, ':') != 0) return -1;
            for (int i = 0; i < nfields; i++)
                if (!strcmp(fields[i].name, name)) f = &fields[i];
            if (!f || f->seen) return -1;
            if (f->is_number ? number(&c, f->number) : string(&c, f->text, f->text_size)) return -1;
            f->seen = 1;
            if (take(&c, ',') == 0) continue;
            if (take(&c, '}') != 0) return -1;
            break;
        }
    }
    space(&c);
    return c.p == c.end ? 0 : -1;
}
