#include <stdio.h>
#include <string.h>
#include "progress.h"

int main(void)
{
    Song songs[4] = {0};
    int records[4] = {1200, 800, 0, 3000};
    strcpy(songs[0].dir, "game:\\data\\");
    strcpy(songs[1].dir, "game:\\data\\");
    strcpy(songs[2].dir, "game:\\data\\");
    strcpy(songs[3].dir, "game:\\mods\\trans\\active\\itishe\\");
    if (progress_completed_base(songs, records, 4, "game:\\data\\") != 2) return 1;
    if (progress_itishe_unlocked(9) || !progress_itishe_unlocked(10)) return 2;
    puts("progress_test: OK");
    return 0;
}
