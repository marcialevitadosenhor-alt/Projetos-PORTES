// Simulacao de regressao para cada chart convertido. uso: host_test arquivo.chr
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "rhythm.h"
static uint32_t be(const uint8_t *b) { return (uint32_t)b[0] << 24 | (uint32_t)b[1] << 16 | (uint32_t)b[2] << 8 | b[3]; }
int main(int argc, char **argv)
{
	if (argc != 2) return 2;
	uint8_t h[12];
	FILE *f = fopen(argv[1], "rb");
	if (!f || fread(h, 1, 8, f) != 8 || memcmp(h, "CHR1", 4)) return 2;
	int c = (int)be(h + 4), want = 0;
	if (c < 1 || c > 20000) return 2;
	Note *n = calloc((size_t)c, sizeof *n);
	if (!n) return 2;
	for (int i = 0; i < c; i++) {
		if (fread(h, 1, 12, f) != 12 || h[6] > 4 || (h[6] == 4 && !h[8]) || h[7] > NOTE_NO_ANIM || h[8] > 1) return 2;
		n[i] = (Note){ be(h), h[4] << 8 | h[5], h[6], h[7], h[8], 0 };
		if (i && n[i].t < n[i - 1].t) return 2;
		want += n[i].player && !avoid(&n[i]);
	}
	fclose(f);
	Play p;
	play_init(&p);
	int cursor = 0;
	for (int now = 0; now < (int)n[c - 1].t + 1000; now += 16) {
		while (cursor < c && (int)n[cursor].t <= now + 8) {
			Note *note = &n[cursor++];
			if (note->player && !avoid(note) && !note->done && abs((int)note->t - now) <= 8)
				press(&p, n, c, note->lane, now);
		}
		hold(&p, n, c, 31, now, 16);
		expire(&p, n, c, now);
	}
	printf("%s: %d/%d acertos, %d erros\n", argv[1], p.hits, want, p.misses);
	free(n);
	return p.hits != want;
}
