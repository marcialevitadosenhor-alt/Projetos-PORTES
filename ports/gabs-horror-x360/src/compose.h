// Composicao por CPU, portavel (testada no PC). Pixels em bytes B,G,R,A.
#include <stdint.h>
typedef struct { uint32_t w, h; const uint8_t *px; } Image;
static inline void blit(uint8_t *dst, int dw, int dh, const Image *im, int x, int y)
{
	for (int j = 0; j < (int)im->h; j++) {
		if (y + j < 0 || y + j >= dh) continue;
		for (int i = 0; i < (int)im->w; i++) {
			if (x + i < 0 || x + i >= dw) continue;
			const uint8_t *s = im->px + 4 * (j * im->w + i);
			uint8_t *d = dst + 4 * ((y + j) * dw + x + i);
			const unsigned a = s[3];
			for (int c = 0; c < 3; c++) d[c] = (uint8_t)((s[c] * a + d[c] * (255 - a)) / 255);
			d[3] = 255;
		}
	}
}
static inline void compose_menu(uint8_t *dst, const Image *bg, Image button[3][2], int selected)
{
	blit(dst, 1280, 720, bg, 0, 0);
	for (int i = 0; i < 3; i++) {
		const Image *b = &button[i][i == selected ? 0 : 1];
		blit(dst, 1280, 720, b, 230 + i * 410 - (int)b->w / 2, 500 - (int)b->h / 2);
	}
}
