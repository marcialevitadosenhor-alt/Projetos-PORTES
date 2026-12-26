#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "library.h"

int main(void)
{
    LibraryEntry e[4] = { { "termination", 0 }, { "musophobia", 0 }, { "banban", 0 }, { "chara", 0 } };
    remove("/tmp/gabs-library-test.txt");
    assert(library_visible_count(e, 4) == 4);
    assert(library_index_at(e, 4, 0) == 0);
    assert(library_toggle(e, 4, 1));
    assert(library_toggle(e, 4, 3));
    assert(library_visible_count(e, 4) == 2);
    assert(library_index_at(e, 4, 0) == 0);
    assert(library_index_at(e, 4, 1) == 2);
    assert(library_index_at(e, 4, 2) == -1);
    assert(library_save(e, 4, "/tmp/gabs-library-test.txt"));
    memset(e, 0, sizeof e);
    strcpy(e[0].name, "termination"); strcpy(e[1].name, "musophobia");
    strcpy(e[2].name, "banban"); strcpy(e[3].name, "chara");
    assert(library_load(e, 4, "/tmp/gabs-library-test.txt") == 2);
    assert(e[1].hidden && e[3].hidden && !e[0].hidden && !e[2].hidden);
    assert(library_visible_count(e, 4) == 2);
    remove("/tmp/gabs-library-test.txt");
    puts("library visibility: OK");
    return 0;
}
