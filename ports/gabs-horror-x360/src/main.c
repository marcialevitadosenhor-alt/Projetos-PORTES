// Gabs Horror 3D, Xbox 360: etapa 1 = menu do launcher com os recursos originais.
#include <stdio.h>
#include <stdlib.h>
#include "compose.h"
#include "xsdk/gpu.h"
#include "xsdk/kernel.h"
#include "xsdk/log.h"
#include "xsdk/present.h"
#include "xsdk/texture.h"

static uint8_t canvas[1280 * 720 * 4] __attribute__((aligned(16)));

static int load(Image *im, const char *name)
{
	char path[96];
	snprintf(path, sizeof path, "game:\\data\\%s", name);
	FILE *f = fopen(path, "rb");
	uint32_t head[2]; // o console e big-endian, como o arquivo
	if (!f || fread(head, 4, 2, f) != 2 || !head[0] || head[0] > 1280 || !head[1] || head[1] > 720) goto fail;
	const size_t size = (size_t)head[0] * head[1] * 4;
	uint8_t *px = malloc(size);
	if (!px || fread(px, 1, size, f) != size) goto fail;
	fclose(f);
	*im = (Image){ head[0], head[1], px };
	return 1;
fail:
	xsdk_log_write("FAIL: carregar %s", path);
	if (f) fclose(f);
	return 0;
}

int main(void)
{
	static Image bg, button[3][2];
	if (!load(&bg, "bg.raw")) return 1;
	for (int i = 0; i < 3; i++)
		for (int k = 0; k < 2; k++) {
			char name[16];
			snprintf(name, sizeof name, "b%d_%s.raw", i, k ? "off" : "on");
			if (!load(&button[i][k], name)) return 1;
		}
	uint32_t width = 0, height = 0;
	if (!NT_SUCCESS(xsdk_gpu_open()) || !NT_SUCCESS(xsdk_present_open(XSDK_DISPLAY_720P, 2, 1, &width, &height))
		|| width != 1280 || height != 720) {
		xsdk_log_write("FAIL: abrir o video (%ux%u)", (unsigned)width, (unsigned)height);
		return 1;
	}
	XsdkTexture frame;
	if (!NT_SUCCESS(xsdk_texture_init(&frame, XSDK_FORMAT_A8R8G8B8, width, height, 1, true))) return 1;
	int selected = 0;
	unsigned old = 0;
	for (;;) {
		INPUT_STATE in = { 0 };
		const unsigned now = XamInputGetState(0, 0, &in) == ERROR_SUCCESS ? in.gamepad.buttons : 0;
		const unsigned hit = now & ~old;
		old = now;
		if (now & INPUT_GAMEPAD_BACK) break;
		if (hit & INPUT_GAMEPAD_DPAD_LEFT) selected = (selected + 2) % 3;
		if (hit & INPUT_GAMEPAD_DPAD_RIGHT) selected = (selected + 1) % 3;
		uint32_t address;
		if (!NT_SUCCESS(xsdk_present_begin(&address, 5000))) break;
		compose_menu(canvas, &bg, button, selected);
		xsdk_texture_attach(&frame, xsdk_present_pixels(address));
		xsdk_texture_upload_rows(&frame, 0, 0, height, canvas, width * 4);
		xsdk_present_end();
	}
	xsdk_present_close();
	xsdk_gpu_close();
	return 0;
}
