/* Persistencia portavel da biblioteca: ocultacao por ID/nome, sem apagar arquivos.
 * O chamador fornece a lista de nomes e o caminho do arquivo de preferencias.
 * Formato UTF-8 simples: um nome por linha, prefixado por "H|".
 */
#ifndef GABS_LIBRARY_H
#define GABS_LIBRARY_H
#include <stdio.h>
#include <string.h>

#define LIBRARY_MAX_SONGS 128
#define LIBRARY_NAME_MAX 48

typedef struct {
    char name[LIBRARY_NAME_MAX];
    int hidden;
} LibraryEntry;

static inline int library_load(LibraryEntry *entries, int count, const char *path)
{
    char line[LIBRARY_NAME_MAX + 4], name[LIBRARY_NAME_MAX];
    int loaded = 0;
    FILE *f;
    if (!entries || count < 0 || count > LIBRARY_MAX_SONGS || !path) return 0;
    for (int i = 0; i < count; ++i) entries[i].hidden = 0;
    f = fopen(path, "rb");
    if (!f) return 0;
    while (fgets(line, sizeof line, f)) {
        size_t n = strlen(line);
        if (n && line[n - 1] == '\n') line[--n] = 0;
        if (n && line[n - 1] == '\r') line[--n] = 0;
        if (line[0] != 'H' || line[1] != '|') continue;
        if (sscanf(line + 2, "%47[^\r\n]", name) != 1) continue;
        for (int i = 0; i < count; ++i)
            if (!strcmp(entries[i].name, name) && !entries[i].hidden) {
                entries[i].hidden = 1;
                ++loaded;
            }
    }
    fclose(f);
    return loaded;
}

static inline int library_save(const LibraryEntry *entries, int count, const char *path)
{
    FILE *f;
    if (!entries || count < 0 || count > LIBRARY_MAX_SONGS || !path) return 0;
    f = fopen(path, "wb");
    if (!f) return 0;
    for (int i = 0; i < count; ++i)
        if (entries[i].hidden && entries[i].name[0] &&
            !strchr(entries[i].name, '|') && !strchr(entries[i].name, '\\') &&
            !strchr(entries[i].name, '/') && fprintf(f, "H|%s\n", entries[i].name) < 0) {
            fclose(f);
            return 0;
        }
    if (fclose(f) != 0) return 0;
    return 1;
}

static inline int library_visible_count(const LibraryEntry *entries, int count)
{
    int visible = 0;
    if (!entries || count < 0 || count > LIBRARY_MAX_SONGS) return 0;
    for (int i = 0; i < count; ++i) visible += !entries[i].hidden;
    return visible;
}

static inline int library_index_at(const LibraryEntry *entries, int count, int visible_index)
{
    if (!entries || count < 0 || count > LIBRARY_MAX_SONGS || visible_index < 0) return -1;
    for (int i = 0; i < count; ++i)
        if (!entries[i].hidden && visible_index-- == 0) return i;
    return -1;
}

static inline int library_toggle(LibraryEntry *entries, int count, int index)
{
    if (!entries || count < 0 || count > LIBRARY_MAX_SONGS || index < 0 || index >= count) return 0;
    entries[index].hidden = !entries[index].hidden;
    return 1;
}
#endif
