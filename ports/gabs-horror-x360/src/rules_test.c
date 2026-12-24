// Regras das notas. cc -Wall -Wextra src/rules_test.c -o /tmp/rules && /tmp/rules
#include <assert.h>
#include <stdio.h>
#include "rhythm.h"
static int near(float a, float b) { return a - b < 0.0001f && b - a < 0.0001f; }
static Play tap(int kind, int termination)
{
	Note n = { .t = 1000, .kind = kind, .player = 1 };
	Play p;
	play_init(&p);
	p.termination = termination;
	assert(press(&p, &n, 1, 0, 1000));
	return p;
}
int main(void)
{
	const struct { int kind, termination; float damage; } trap[] = {
		{ NOTE_HURT, 0, 0.15f }, { NOTE_HURT, 1, 0.024f }, { NOTE_SUICIDE, 0, 0.0275f }, { NOTE_MUDDLE, 0, 0.035f } };
	for (int i = 0; i < 4; i++) {
		Play p = tap(trap[i].kind, trap[i].termination);
		assert(near(p.health, 0.5f - trap[i].damage) && p.misses == 1 && !p.hits && !p.combo);
		// deixar passar nao custa nada
		Note n = { .t = 1000, .kind = trap[i].kind, .player = 1 };
		play_init(&p);
		expire(&p, &n, 1, 2000);
		assert(near(p.health, 0.5f) && !p.misses);
	}
	const int good[] = { NOTE_NORMAL, NOTE_MAJIN };
	for (int i = 0; i < 2; i++) {
		Play p = tap(good[i], 0);
		assert(p.hits == 1 && p.score == 350 && near(p.health, 0.52f));
	}
	puts("regras ok");
	return 0;
}
