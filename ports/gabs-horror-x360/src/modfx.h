/* Mecanicas das musicas de mods, lidas de arquivos ao lado do chart (prefixo = data\\<musica>):
 *   .spd  velocidade de rolagem do chart (como o FNF: 0,45 px/ms x speed)
 *   .ev   "C ms lugar n" troca o personagem; "D de ate" oponente drena vida; "S ms" tremor
 *   .chs  personagens das trocas (total + formato do .spr, quadros em meia resolucao) */
#ifndef GABS_MODFX_H
#define GABS_MODFX_H
#define MODFX_EVENTS 256
#define MODFX_CHARS 48
typedef struct { int t, a, b; char type; } ModEvent;
static struct {
	ModEvent ev[MODFX_EVENTS];
	int n, next, chars, drain_note, shake_at;
	Anim set[MODFX_CHARS][5], original[3][5];
	Scene *scene;
} modfx;

static void modfx_free(void)
{
	if (modfx.scene) // devolve os personagens da cena antes de liberar as trocas
		memcpy(modfx.scene->anim, modfx.original, sizeof modfx.original);
	for (int c = 0; c < modfx.chars; c++)
		for (int a = 0; a < 5; a++) {
			for (int i = 0; modfx.set[c][a].f && i < modfx.set[c][a].n; i++) free(modfx.set[c][a].f[i].im.px);
			free(modfx.set[c][a].f);
		}
	memset(&modfx, 0, sizeof modfx);
}
static int modfx_anim(FILE *f, Anim *an)
{
	uint8_t h[16];
	if (fread(h, 1, 8, f) != 8) return 0;
	const uint32_t count = be32(h);
	an->fps = be32(h + 4);
	if (count > 8 || !(an->f = calloc(count + 1, sizeof *an->f))) return 0;
	an->n = (int)count;
	for (int i = 0; i < an->n; i++) {
		Frame *fr = &an->f[i];
		if (fread(h, 1, 16, f) != 16) return 0;
		fr->x = (int32_t)be32(h);
		fr->y = (int32_t)be32(h + 4);
		fr->im.w = be32(h + 8);
		fr->im.h = be32(h + 12);
		fr->half = 1;
		if (fr->im.w < 1 || fr->im.w > W / 2 || fr->im.h < 1 || fr->im.h > H / 2) return 0;
		const size_t px = (size_t)fr->im.w * fr->im.h;
		if (!(fr->im.px = malloc(px * 4)) || fread(fr->im.px, 4, px, f) != px) return 0;
		for (size_t k = 0; k < px; k++) fr->im.px[k] = be32((uint8_t *)&fr->im.px[k]);
	}
	return 1;
}
/* Retorna a velocidade do chart, ou 0 se a musica nao tem .spd. */
static float modfx_load(const char *prefix, Scene *scene)
{
	char path[256], line[96];
	uint8_t h[4];
	float speed = 0;
	modfx_free();
	snprintf(path, sizeof path, "%s.spd", prefix);
	FILE *f = fopen(path, "rb");
	if (f) {
		if (fscanf(f, "%f", &speed) != 1 || speed < 0.3f || speed > 8) speed = 0;
		fclose(f);
	}
	snprintf(path, sizeof path, "%s.chs", prefix);
	if ((f = fopen(path, "rb"))) {
		const int total = fread(h, 1, 4, f) == 4 ? (int)be32(h) : 0;
		for (int c = 0; c < total && c < MODFX_CHARS; c++) {
			int ok = 1;
			modfx.chars = c + 1;
			for (int a = 0; ok && a < 5; a++) ok = modfx_anim(f, &modfx.set[c][a]);
			if (!ok) { // arquivo danificado ou sem memoria: libera o que ja carregou e joga sem trocas
					for (int k = 0; k <= c; k++)
						for (int a = 0; a < 5; a++) {
							for (int i = 0; modfx.set[k][a].f && i < modfx.set[k][a].n; i++) free(modfx.set[k][a].f[i].im.px);
							free(modfx.set[k][a].f);
						}
					memset(modfx.set, 0, sizeof modfx.set);
					modfx.chars = 0;
					break;
				}
		}
		fclose(f);
	}
	snprintf(path, sizeof path, "%s.ev", prefix);
	if ((f = fopen(path, "rb"))) {
		while (modfx.n < MODFX_EVENTS && fgets(line, sizeof line, f)) {
			ModEvent e = { 0, 0, 0, line[0] };
			if (sscanf(line + 1, "%d %d %d", &e.t, &e.a, &e.b) < 1) continue;
			modfx.ev[modfx.n++] = e;
		}
		fclose(f);
	}
	modfx.scene = scene;
	memcpy(modfx.original, scene->anim, sizeof modfx.original);
	return speed;
}
/* opponent_notes = notas do oponente ja tocadas (para o dreno de vida do FNF But Eos). */
static void modfx_update(int now, int opponent_notes, float *health)
{
	for (int i = 0; i < modfx.n; i++) {
		const ModEvent *e = &modfx.ev[i];
		if (e->type == 'D') {
			// vida aqui vai de 0 a 1 (FNF: 0 a 2): -0,007 por nota, nunca abaixo de 0,16
			if (now >= e->t && now <= e->a)
				for (int k = modfx.drain_note; k < opponent_notes && *health > 0.16f; k++) *health -= 0.007f;
		}
	}
	modfx.drain_note = opponent_notes;
	// eventos de tempo (C e S), na ordem em que aparecem
	for (int i = 0; i < modfx.n; i++) {
		ModEvent *e = &modfx.ev[i];
		if ((e->type != 'C' && e->type != 'S') || e->t > now) continue;
		if (e->type == 'S') modfx.shake_at = e->t;
		else if (e->a >= 0 && e->a < 3 && e->b >= 0 && e->b < modfx.chars)
			memcpy(modfx.scene->anim[e->a], modfx.set[e->b], sizeof modfx.set[e->b]);
		e->type = 0;
	}
}
static void modfx_shake(uint32_t *c, int now)
{
	const int age = now - modfx.shake_at;
	if (!modfx.shake_at || age < 0 || age >= 120) return;
	const int d = (age / 30 & 1) ? 6 : -6;
	for (int y = 0; y < H; y++)
		memmove(c + y * W + (d > 0 ? d : 0), c + y * W + (d < 0 ? -d : 0), (size_t)(W - 6) * 4);
}
#endif
