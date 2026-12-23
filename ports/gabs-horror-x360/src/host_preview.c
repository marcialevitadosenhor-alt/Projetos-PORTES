// PC: desenha uma cena (PPM) e opcionalmente decodifica um WAV para PCM. uso: preview <data/> <chart> <saida.ppm> [wav pcm]
#include "adpcm.h"
#include "game.h"
int main(int argc, char **argv)
{
	static Assets a;
	static uint32_t c[W * H];
	int count = 0;
	if (argc < 4 || !load_assets(&a, argv[1])) return 1;
	Note *n = load_chart(argv[2], &count);
	if (!n) return 1;
	Play p;
	play_init(&p);
	static Scene sc;
	int number = -1;
	for (int i = 0; i < a.count; i++)
		if (strstr(argv[2], a.songs[i].name)) number = a.songs[i].scene;
	if (load_scene(&sc, argv[1], number)) sing(&sc, 1, 0, n[0].t - 300, 0);
	draw_play(c, &a, n, count, &p, n[0].t - 300, 2, "", &sc);
	FILE *f = fopen(argv[3], "wb");
	fprintf(f, "P6 %d %d 255\n", W, H);
	for (int i = 0; i < W * H; i++) { uint8_t q[3] = { c[i] >> 16, c[i] >> 8, c[i] }; fwrite(q, 1, 3, f); }
	fclose(f);
	if (argc == 6) {
		static Adpcm s;
		int16_t v[2];
		if (!adpcm_open(&s, argv[4])) return 1;
		f = fopen(argv[5], "wb");
		while (adpcm_next(&s, v)) fwrite(v, 2, 2, f);
		fclose(f);
	}
	return 0;
}
