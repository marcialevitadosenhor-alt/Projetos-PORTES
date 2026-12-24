// Regras do jogo de ritmo, portaveis. Tempo em ms.
#include <stdint.h>
typedef struct { uint32_t t; uint16_t len; uint8_t lane, kind, player, done; } Note;
typedef struct { int score, combo, best, hits, misses; float health; int termination; } Play; // health 0..1
enum { NOTE_NORMAL, NOTE_HURT, NOTE_SUICIDE, NOTE_MUDDLE, NOTE_MAJIN, HIT_WINDOW = 160 };
// Armadilhas, como no original: Hurt, Suicide e Muddle nao devem ser tocadas.
static inline int avoid(const Note *n) { return n->kind == NOTE_HURT || n->kind == NOTE_SUICIDE || n->kind == NOTE_MUDDLE; }
static inline void play_init(Play *p) { *p = (Play){ .health = 0.5f }; }
static inline void hurt(Play *p, float v) { p->health = p->health > v ? p->health - v : 0; p->combo = 0; }
static inline const char *press(Play *p, Note *n, int count, int lane, int now)
{
	Note *best = 0;
	int bd = HIT_WINDOW + 1;
	for (int i = 0; i < count; i++) {
		int d = (int)n[i].t - now;
		if (d > HIT_WINDOW) break;
		if (d < 0) d = -d;
		if (n[i].player && !n[i].done && n[i].lane == lane && d < bd) { best = &n[i]; bd = d; }
	}
	if (!best) return 0;
	best->done = 1;
	if (avoid(best)) { // danos do original (vida 0..100, multiplicador de perda 1)
		hurt(p, best->kind == NOTE_SUICIDE ? 0.0275f : best->kind == NOTE_MUDDLE ? 0.035f : p->termination ? 0.024f : 0.15f);
		if (best->kind == NOTE_MUDDLE) p->score -= 10;
		p->misses++;
		return "EVITE!";
	}
	best->done = 2; // acertada
	p->score += bd <= 45 ? 350 : bd <= 90 ? 200 : 100;
	p->hits++;
	if (++p->combo > p->best) p->best = p->combo;
	p->health = p->health < 0.98f ? p->health + 0.02f : 1;
	return bd <= 45 ? "PERFEITO" : bd <= 90 ? "BOM" : "OK";
}
// Notas longas acertadas rendem pontos enquanto o botao fica apertado.
static inline void hold(Play *p, const Note *n, int count, unsigned held, int now, int dt)
{
	for (int i = 0; i < count && (int)n[i].t <= now; i++)
		if (n[i].player && n[i].done == 2 && (held >> n[i].lane & 1) && now <= (int)n[i].t + n[i].len) {
			p->score += dt / 4;
			p->health = p->health + dt * 0.00005f < 1 ? p->health + dt * 0.00005f : 1;
		}
}
static inline int accuracy(const Play *p) { return p->hits + p->misses ? p->hits * 100 / (p->hits + p->misses) : 100; }
static inline void expire(Play *p, Note *n, int count, int now)
{
	for (int i = 0; i < count && (int)n[i].t < now - HIT_WINDOW; i++)
		if (!n[i].done) {
			n[i].done = 1;
			if (n[i].player && !avoid(&n[i])) { p->misses++; hurt(p, 0.04f); }
		}
}
