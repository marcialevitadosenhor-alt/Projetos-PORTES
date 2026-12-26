#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "manifest.h"

int main(void)
{
	char name[48], audio[32], chart[48], world[17], file[17];
	int scene;
	/* formato gravado por import_fnf_mods.py, com LF e CRLF */
	const char *ends[] = { "\n", "\r\n", "" };
	for (int i = 0; i < 3; i++) {
		char line[96];
		snprintf(line, sizeof line, "Musophobia (hard)|fnf-abc|-1|fnf-abc%s", ends[i]);
		assert(parse_song_line(line, name, audio, &scene, chart, world) == 4);
		assert(!strcmp(chart, "fnf-abc") && scene == -1);
		/* formato gravado por convert_3d.py; 'n' faz parte de ".scn" */
		snprintf(line, sizeof line, "Banban|w12.scn%s", ends[i]);
		assert(parse_world_line(line, name, file));
		assert(!strcmp(file, "w12.scn"));
	}
	assert(parse_song_line("happy|happy|3\n", name, audio, &scene, chart, world) == 3);
	assert(!strcmp(chart, "happy"));
	assert(parse_song_line("a|b|0|c|w1.scn\r\n", name, audio, &scene, chart, world) == 5);
	assert(!parse_song_line("a|b|0|c|../x.scn\n", name, audio, &scene, chart, world));
	assert(!parse_world_line("x|../w.scn\n", name, file));
	assert(!parse_world_line("x|abcdefghijkl.scnx\n", name, file));
	puts("manifest: OK");
	return 0;
}
