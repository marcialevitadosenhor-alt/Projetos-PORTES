/* Extras de uma fase, lidos de arquivos ao lado da musica (prefixo = ex. data\natal_coringa):
 *   .fx      liga os efeitos (conteudo: duracao da batida em ms)
 *   .n0-.n3  sprites proprios das notas do jogador (esquerda, baixo, cima, direita)
 *   .p0-.p2  imagens que aparecem a cada 25 de combo
 *   .jmp     sustos "inicio_ms|duracao_ms|imagem" (imagem -1 = chiado)
 *   .j0-.j3  imagens de tela cheia dos sustos
 *   .sub     legendas "inicio_ms|fim_ms|texto" (UTF-8); "?" marca trecho para revisar
 * e data\subfont.raw + subfont.w, a fonte das legendas. */
#define SUB_MAX 160
#define SCARE_MAX 160
typedef struct { int at, len, image; } Scare;
typedef struct { int from, to; char text[160]; } Sub;
static struct {
	int on, nsubs, turn, turn_at, combo_shown, pop_at, pop;
	Image note[4], pops[3], font;
	uint8_t width[224];
	Sub subs[SUB_MAX];
	int nscares;
	Scare scares[SCARE_MAX];
	Image scare[4]; // carregadas antes da musica: nada de disco durante as notas
	int nzooms, zooms[1024];
} stagefx;

