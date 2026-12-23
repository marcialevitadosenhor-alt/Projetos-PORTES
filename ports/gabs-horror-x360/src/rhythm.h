// Regras do jogo de ritmo, portaveis. Tempo em ms.
#include <stdint.h>
typedef struct { uint32_t t; uint16_t len; uint8_t lane, kind, player, done; } Note;
typedef struct { int score, combo, best, hits, misses; float health; } Play; // health 0..1
enum { NOTE_NORMAL, NOTE_HURT, NOTE_SUICIDE, NOTE_MUDDLE, NOTE_MAJIN, HIT_WINDOW = 160 };
static inline int avoid(const Note *n) { return n->kind == NOTE_HURT; }
static inline void play_init(Play *p) { *p = (Play){ .health = 0.5f }; }
static inline void hurt(Play *p, float v) { p->health = p->health > v ? p->health - v : 0; p->combo = 0; }
static inline void press(Play *p, Note *n, int count, int lane, int now)
{
	Note *best = 0;
	int bd = HIT_WINDOW + 1;
	for (int i = 0; i < count; i++) {
		int d = (int)n[i].t - now;
		if (d > HIT_WINDOW) break;
		if (d < 0) d = -d;
		if (n[i].player && !n[i].done && n[i].lane == lane && d < bd) { best = &n[i]; bd = d; }
	}
	if (!best) return;
	best->done = 1;
	if (avoid(best)) { hurt(p, 0.2f); return; }
	p->score += bd <= 45 ? 350 : bd <= 90 ? 200 : 100;
	p->hits++;
	if (++p->combo > p->best) p->best = p->combo;
	p->health = p->health < 0.98f ? p->health + 0.02f : 1;
}
static inline void expire(Play *p, Note *n, int count, int now)
{
	for (int i = 0; i < count && (int)n[i].t < now - HIT_WINDOW; i++)
		if (!n[i].done) {
			n[i].done = 1;
			if (n[i].player && !avoid(&n[i])) { p->misses++; hurt(p, 0.04f); }
		}
}
