// PC: desenha quadros de uma musica de data/ e mede o tempo. uso: host_render <data/> <saida_prefixo> ms...
#include <time.h>
#include "game.h"
static uint32_t c[W * H];
int main(int argc, char **argv)
{
	static Assets a;
	static Scene sc;
	char path[256], prefix[256];
	int count = 0;
	if (argc < 4 || !load_assets(&a, argv[1])) return 1;
	const Song *s = &a.songs[0];
	snprintf(path, sizeof path, "%s%s.chr", argv[1], s->chart);
	Note *n = load_chart(path, &count);
	if (!n || !load_scene(&sc, argv[1], s->scene)) return 1;
	snprintf(prefix, sizeof prefix, "%s%s", argv[1], s->audio);
	stagefx_load(prefix, argv[1]);
	printf("legendas %d efeitos %d batida %d\n", stagefx.nsubs, stagefx.on, stage_beat_ms);
	Play p;
	play_init(&p);
	fx_reset();
	fx_opt = 1;
	int cursor = 0, k = 3, frames = 0;
	double spent = 0;
	for (int now = 0; k < argc; now += 16) {
		while (cursor < count && (int)n[cursor].t <= now) {
			Note *note = &n[cursor++];
			sing(&sc, note->player ? 2 : 1, note->lane, now, note->len);
			if (note->player) { press(&p, n, count, note->lane, now); fx_hit(note->lane, now, 1); }
			else note->done = 1;
		}
		const int want = atoi(argv[k]);
		struct timespec x, y;
		clock_gettime(CLOCK_MONOTONIC, &x);
		draw_play(c, &a, n, count, &p, now, 0, "", &sc, 0);
		clock_gettime(CLOCK_MONOTONIC, &y);
		spent += (y.tv_sec - x.tv_sec) * 1e3 + (y.tv_nsec - x.tv_nsec) / 1e6;
		frames++;
		if (now >= want) {
			snprintf(path, sizeof path, "%s%d.ppm", argv[2], k - 3);
			FILE *f = fopen(path, "wb");
			fprintf(f, "P6 %d %d 255\n", W, H);
			for (int i = 0; i < W * H; i++) { uint8_t q[3] = { c[i] >> 16, c[i] >> 8, c[i] }; fwrite(q, 1, 3, f); }
			fclose(f);
			k++;
		}
	}
	printf("%d quadros, %.3f ms por quadro no PC\n", frames, spent / frames);
	stagefx_free();
	free_scene(&sc);
	free(n);
	return 0;
}
