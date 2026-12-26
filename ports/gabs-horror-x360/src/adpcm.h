// Leitor de WAV IMA ADPCM estereo (cabecalho little-endian), portavel.
#include <stdint.h>
#include <stdio.h>
#include <string.h>
typedef struct { FILE *f; int align, have, pos; int16_t pcm[2 * 4096]; } Adpcm;
static unsigned le16(const uint8_t *b) { return b[0] | b[1] << 8; }
static uint32_t le32(const uint8_t *b) { return le16(b) | (uint32_t)le16(b + 2) << 16; }
static int adpcm_open(Adpcm *a, const char *path)
{
	uint8_t h[32];
	memset(a, 0, sizeof *a);
	if (!(a->f = fopen(path, "rb"))) return 0;
	setvbuf(a->f, 0, _IOFBF, 256 * 1024); // menos idas ao disco: audio sem engasgo
	if (fread(h, 1, 12, a->f) != 12 || memcmp(h, "RIFF", 4)) goto fail;
	while (fread(h, 1, 8, a->f) == 8) {
		uint32_t size = le32(h + 4);
		if (!memcmp(h, "data", 4)) {
			if (a->align > 8 && a->align <= 4096) return 1;
			break;
		}
		if (!memcmp(h, "fmt ", 4) && size >= 16) {
			if (fread(h, 1, 16, a->f) != 16 || le16(h) != 0x11 || le16(h + 2) != 2) break;
			a->align = le16(h + 12);
			size -= 16;
		}
		fseek(a->f, size + (size & 1), SEEK_CUR);
	}
fail:
	fclose(a->f);
	a->f = 0;
	return 0;
}
static int adpcm_block(Adpcm *a)
{
	static const int step[89] = { 7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60,
		66, 73, 80, 88, 97, 107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598,
		658, 724, 796, 876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026,
		4428, 4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350,
		22385, 24623, 27086, 29794, 32767 };
	static const int move[8] = { -1, -1, -1, -1, 2, 4, 6, 8 };
	uint8_t b[4096];
	int got = fread(b, 1, a->align, a->f);
	if (got <= 8) return 0;
	int pred[2], index[2], groups = (got - 8) / 8;
	for (int c = 0; c < 2; c++) {
		pred[c] = (int16_t)le16(b + 4 * c);
		index[c] = b[4 * c + 2] > 88 ? 88 : b[4 * c + 2];
		a->pcm[c] = pred[c];
	}
	for (int g = 0; g < groups; g++)
		for (int c = 0; c < 2; c++)
			for (int k = 0; k < 8; k++) {
				int v = b[8 + g * 8 + c * 4 + k / 2] >> (k & 1) * 4 & 15, s = step[index[c]];
				int d = (2 * (v & 7) + 1) * s >> 3;
				pred[c] += v & 8 ? -d : d;
				pred[c] = pred[c] > 32767 ? 32767 : pred[c] < -32768 ? -32768 : pred[c];
				index[c] += move[v & 7];
				index[c] = index[c] < 0 ? 0 : index[c] > 88 ? 88 : index[c];
				a->pcm[2 * (1 + g * 8 + k) + c] = pred[c];
			}
	a->have = 1 + groups * 8;
	a->pos = 0;
	return 1;
}
// Proxima amostra estereo; 0 no fim.
static int adpcm_next(Adpcm *a, int16_t out[2])
{
	if (a->pos >= a->have && !adpcm_block(a)) return 0;
	out[0] = a->pcm[2 * a->pos];
	out[1] = a->pcm[2 * a->pos + 1];
	a->pos++;
	return 1;
}
