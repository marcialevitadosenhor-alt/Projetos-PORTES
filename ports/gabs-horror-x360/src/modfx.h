/* Extras de um mod solto, na pasta data\<musica>\ (gerados por tools/mod_extras.py):
 *   s0.bg + s0.spr  fundo e personagens     s1.spr  segunda forma do oponente
 *   fase.ev         linhas "ms tipo valor arquivo": video, flash, barras, forma
 *   *.mjv           "MJV1", fps, total, e cada quadro JPEG 640x360 precedido do tamanho */
#define MODFX_MAX 96
typedef struct { int t, value; char type[8], arg[24]; } ModEvent;
static struct {
	ModEvent ev[MODFX_MAX];
	int count, next, form;
	char dir[224];
	Scene alt;
	FILE *video;
	int start, length, fps, frames, shown;
	uint16_t *pixels;
} modfx;

static void modfx_stop_video(void)
{
	if (modfx.video) fclose(modfx.video);
	modfx.video = 0;
	mod_draw.video = 0;
}
static void modfx_free(void)
{
	modfx_stop_video();
	free(modfx.pixels);
	free_scene(&modfx.alt);
	memset(&modfx, 0, sizeof modfx);
	memset(&mod_draw, 0, sizeof mod_draw);
}
static void modfx_load(const char *dir, Scene *scene)
{
	char path[256], line[96];
	modfx_free();
	snprintf(modfx.dir, sizeof modfx.dir, "%s", dir);
	snprintf(path, sizeof path, "%ss0.spr", dir);
	FILE *f = fopen(path, "rb");
	if (f) {
		fclose(f);
		if (!load_scene(scene, dir, 0)) xsdk_log_write("mod: falha ao carregar personagens de %s", dir);
	}
	snprintf(path, sizeof path, "%ss1.spr", dir);
	if ((f = fopen(path, "rb")) != 0) {
		fclose(f);
		load_scene(&modfx.alt, dir, 1); // s1.bg nao existe: so os personagens sao lidos abaixo
	}
	snprintf(path, sizeof path, "%sfase.ev", dir);
	if (!(f = fopen(path, "rb"))) return;
	while (modfx.count < MODFX_MAX && fgets(line, sizeof line, f)) {
		ModEvent *e = &modfx.ev[modfx.count];
		if (sscanf(line, "%d %7s %d %23s", &e->t, e->type, &e->value, e->arg) == 4) modfx.count++;
	}
	fclose(f);
	xsdk_log_write("mod: %d eventos", modfx.count);
}
static uint32_t modfx_read32(void)
{
	uint8_t h[4];
	return fread(h, 1, 4, modfx.video) == 4 ? (uint32_t)h[0] << 24 | h[1] << 16 | h[2] << 8 | h[3] : 0;
}
static void modfx_open_video(const ModEvent *e)
{
	char path[256];
	modfx_stop_video();
	snprintf(path, sizeof path, "%s%s", modfx.dir, e->arg);
	if (!(modfx.video = fopen(path, "rb"))) return;
	if (!modfx.pixels) modfx.pixels = malloc((W / 2) * (H / 2) * 2);
	if (modfx_read32() != 0x4D4A5631u || !modfx.pixels) { modfx_stop_video(); return; }
	modfx.fps = (int)modfx_read32();
	modfx.frames = (int)modfx_read32();
	modfx.start = e->t;
	modfx.length = e->value;
	modfx.shown = -1;
}
static void modfx_video_frame(int now)
{
	const int age = now - modfx.start, want = age < 0 || modfx.fps <= 0 ? -1 : (int)((long long)age * modfx.fps / 1000);
	if (age >= modfx.length || want >= modfx.frames) { modfx_stop_video(); return; }
	if (want <= modfx.shown) return;
	while (modfx.shown < want - 1) { // atrasado: pula sem decodificar
		const uint32_t n = modfx_read32();
		if (!n || n > 1u << 20 || fseek(modfx.video, (long)n, SEEK_CUR)) { modfx_stop_video(); return; }
		modfx.shown++;
	}
	const uint32_t n = modfx_read32();
	unsigned char *jpg = n && n <= 1u << 20 ? malloc(n) : 0;
	int w = 0, h = 0, comp;
	unsigned char *rgb = jpg && fread(jpg, 1, n, modfx.video) == n ? stbi_load_from_memory(jpg, (int)n, &w, &h, &comp, 3) : 0;
	free(jpg);
	if (!rgb || w != W / 2 || h != H / 2) { stbi_image_free(rgb); modfx_stop_video(); return; }
	for (int i = 0; i < w * h; i++)
		modfx.pixels[i] = (uint16_t)((rgb[3 * i] >> 3) << 11 | (rgb[3 * i + 1] >> 2) << 5 | rgb[3 * i + 2] >> 3);
	stbi_image_free(rgb);
	modfx.shown++;
	mod_draw.video = modfx.pixels;
}
static void modfx_update(Scene *scene, int now)
{
	while (modfx.next < modfx.count && modfx.ev[modfx.next].t <= now) {
		const ModEvent *e = &modfx.ev[modfx.next++];
		if (!strcmp(e->type, "video")) modfx_open_video(e);
		else if (!strcmp(e->type, "flash")) {
			mod_draw.flash = 0xFF000000u | (uint32_t)strtoul(e->arg, 0, 16);
			mod_draw.flash_at = e->t;
			mod_draw.flash_ms = e->value;
		} else if (!strcmp(e->type, "barras")) {
			mod_draw.bars_from = mod_draw.bars;
			mod_draw.bars = e->value;
			mod_draw.bars_at = e->t;
		} else if (!strcmp(e->type, "forma") && e->value != modfx.form && modfx.alt.anim[1][0].n) {
			for (int a = 0; a < 5; a++) {
				const Anim t = scene->anim[1][a];
				scene->anim[1][a] = modfx.alt.anim[1][a];
				modfx.alt.anim[1][a] = t;
			}
			modfx.form = e->value;
		}
	}
	if (modfx.video) modfx_video_frame(now);
}
