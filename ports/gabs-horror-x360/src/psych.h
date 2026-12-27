// Mods Psych Engine lidos direto no console: game:\mods\<mod>\data\<musica>\*.json + songs\<musica>\Inst.ogg
#include <dirent.h>
#include <stdlib.h>
#if defined(__BIG_ENDIAN__) || defined(__PPC__)
#define STB_VORBIS_BIG_ENDIAN
#endif
#define STB_VORBIS_NO_PUSHDATA_API
#include "third/stb_vorbis.c"
#undef L // macros internas do vorbis que colidem com o stb_image
#undef R
#undef C
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STBI_NO_THREAD_LOCALS
#include "third/stb_image.h"
#ifdef _WIN32
#define PSEP "\\"
#else
#ifdef PSYCH_HOST
#define PSEP "/"
#else
#define PSEP "\\"
#endif
#endif

static char psych_why[64]; // motivo da ultima falha de chart, para o gabs.log
static char *psych_slurp(const char *path, long *size, long limit)
{
	FILE *f = fopen(path, "rb");
	if (!f) { snprintf(psych_why, sizeof psych_why, "nao abriu"); return 0; }
	fseek(f, 0, SEEK_END);
	const long n = ftell(f);
	fseek(f, 0, SEEK_SET);
	char *b = n > 0 && n < limit ? malloc(n + 1) : 0;
	if (!b) snprintf(psych_why, sizeof psych_why, "tamanho %ld ou sem memoria", n);
	long got = 0; // em blocos de 32 KB: nao depende de uma leitura grande unica no console
	while (b && got < n) {
		const size_t r = fread(b + got, 1, n - got < 32768 ? (size_t)(n - got) : 32768, f);
		if (!r) { snprintf(psych_why, sizeof psych_why, "leu %ld de %ld bytes", got, n); free(b); b = 0; }
		got += (long)r;
	}
	fclose(f);
	if (b) { b[n] = 0; *size = n; }
	return b;
}
// ---- JSON minimo: anda pela estrutura e so guarda o que o jogo usa ----
typedef struct { const char *p; Note *n; int count, cap, v1, depth; } Psych;
static double psych_speed; // "speed" do ultimo chart lido
static void js_space(Psych *j) { while (*j->p && (unsigned char)*j->p <= ' ') j->p++; }
static void js_string(Psych *j, char *out, int cap)
{
	int k = 0;
	if (*j->p != '"') return;
	for (j->p++; *j->p && *j->p != '"'; j->p++) {
		if (*j->p == '\\' && j->p[1]) j->p++;
		if (out && k < cap - 1) out[k++] = *j->p;
	}
	if (*j->p) j->p++;
	if (out) out[k] = 0;
}
static void js_skip(Psych *j)
{
	int level = 0;
	js_space(j);
	do {
		if (*j->p == '"') js_string(j, 0, 0);
		else if (*j->p == '{' || *j->p == '[') { level++; j->p++; }
		else if (*j->p == '}' || *j->p == ']') { if (!level) return; level--; j->p++; }
		else if (*j->p == ',' || *j->p == ':') { if (!level) return; j->p++; }
		else j->p++;
	} while (*j->p && level);
	while (*j->p && !strchr(",]}", *j->p)) j->p++;
}
static int js_open(Psych *j, char c) { js_space(j); if (*j->p != c) return 0; j->p++; return 1; }
static int js_more(Psych *j, char end)
{
	js_space(j);
	while (*j->p == ',') { j->p++; js_space(j); }
	if (*j->p == end) { j->p++; return 0; }
	return *j->p != 0;
}
// numero JSON sem usar o strtod da libc do console
static double js_number(const char *p)
{
	double v = 0, scale = 1;
	const int neg = *p == '-';
	if (neg) p++;
	while (*p >= '0' && *p <= '9') v = v * 10 + (*p++ - '0');
	if (*p == '.')
		for (p++; *p >= '0' && *p <= '9'; p++) v += (*p - '0') * (scale /= 10);
	if (*p == 'e' || *p == 'E') {
		const int down = *++p == '-';
		if (*p == '-' || *p == '+') p++;
		int e = 0;
		while (*p >= '0' && *p <= '9' && e < 400) e = e * 10 + (*p++ - '0');
		while (e--) v = down ? v / 10 : v * 10;
	}
	return neg ? -v : v;
}
// [tempo, pista, duracao, "tipo"]; a pista fica crua ate sabermos o mustHitSection
static void psych_note(Psych *j)
{
	double v[3] = { 0, -1, 0 };
	char type[32] = "";
	if (!js_open(j, '[')) { js_skip(j); return; }
	for (int i = 0; js_more(j, ']'); i++) {
		const char *before = j->p;
		if (i < 3 && *j->p != '"') v[i] = js_number(j->p);
		if (i == 3 && *j->p == '"') js_string(j, type, sizeof type);
		else js_skip(j);
		if (j->p == before) { j->p++; }
	}
	if (v[1] < 0 || v[1] > 63 || v[0] < 0) return;
	if (j->count == j->cap) {
		const int cap = j->cap ? j->cap * 2 : 1024;
		Note *n = cap <= 40960 ? realloc(j->n, cap * sizeof *n) : 0;
		if (!n) return;
		j->n = n;
		j->cap = cap;
	}
	const int hurt = strstr(type, "Hurt") || strstr(type, "hurt");
	const int len = v[2] < 0 ? 0 : v[2] > 65535 ? 65535 : (int)v[2];
	j->n[j->count++] = (Note){ (uint32_t)(v[0] + .5), len, (int)v[1], hurt ? NOTE_HURT : 0, 0, 0 };
}
static void psych_value(Psych *j);
static void psych_object(Psych *j)
{
	const int first = j->count;
	int must = 0, section = 0;
	while (js_more(j, '}')) {
		char key[24] = "";
		const char *before = j->p;
		js_string(j, key, sizeof key);
		js_space(j);
		if (*j->p == ':') j->p++;
		js_space(j);
		if (!strcmp(key, "speed")) { psych_speed = js_number(j->p); js_skip(j); }
		else if (!strcmp(key, "mustHitSection")) { must = *j->p == 't'; js_skip(j); }
		else if (!strcmp(key, "format") && *j->p == '"') {
			char f[16];
			js_string(j, f, sizeof f);
			if (!strncmp(f, "psych_v1", 8)) j->v1 = 1;
		} else if (!strcmp(key, "sectionNotes") && js_open(j, '[')) {
			section = 1;
			while (js_more(j, ']')) { const char *p = j->p; psych_note(j); if (p == j->p) j->p++; }
		} else psych_value(j);
		if (j->p == before) j->p++;
	}
	if (section)
		for (int i = first; i < j->count; i++) {
			const int k = j->n[i].lane, low = k % 8 < 4;
			j->n[i].player = j->v1 ? low : low == must;
			j->n[i].lane = k % 4;
		}
}
static void psych_value(Psych *j)
{
	js_space(j);
	if ((*j->p == '{' || *j->p == '[') && j->depth < 8) {
		const char c = *j->p++;
		j->depth++;
		if (c == '{') psych_object(j);
		else while (js_more(j, ']')) { const char *p = j->p; psych_value(j); if (p == j->p) j->p++; }
		j->depth--;
	} else js_skip(j);
}
static int psych_order(const void *a, const void *b)
{
	const Note *x = a, *y = b;
	return x->t < y->t ? -1 : x->t > y->t;
}
static Note *psych_chart(const char *path, int *count)
{
	long size;
	char *text = psych_slurp(path, &size, 8 * 1024 * 1024);
	if (!text) return 0;
	Psych j = { 0 };
	psych_speed = 0;
	j.p = !strncmp(text, "\xEF\xBB\xBF", 3) ? text + 3 : text;
	psych_value(&j);
	free(text);
	if (!j.count) { snprintf(psych_why, sizeof psych_why, "0 notas em %ld bytes", size); free(j.n); return 0; }
	qsort(j.n, j.count, sizeof *j.n, psych_order);
	int kept = 0;
	uint32_t last[8];
	int seen[8] = { 0 };
	for (int i = 0; i < j.count && kept < 20000; i++) { // remove notas empilhadas
		const int k = j.n[i].lane + 4 * j.n[i].player;
		if (seen[k] && j.n[i].t - last[k] <= 30) continue;
		seen[k] = 1;
		last[k] = j.n[i].t;
		j.n[kept++] = j.n[i];
	}
	*count = kept;
	return j.n;
}
// ---- audio OGG (Inst + Voices), convertido para 48 kHz ----
typedef struct { stb_vorbis *v; char *mem; float buf[2048], a[2], b[2]; int have, pos, done; double frac, step; } Track;
static Track psych_track[3]; // instrumental, voz (ou voz do jogador), voz do oponente
static void track_close(Track *t) { if (t->v) stb_vorbis_close(t->v); free(t->mem); memset(t, 0, sizeof *t); }
static int track_read(Track *t, float out[2])
{
	if (t->pos >= t->have) {
		t->have = stb_vorbis_get_samples_float_interleaved(t->v, 2, t->buf, 2048);
		t->pos = 0;
		if (t->have <= 0) return 0;
	}
	out[0] = t->buf[2 * t->pos];
	out[1] = t->buf[2 * t->pos + 1];
	t->pos++;
	return 1;
}
static int track_open(Track *t, const char *path)
{
	long size;
	int error = 0;
	track_close(t);
	if (!(t->mem = psych_slurp(path, &size, 40 * 1024 * 1024))) return 0;
	t->v = stb_vorbis_open_memory((unsigned char *)t->mem, (int)size, &error, 0);
	if (!t->v) { track_close(t); return 0; }
	t->step = stb_vorbis_get_info(t->v).sample_rate / 48000.0;
	t->done = !track_read(t, t->a);
	if (!track_read(t, t->b)) t->done = 1;
	return !t->done;
}
static int track_next(Track *t, float out[2])
{
	if (!t->v || t->done) return 0;
	for (int c = 0; c < 2; c++) out[c] += t->a[c] + (t->b[c] - t->a[c]) * (float)t->frac;
	for (t->frac += t->step; t->frac >= 1 && !t->done; t->frac -= 1) {
		t->a[0] = t->b[0];
		t->a[1] = t->b[1];
		if (!track_read(t, t->b)) t->done = 1;
	}
	return 1;
}
static void psych_audio_close(void) { for (int i = 0; i < 3; i++) track_close(&psych_track[i]); }
// song == 0: mod "solto", com Inst.ogg na propria pasta
static int psych_audio_open(const char *dir, const char *song)
{
	char base[192], path[256];
	psych_audio_close();
	if (song) snprintf(base, sizeof base, "%ssongs" PSEP "%s" PSEP, dir, song);
	else snprintf(base, sizeof base, "%s", dir);
	snprintf(path, sizeof path, "%sInst.ogg", base);
	if (!track_open(&psych_track[0], path)) return 0;
	snprintf(path, sizeof path, "%sVoices.ogg", base);
	if (!track_open(&psych_track[1], path)) { // Psych 0.7+: vozes separadas
		snprintf(path, sizeof path, "%sVoices-Player.ogg", base);
		track_open(&psych_track[1], path);
		snprintf(path, sizeof path, "%sVoices-Opponent.ogg", base);
		track_open(&psych_track[2], path);
	}
	return 1;
}
static int psych_next(float out[2])
{
	out[0] = out[1] = 0;
	const int alive = track_next(&psych_track[0], out);
	track_next(&psych_track[1], out);
	track_next(&psych_track[2], out);
	for (int c = 0; c < 2; c++) out[c] = out[c] > 1 ? 1 : out[c] < -1 ? -1 : out[c];
	return alive;
}
// fundo opcional: data\<musica>\fundo.png ou fundo.jpg
static uint32_t *psych_background(const char *dir, const char *song)
{
	static const char *const name[2] = { "fundo.png", "fundo.jpg" };
	for (int i = 0; i < 2; i++) {
		char path[256];
		long size;
		int w, h, c;
		if (song) snprintf(path, sizeof path, "%sdata" PSEP "%s" PSEP "%s", dir, song, name[i]);
		else snprintf(path, sizeof path, "%s%s", dir, name[i]);
		unsigned char *file = (unsigned char *)psych_slurp(path, &size, 16 * 1024 * 1024);
		if (!file) continue;
		unsigned char *rgb = stbi_info_from_memory(file, (int)size, &w, &h, &c) && w <= 4096 && h <= 4096
			? stbi_load_from_memory(file, (int)size, &w, &h, &c, 3) : 0;
		free(file);
		uint32_t *px = rgb ? malloc((size_t)W * H * 4) : 0;
		if (px)
			for (int y = 0; y < H; y++)
				for (int x = 0; x < W; x++) {
					const unsigned char *s = rgb + ((size_t)(y * h / H) * w + x * w / W) * 3;
					px[y * W + x] = 0xFF000000 | s[0] << 16 | s[1] << 8 | s[2];
				}
		stbi_image_free(rgb);
		if (px) return px;
	}
	return 0;
}
// ---- procura as musicas dentro das pastas de mod ----
static int psych_exists(const char *path) { FILE *f = fopen(path, "rb"); if (f) fclose(f); return f != 0; }
static int psych_pick_chart(const char *folder, const char *song, char *chart, size_t cap)
{
	void *d = opendir(folder);
	struct dirent *e;
	int best = 0;
	if (!d) return 0;
	while ((e = readdir(d))) {
		const size_t n = strlen(e->d_name), s = strlen(song);
		if (n < 6 || n - 5 >= cap || strcasecmp(e->d_name + n - 5, ".json")) continue;
		if (!strncasecmp(e->d_name, "events", 6) || !strncasecmp(e->d_name, "meta", 4) || !strncasecmp(e->d_name, "dialog", 6)) continue;
		int score = 1;
		if (!strncasecmp(e->d_name, song, s) && n == s + 5) score = 3;
		if (!strncasecmp(e->d_name, song, s) && n == s + 10 && !strncasecmp(e->d_name + s, "-hard", 5)) score = 4;
		if (score > best) { best = score; snprintf(chart, cap, "%.*s", (int)(n - 5), e->d_name); }
	}
	closedir(d);
	return best;
}
static int psych_add(Song *songs, int *count, int cap, const char *title, const char *mod)
{
	if (*count >= cap) return 0;
	Song *s = &songs[*count];
	snprintf(s->name, sizeof s->name, "MOD %.43s", title);
	for (int i = 0; i < *count; i++)
		if (!strcmp(songs[i].name, s->name)) { snprintf(s->name, sizeof s->name, "MOD %.20s (%.18s)", title, mod); break; }
	for (int i = 0; i < *count; i++)
		if (!strcmp(songs[i].name, s->name)) return 0;
	s->scene = -1;
	(*count)++;
	return 1;
}
// pasta com data\ e songs\ (Psych, Kade e o FNF base)
static int psych_scan_base(const char *dir, const char *mod, Song *songs, int *count, int cap)
{
	char data[176], folder[240], path[320];
	const int before = *count;
	struct dirent *song;
	snprintf(data, sizeof data, "%sdata", dir);
	void *d = opendir(data);
	if (!d) return 0;
	while ((song = readdir(d)) && *count < cap) {
		Song s = { 0 };
		if (song->d_name[0] == '.' || strlen(song->d_name) >= sizeof s.folder) continue;
		snprintf(folder, sizeof folder, "%s" PSEP "%s", data, song->d_name);
		if (!psych_pick_chart(folder, song->d_name, s.chart, sizeof s.chart)) continue;
		snprintf(s.folder, sizeof s.folder, "%s", song->d_name);
		snprintf(s.audio, sizeof s.audio, "%s", song->d_name);
		snprintf(path, sizeof path, "%ssongs" PSEP "%s" PSEP "Inst.ogg", dir, s.audio);
		if (!psych_exists(path)) { // "Dad Battle" em data e "dad-battle" em songs
			for (char *p = s.audio; *p; p++) *p = *p == ' ' ? '-' : *p >= 'A' && *p <= 'Z' ? *p + 32 : *p;
			snprintf(path, sizeof path, "%ssongs" PSEP "%s" PSEP "Inst.ogg", dir, s.audio);
			if (!psych_exists(path)) continue;
		}
		snprintf(s.dir, sizeof s.dir, "%s", dir);
		s.psych = 1;
		if (psych_add(songs, count, cap, song->d_name, mod)) {
			snprintf(s.name, sizeof s.name, "%s", songs[*count - 1].name);
			s.scene = -1;
			songs[*count - 1] = s;
		}
	}
	closedir(d);
	return *count - before;
}
// pasta solta: Inst.ogg + chart .json direto dentro dela
static void psych_scan_flat(const char *dir, const char *mod, Song *songs, int *count, int cap)
{
	char path[192], folder[128];
	Song s = { 0 };
	snprintf(path, sizeof path, "%sInst.ogg", dir);
	snprintf(folder, sizeof folder, "%.*s", (int)strlen(dir) - 1, dir);
	if (!psych_exists(path) || !psych_pick_chart(folder, mod, s.chart, sizeof s.chart)) return;
	snprintf(s.dir, sizeof s.dir, "%s", dir);
	s.psych = 2;
	if (psych_add(songs, count, cap, mod, mod)) {
		snprintf(s.name, sizeof s.name, "%s", songs[*count - 1].name);
		s.scene = -1;
		songs[*count - 1] = s;
	}
}
static void psych_scan(const char *mods, Song *songs, int *count, int cap)
{
	struct dirent *mod;
	char dir[128];
	snprintf(dir, sizeof dir, "%s" PSEP, mods);
	psych_scan_base(dir, "mods", songs, count, cap); // data\ e songs\ jogados direto em mods
	void *root = opendir(mods);
	if (!root) return;
	while ((mod = readdir(root)) && *count < cap) {
		if (mod->d_name[0] == '.' || !strcmp(mod->d_name, "data") || !strcmp(mod->d_name, "songs")) continue;
		if (snprintf(dir, sizeof dir, "%s" PSEP "%s" PSEP, mods, mod->d_name) >= (int)sizeof dir - 10) continue;
		if (psych_scan_base(dir, mod->d_name, songs, count, cap)) continue;
		psych_scan_flat(dir, mod->d_name, songs, count, cap);
		strcat(dir, "assets" PSEP); // jogo/mod completo com pasta assets
		psych_scan_base(dir, mod->d_name, songs, count, cap);
	}
	closedir(root);
}
