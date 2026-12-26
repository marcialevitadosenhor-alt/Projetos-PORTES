#ifndef GABS_MANIFEST_H
#define GABS_MANIFEST_H
/* Leitura das linhas de songs.txt e worlds.txt (testada em manifest_test.c). */
#include <stdio.h>
#include "world_name.h"

/* nome|audio|cena[|chart[|mundo.scn]] -> numero de campos lidos, ou 0 se invalida.
 * name[48], audio[32], chart[48], world[17]. A quebra de linha nunca entra num campo. */
static inline int parse_song_line(const char *line, char *name, char *audio, int *scene,
                                  char *chart, char *world)
{
	chart[0] = world[0] = 0;
	const int fields = sscanf(line, "%47[^|\r\n]|%31[^|\r\n]|%d|%47[^|\r\n]|%16[^\r\n]",
	                          name, audio, scene, chart, world);
	if (fields < 3 || (fields == 5 && !safe_world_filename(world))) return 0;
	if (fields < 4) snprintf(chart, 48, "%s", name);
	return fields;
}

/* titulo|arquivo.scn; title[48], file[17]. */
static inline int parse_world_line(const char *line, char *title, char *file)
{
	return sscanf(line, "%47[^|\r\n]|%16[^\r\n]", title, file) == 2 && safe_world_filename(file);
}
#endif