static void stagefx_free(void)
{
	for (int i = 0; i < 4; i++) free(stagefx.note[i].px);
	for (int i = 0; i < 3; i++) free(stagefx.pops[i].px);
	free(stagefx.font.px);
	for (int i = 0; i < 4; i++) free(stagefx.scare[i].px);
	memset(&stagefx, 0, sizeof stagefx);
	stage_beat_ms = 0;
}
/* UTF-8 -> Latin-1; o que nao existe na fonte vira '?'. */
static void sub_latin1(char *out, size_t cap, const char *in)
{
	size_t k = 0;
	while (*in && *in != '\r' && *in != '\n' && k + 1 < cap) {
		const unsigned char a = (unsigned char)*in++;
		if (a < 128) out[k++] = a;
		else if ((a == 0xC2 || a == 0xC3) && ((unsigned char)*in & 0xC0) == 0x80) out[k++] = (char)((a & 3) << 6 | (*in++ & 0x3F));
		else { while (((unsigned char)*in & 0xC0) == 0x80) in++; out[k++] = '?'; }
	}
	out[k] = 0;
}
static int sub_load(const char *path)
{
	FILE *f = fopen(path, "rb");
	if (!f) return 0;
	char line[320];
	while (stagefx.nsubs < SUB_MAX && fgets(line, sizeof line, f)) {
		Sub *s = &stagefx.subs[stagefx.nsubs];
		int from, to, used = 0;
		const char *p = !strncmp(line, "\xEF\xBB\xBF", 3) ? line + 3 : line;
		if (sscanf(p, "%d|%d|%n", &from, &to, &used) < 2 || !used || to <= from) continue;
		s->from = from;
		s->to = to;
		sub_latin1(s->text, sizeof s->text, p + used);
		if (!strcmp(s->text, "?")) snprintf(s->text, sizeof s->text, "[REVISAR TRECHO %d]", stagefx.nsubs + 1);
		if (s->text[0]) stagefx.nsubs++;
	}
	fclose(f);
	return stagefx.nsubs;
}
static void scare_load(const char *prefix)
{
	char path[256], line[64];
	snprintf(path, sizeof path, "%s.jmp", prefix);
	FILE *f = fopen(path, "rb");
	if (!f) return;
	while (stagefx.nscares < SCARE_MAX && fgets(line, sizeof line, f)) {
		Scare s;
		if (sscanf(line, "%d|%d|%d", &s.at, &s.len, &s.image) == 3 && s.len > 0 && s.image >= -1 && s.image < 4)
			stagefx.scares[stagefx.nscares++] = s;
	}
	fclose(f);
	for (int i = 0; i < 4; i++) {
		snprintf(path, sizeof path, "%s.j%d", prefix, i);
		load_image(&stagefx.scare[i], "", path);
	}
}
/* Susto: a imagem troca o fundo (as notas continuam por cima); chiado = faixas cinzas. */
static void stagefx_scare(uint32_t *c, int now)
{
	for (int i = 0; i < stagefx.nscares; i++) {
		const Scare *s = &stagefx.scares[i];
		if (now < s->at || now >= s->at + s->len) continue;
		if (s->image >= 0) {
			const Image *im = &stagefx.scare[s->image];
			if (im->px && im->w == W && im->h == H) memcpy(c, im->px, (size_t)W * H * 4);
		} else {
			unsigned seed = (unsigned)(now / 33) * 2654435761u;
			for (int k = 0; k < 40; k++) {
				seed = seed * 1103515245u + 12345u;
				blend(c, 0, (int)(seed >> 8) % H, W, 2 + (int)(seed % 5), seed & 64 ? 0xFFFFFFFF : 0xFF202020, 110);
			}
		}
	}
}
static void zoom_load(const char *prefix)
{
	char path[256];
	int t;
	snprintf(path, sizeof path, "%s.zm", prefix);
	FILE *f = fopen(path, "rb");
	if (!f) return;
	while (stagefx.nzooms < 1024 && fscanf(f, "%d", &t) == 1) stagefx.zooms[stagefx.nzooms++] = t;
	fclose(f);
}
/* Quantos pixels cortar de cada lado agora: pancada de zoom que volta em 300 ms. */
static int stagefx_zoom(int now)
{
	int lo = 0, hi = stagefx.nzooms;
	while (lo < hi) {
		const int mid = (lo + hi) / 2;
		if (stagefx.zooms[mid] <= now) lo = mid + 1; else hi = mid;
	}
	if (!lo || now - stagefx.zooms[lo - 1] >= 300) return 0;
	return (300 - (now - stagefx.zooms[lo - 1])) * 40 / 300;
}
static void stagefx_load(const char *prefix, const char *font_dir)
{
	char path[256];
	stagefx_free();
	scare_load(prefix);
	zoom_load(prefix);
	snprintf(path, sizeof path, "%s.fx", prefix);
	FILE *f = fopen(path, "rb");
	if (f) {
		int beat = 0;
		if (fscanf(f, "%d", &beat) == 1 && beat >= 200 && beat <= 2000) stage_beat_ms = beat;
		stagefx.on = 1;
		fclose(f);
		for (int i = 0; i < 4; i++) {
			snprintf(path, sizeof path, "%s.n%d", prefix, i);
			load_image(&stagefx.note[i], "", path);
		}
		for (int i = 0; i < 3; i++) {
			snprintf(path, sizeof path, "%s.p%d", prefix, i);
			load_image(&stagefx.pops[i], "", path);
		}
	}
	snprintf(path, sizeof path, "%s.sub", prefix);
	if (!sub_load(path)) return;
	snprintf(path, sizeof path, "%ssubfont.w", font_dir);
	f = fopen(path, "rb");
	const int widths = f && fread(stagefx.width, 1, sizeof stagefx.width, f) == sizeof stagefx.width;
	if (f) fclose(f);
	if (!widths || !load_image(&stagefx.font, font_dir, "subfont.raw") || stagefx.font.w != 1280 || stagefx.font.h != 364) stagefx.nsubs = 0;
}
/* Neve e pisca-pisca no ritmo (desligados na otimizacao MAXIMA). */
static void stagefx_weather(uint32_t *c, int now, int quality)
{
	if (!stagefx.on || quality >= 3) return;
	const int beat = stage_beat_ms ? stage_beat_ms : 500, step = (now < 0 ? 0 : now) / beat;
	static const uint32_t bulb[4] = { 0xFFFF4040, 0xFF50FF60, 0xFFFFD840, 0xFF50B0FF };
	for (int i = 0; i < 29; i++) {
		static const int8_t wave[9] = { 0, 8, 12, 8, 0, -8, -12, -8, 0 };
		const int x = 20 + i * 44, y = 262 + wave[x / 55 % 8];
		const uint32_t color = bulb[(i + step) % 4];
		if ((i + step) & 1) blend(c, x - 10, y - 8, 20, 22, color, 80);
		rect(c, x - 4, y - 2, 8, 11, color);
	}
	const int flakes = quality == 0 ? 90 : quality == 1 ? 60 : 30;
	for (int i = 0; i < flakes; i++) {
		const int y = (i * 131 + now * (3 + i % 4) / 40) % H, sway = (now / 24 + i * 37) % 64;
		const int x = (i * 211 + (sway < 32 ? sway : 63 - sway)) % (W - 4), size = 2 + i % 3;
		blend(c, x, y, size, size, 0xFFFFFFFF, 190);
	}
}
/* Aviso de troca de turno e a foto que comemora o combo. */
static void stagefx_events(uint32_t *c, const Assets *a, const Note *n, int count, const Play *p, int now)
{
	if (!stagefx.on) return;
	const int i = note_lower_bound(n, count, now);
	if (i < count && (int)n[i].t - now < 1100 && n[i].player + 1 != stagefx.turn) {
		stagefx.turn = n[i].player + 1;
		stagefx.turn_at = now;
	}
	if (stagefx.turn && now - stagefx.turn_at < 1100) {
		if (stagefx.turn == 1) big_text_at(c, a, 40, 66, 0xFFFF4040, 2, "VEZ DO CORINGA");
		else big_text_at(c, a, 420, 160, 0xFF60FF60, 2, "SUA VEZ!");
	}
	if (p->combo / 25 > stagefx.combo_shown && stagefx.pops[p->combo / 25 % 3].px) {
		stagefx.pop = p->combo / 25 % 3;
		stagefx.pop_at = now;
	}
	stagefx.combo_shown = p->combo / 25;
	const int age = now - stagefx.pop_at;
	if (stagefx.pop_at && age >= 0 && age < 900) {
		const Image *im = &stagefx.pops[stagefx.pop];
		const unsigned alpha = age > 650 ? (900 - age) * 255 / 250 : 255;
		sprite(c, im, 0, 0, im->w, im->h, 530, 80 - (age < 120 ? (120 - age) / 4 : 0), alpha << 24 | 0xFFFFFF);
	}
}
/* Quanto da frase cabe numa linha de 640 px; devolve as letras e a largura. */
static int sub_line(const char *t, int *width)
{
	int n = 0, cut = 0, cut_width = 0;
	*width = 0;
	while (t[n]) {
		const int g = (unsigned char)t[n] - 32, w = g >= 0 ? stagefx.width[g] : 10;
		if (*width + w > 640) break;
		if (t[n] == ' ') { cut = n; cut_width = *width; }
		*width += w;
		n++;
	}
	if (t[n] && cut) { n = cut; *width = cut_width; }
	return n;
}
/* Legenda embaixo do Coringa: 2 linhas por vez (frase longa vira duas telas), longe das notas. */
static void stagefx_subtitle(uint32_t *c, int now)
{
	const Sub *s = 0;
	for (int i = 0; i < stagefx.nsubs; i++)
		if (now >= stagefx.subs[i].from && now < stagefx.subs[i].to) { s = &stagefx.subs[i]; break; }
	if (!s) return;
	int width, lines = 0;
	for (const char *t = s->text; *t; lines++) {
		t += sub_line(t, &width);
		while (*t == ' ') t++;
	}
	const int pages = (lines + 1) / 2, page = (int)((int64_t)(now - s->from) * pages / (s->to - s->from));
	const char *t = s->text;
	for (int line = 0; line < page * 2 + 2 && *t; line++) {
		const int n = sub_line(t, &width), y = 550 + (line - page * 2) * 40;
		if (line >= page * 2) {
			int x = 355 - width / 2;
			blend(c, x - 12, y, width + 24, 40, 0xFF000000, 175);
			for (int k = 0; k < n; k++) {
				const int g = (unsigned char)t[k] - 32;
				if (g < 0) continue;
				if (g) sprite(c, &stagefx.font, g % 32 * 40, g / 32 * 52 + 4, 40, 44, x - 2, y - 2, 0xFFFFFFFF);
				x += stagefx.width[g];
			}
		}
		t += n;
		while (*t == ' ') t++;
	}
}
