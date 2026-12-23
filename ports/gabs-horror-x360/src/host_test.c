// Robo que toca um .chr inteiro a 60 Hz. uso: host_test arquivo.chr
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include "rhythm.h"
static uint32_t be(const uint8_t *b) { return (uint32_t)b[0] << 24 | b[1] << 16 | b[2] << 8 | b[3]; }
int main(int argc, char **argv)
{
	uint8_t h[12];
	FILE *f = fopen(argv[1], "rb");
	assert(argc == 2 && f && fread(h, 1, 8, f) == 8);
	int c = be(h + 4), want = 0;
	Note *n = calloc(c, sizeof *n);
	for (int i = 0; i < c; i++) {
		assert(fread(h, 1, 12, f) == 12);
		n[i] = (Note){ be(h), h[4] << 8 | h[5], h[6], h[7], h[8], 0 };
		want += n[i].player && !avoid(&n[i]);
	}
	Play p;
	play_init(&p);
	for (int now = 0; c && now < (int)n[c - 1].t + 1000; now += 16) {
		for (int i = 0; i < c; i++)
			if (n[i].player && !n[i].done && !avoid(&n[i]) && abs((int)n[i].t - now) <= 8) press(&p, n, c, n[i].lane, now);
		hold(&p, n, c, 15, now, 16);
		expire(&p, n, c, now);
	}
	printf("%s: %d/%d acertos, %d erros\n", argv[1], p.hits, want, p.misses);
	return p.hits != want;
}
