// Regras do jogo de ritmo, portaveis. Tempo em ms.
#include <stdint.h>
typedef struct { uint32_t t; uint16_t len; uint8_t lane, kind, player, done; } Note;
typedef struct {
	int score, combo, best, hits, misses;
	float health;
	float loss_multiplier, gain_multiplier;
	int termination;
	int max_hold_ms, expire_cursor, opponent_cursor;
	int dodge_started_ms, dodge_until, dodge_cooldown_until;
	int last_note_kind;
} Play; // health 0..1; multiplicadores vêm dos eventos da música
enum { NOTE_NORMAL, NOTE_HURT, NOTE_SUICIDE, NOTE_MUDDLE, NOTE_MAJIN, NOTE_GF_SING, NOTE_NO_ANIM, HIT_WINDOW = 160 };
// Armadilhas: Hurt, Suicide e Muddle nao devem ser tocadas.
static inline int avoid(const Note *n) { return n->kind == NOTE_HURT || n->kind == NOTE_SUICIDE || n->kind == NOTE_MUDDLE; }
static inline void play_init(Play *p) { *p = (Play){ .health = 0.5f, .loss_multiplier = 1.0f, .gain_multiplier = 1.0f, .dodge_started_ms = -1, .dodge_until = -1, .dodge_cooldown_until = 0 }; }
// QT: 0.222 s de esquiva + 0.102 s de recarga, medidos no relogio da musica.
#define DODGE_DURATION_MS 222
#define DODGE_COOLDOWN_MS 102
static inline int dodge_start(Play *p, int song_time_ms)
{
	if (song_time_ms < 0 || song_time_ms < p->dodge_until || song_time_ms < p->dodge_cooldown_until) return 0;
	p->dodge_started_ms = song_time_ms;
	p->dodge_until = song_time_ms + DODGE_DURATION_MS;
	p->dodge_cooldown_until = p->dodge_until + DODGE_COOLDOWN_MS;
	return 1;
}
static inline int dodge_active(const Play *p, int song_time_ms)
{
	return p->dodge_until >= 0 && song_time_ms < p->dodge_until;
}
// O evento original protege somente impactos cujo Due cai dentro da janela.
static inline int dodge_covers_impact(const Play *p, int impact_due_ms)
{
	return p->dodge_started_ms >= 0 && impact_due_ms >= p->dodge_started_ms && impact_due_ms <= p->dodge_until;
}
/* EOF do decoder so conclui a faixa quando todos os blocos foram reproduzidos. */
static inline int audio_queue_drained(int ended, unsigned played, unsigned queued)
{
	return ended && played >= queued;
}
static inline void play_set_multipliers(Play *p, float loss, float gain);
// Identifica o nome sem depender do prefixo usado pelo catalogo de mods.
static inline int play_name_contains(const char *name, const char *needle)
{
	if (!name || !needle || !*needle) return 0;
	for (; *name; name++) {
		const char *a = name, *b = needle;
		int matched = 1;
		while (*b) {
			if (!*a) { matched = 0; break; }
			unsigned char ca = (unsigned char)*a++, cb = (unsigned char)*b++;
			if (ca >= 'A' && ca <= 'Z') ca = (unsigned char)(ca + ('a' - 'A'));
			if (cb >= 'A' && cb <= 'Z') cb = (unsigned char)(cb + ('a' - 'A'));
			if (ca != cb) { matched = 0; break; }
		}
		if (matched) return 1;
	}
	return 0;
}
// Valores do evento normal de Termination extraidos de code12.js.
static inline void play_init_song(Play *p, int termination)
{
	play_init(p);
	p->termination = !!termination;
	if (p->termination) play_set_multipliers(p, 1.288f, 1.051f);
}
static inline void play_set_multipliers(Play *p, float loss, float gain)
{
	p->loss_multiplier = loss >= 0.0f ? loss : 0.0f;
	p->gain_multiplier = gain >= 0.0f ? gain : 0.0f;
}
static inline void hurt(Play *p, float v)
{
	float damage = v * p->loss_multiplier;
	p->health = p->health > damage ? p->health - damage : 0.0f;
	p->combo = 0;
}
static inline void heal(Play *p, float v)
{
	float gain = v * p->gain_multiplier;
	p->health = p->health + gain < 1.0f ? p->health + gain : 1.0f;
}
static inline int note_lower_bound(const Note *n, int count, int time)
{
	int lo = 0, hi = count;
	while (lo < hi) {
		int mid = lo + (hi - lo) / 2;
		if ((int)n[mid].t < time) lo = mid + 1;
		else hi = mid;
	}
	return lo;
}
static inline const char *press(Play *p, Note *n, int count, int lane, int now)
{
	Note *best = 0;
	int bd = HIT_WINDOW + 1;
	for (int i = note_lower_bound(n, count, now - HIT_WINDOW); i < count; i++) {
		int d = (int)n[i].t - now;
		if (d > HIT_WINDOW) break;
		if (d < 0) d = -d;
		if (n[i].player && !n[i].done && n[i].lane == lane && d < bd) { best = &n[i]; bd = d; }
	}
	if (!best) return 0;
	best->done = 1;
	p->last_note_kind = best->kind;
	if (avoid(best)) {
		// A esquiva tambem neutraliza o dano de armadilhas cujo Due cai na janela QT.
		if (!dodge_covers_impact(p, (int)best->t))
			hurt(p, best->kind == NOTE_SUICIDE ? 0.0275f : best->kind == NOTE_MUDDLE ? 0.035f : p->termination ? 0.024f : 0.15f);
		if (best->kind == NOTE_MUDDLE) p->score -= 10;
		p->misses++;
		return "EVITE!";
	}
	best->done = 2;
	p->score += bd <= 45 ? 350 : bd <= 90 ? 200 : 100;
	p->hits++;
	if (++p->combo > p->best) p->best = p->combo;
	heal(p, 0.02f);
	return bd <= 45 ? "PERFEITO" : bd <= 90 ? "BOM" : "OK";
}
// Notas longas acertadas rendem pontos e vida enquanto o botao fica apertado.
static inline void hold(Play *p, const Note *n, int count, unsigned held, int now, int dt)
{
	for (int i = note_lower_bound(n, count, now - p->max_hold_ms); i < count && (int)n[i].t <= now; i++)
		if (n[i].player && n[i].done == 2 && (held >> n[i].lane & 1) && now <= (int)n[i].t + n[i].len) {
			p->score += dt / 4;
			heal(p, dt * 0.00005f);
		}
}
static inline int accuracy(const Play *p) { return p->hits + p->misses ? p->hits * 100 / (p->hits + p->misses) : 100; }
static inline void expire(Play *p, Note *n, int count, int now)
{
	while (p->expire_cursor < count && (int)n[p->expire_cursor].t < now - HIT_WINDOW) {
		Note *note = &n[p->expire_cursor++];
		if (!note->done) {
			note->done = 1;
			if (note->player && !avoid(note)) {
				p->misses++;
				// A esquiva QT protege o impacto da nota se o Due cair na janela ativa.
				if (!dodge_covers_impact(p, (int)note->t)) hurt(p, 0.04f);
			}
		}
	}
}
