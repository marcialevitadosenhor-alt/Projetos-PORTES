#ifndef GABS_PROGRESS_H
#define GABS_PROGRESS_H
#include <stddef.h>
#include <string.h>
#include "game.h"

/* Conta somente musicas originais concluidas; faixas de mods nao contam. */
static inline int progress_completed_base(const Song *songs, const int *records,
                                          int count, const char *base_dir)
{
    if (!songs || !records || !base_dir || count < 0) return 0;
    const size_t prefix = strlen(base_dir);
    int completed = 0;
    for (int i = 0; i < count; ++i)
        if (records[i] > 0 && strncmp(songs[i].dir, base_dir, prefix) == 0)
            ++completed;
    return completed;
}

static inline int progress_itishe_unlocked(int completed)
{
    return completed >= 10;
}
#endif
