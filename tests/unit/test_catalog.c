/* The list of recordings: which file names count, their order and what can be removed. */
#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "catalog.h"

static md_recording_t entry(const char *file)
{
    md_recording_t r;
    assert(catalog_parse(file, &r) == 0);
    return r;
}

int main(void)
{
    md_recording_t r = entry("md-1796692556-28471347.mdr");
    assert(!strcmp(r.id, "md-1796692556-28471347") && r.started_s == 1796692556ull);
    assert(!strcmp(entry("md-5-6-7.mdr").id, "md-5-6-7"));
    static const char *const refused[] = {
        "md-.mdr", "md-1.mdr", "md-1-.mdr", "md-1-2.mdr.bak", "md-1-2", "md-1-2-.mdr", "../md-1-2.mdr",
        "md-1-2/../../etc.mdr", "xx-1-2.mdr", "md-1-2-3-4.mdr", "md-1111111111111111111111111-2222222222222.mdr",
    };
    for (size_t i = 0; i < sizeof refused / sizeof refused[0]; i++)
        assert(catalog_parse(refused[i], &r) != 0);

    static catalog_t c;
    md_recording_t b = entry("md-200-1.mdr"), a = entry("md-100-1.mdr"), d = entry("md-300-1.mdr");
    catalog_put(&c, &b);
    catalog_put(&c, &d);
    catalog_put(&c, &a);
    static md_recordings_reply_t list;
    catalog_list(&c, &list);
    assert(list.n == 3 && list.total == 3 && !strcmp(list.item[0].id, "md-300-1") && !strcmp(list.item[2].id, "md-100-1"));

    uint64_t before = c.version;
    b.bytes = 42;
    catalog_put(&c, &b);                                    /* replaces, does not add */
    assert(c.n == 3 && c.item[catalog_find(&c, "md-200-1")].bytes == 42 && c.version != before);

    assert(catalog_find(&c, "md-999-1") == -1 && catalog_find(&c, "") == -1);
    catalog_remove(&c, -1);
    assert(c.n == 3);
    catalog_remove(&c, catalog_find(&c, "md-200-1"));
    assert(c.n == 2 && catalog_find(&c, "md-200-1") == -1);

    for (unsigned i = 0; i < CATALOG_MAX + 10; i++) {       /* full: the oldest leave the list */
        char file[40];
        snprintf(file, sizeof file, "md-%u-9.mdr", 1000 + i);
        md_recording_t x = entry(file);
        catalog_put(&c, &x);
    }
    catalog_list(&c, &list);
    assert(c.n == CATALOG_MAX && list.n == MD_RECORDINGS && list.total == CATALOG_MAX);
    assert(list.item[0].started_s == 1000 + CATALOG_MAX + 9);

    puts("test_catalog: ok");
    return 0;
}
