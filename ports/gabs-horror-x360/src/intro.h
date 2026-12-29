// Leitor do video de abertura (MJPEG em um arquivo so). Precisa de stb_image ja incluido.
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define INTRO_W 640
#define INTRO_H 360
#define INTRO_MAX_JPEG (256 * 1024)
typedef struct { FILE *f; int fps, count, next; uint8_t jpeg[INTRO_MAX_JPEG]; } Intro;
static uint32_t intro_be32(const uint8_t *b) { return (uint32_t)b[0] << 24 | b[1] << 16 | b[2] << 8 | b[3]; }
static int intro_open(Intro *v, const char *path)
{
	uint8_t h[20];
	v->next = 0;
	if (!(v->f = fopen(path, "rb"))) return 0;
	if (fread(h, 1, 20, v->f) == 20 && !memcmp(h, "MJV1", 4) && intro_be32(h + 4) == INTRO_W &&
		intro_be32(h + 8) == INTRO_H) {
		v->fps = (int)intro_be32(h + 12);
		v->count = (int)intro_be32(h + 16);
		if (v->fps > 0 && v->fps <= 60 && v->count > 0) return 1;
	}
	fclose(v->f);
	v->f = 0;
	return 0;
}
// Decodifica o quadro "target" (pulando os atrasados). Devolve RGB para stbi_image_free, ou 0 no fim/erro.
static uint8_t *intro_frame(Intro *v, int target)
{
	uint8_t h[4];
	if (target >= v->count) return 0;
	for (;;) {
		if (fread(h, 1, 4, v->f) != 4) return 0;
		const uint32_t size = intro_be32(h);
		if (!size || size > INTRO_MAX_JPEG) return 0;
		if (v->next++ < target) {
			if (fseek(v->f, (long)size, SEEK_CUR)) return 0;
			continue;
		}
		if (fread(v->jpeg, 1, size, v->f) != size) return 0;
		int w, ht, c;
		uint8_t *rgb = stbi_load_from_memory(v->jpeg, (int)size, &w, &ht, &c, 3);
		if (rgb && (w != INTRO_W || ht != INTRO_H)) { stbi_image_free(rgb); rgb = 0; }
		return rgb;
	}
}
