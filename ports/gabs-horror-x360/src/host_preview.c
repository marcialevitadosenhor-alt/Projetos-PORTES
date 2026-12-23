#include <stdio.h>
#include <stdlib.h>
#include "compose.h"
static Image load(const char *dir, const char *n)
{
	char p[256]; uint8_t h[8]; snprintf(p, sizeof p, "%s/%s", dir, n);
	FILE *f = fopen(p, "rb"); if (!f || fread(h, 1, 8, f) != 8) exit(1);
	Image im = { h[2] << 8 | h[3], h[6] << 8 | h[7], 0 };
	uint8_t *px = malloc(4u * im.w * im.h); if (fread(px, 4, im.w * im.h, f) != im.w * im.h) exit(1);
	fclose(f); im.px = px; return im;
}
int main(int c, char **v)
{
	static uint8_t d[1280 * 720 * 4]; Image bg = load(v[1], "bg.raw"), b[3][2]; char n[16];
	for (int i = 0; i < 3; i++) for (int k = 0; k < 2; k++) {
		snprintf(n, sizeof n, "b%d_%s.raw", i, k ? "off" : "on"); b[i][k] = load(v[1], n); }
	compose_menu(d, &bg, b, 0);
	fwrite(d, 1, sizeof d, stdout);
}
