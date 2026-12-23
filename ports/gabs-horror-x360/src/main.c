// Gabs Horror 3D, Xbox 360: menu de musicas e jogo de ritmo.
#include <pthread.h>
#include "adpcm.h"
#include "game.h"
#include "world.h"
#include "xsdk/audio.h"
#include "xsdk/gpu.h"
#include "xsdk/kernel.h"
#include "xsdk/log.h"
#include "xsdk/present.h"
#include "xsdk/texture.h"
#include "xsdk/thread.h"

#define DIR "game:\\data\\"
static uint32_t canvas[W * H] __attribute__((aligned(16)));
static Assets assets;
static Adpcm song;
static volatile int stop, paused, ended;
static Scene scene;

static void *feed(void *unused)
{
	(void)unused;
	xsdk_thread_move(2);
	while (!stop && !ended) {
		if (paused) { xsdk_thread_sleep(5); continue; }
		float *out;
		if (!NT_SUCCESS(xsdk_audio_next_frame(100, &out))) continue;
		memset(out, 0, XSDK_AUDIO_FRAME_FLOATS * sizeof *out);
		for (int i = 0; i < XSDK_AUDIO_FRAME_SAMPLES; i++) {
			int16_t s[2];
			if (!adpcm_next(&song, s)) { ended = 1; break; }
			out[XSDK_AUDIO_FRONT_LEFT * XSDK_AUDIO_FRAME_SAMPLES + i] = s[0] / 32768.0f;
			out[XSDK_AUDIO_FRONT_RIGHT * XSDK_AUDIO_FRAME_SAMPLES + i] = s[1] / 32768.0f;
		}
		xsdk_audio_queue_frame();
	}
	return 0;
}

static XsdkTexture frame;
static int show(void)
{
	uint32_t address;
	if (!NT_SUCCESS(xsdk_present_begin(&address, 5000))) return 0;
	xsdk_texture_attach(&frame, xsdk_present_pixels(address));
	xsdk_texture_upload_rows(&frame, 0, 0, H, canvas, W * 4);
	xsdk_present_end();
	return 1;
}
static unsigned pad(void)
{
	INPUT_STATE in = { 0 };
	return XamInputGetState(0, 0, &in) == ERROR_SUCCESS ? in.gamepad.buttons : 0;
}

static const char *play(const Song *s)
{
	char path[128];
	int count = 0;
	snprintf(path, sizeof path, DIR "%s.chr", s->name);
	Note *n = load_chart(path, &count);
	snprintf(path, sizeof path, DIR "%s.wav", s->audio);
	if (!n || !adpcm_open(&song, path)) { free(n); return "Falha ao carregar musica"; }
	const char *result = "Musica interrompida";
	draw_menu(canvas, &assets, 0, (int)(s - assets.songs), "Carregando...");
	show();
	if (!load_scene(&scene, DIR, s->scene)) xsdk_log_write("sem cena para %s", s->name);
	pthread_t thread;
	stop = paused = ended = 0;
	if (!NT_SUCCESS(xsdk_audio_open(XSDK_AUDIO_FRAMES_AHEAD_MAX))) { result = "Falha no audio"; goto close_file; }
	if (pthread_create(&thread, 0, feed, 0)) { result = "Falha na thread"; goto close_audio; }
	Play p;
	play_init(&p);
	unsigned old = pad();
	XsdkAudioStats stats;
	const char *rating = "";
	int rating_until = 0, last = 0;
	for (;;) {
		xsdk_audio_stats(&stats);
		// quadros tocados de 256 amostras a 48 kHz = 16/3 ms cada
		const int now = (int)((uint64_t)stats.played * 16 / 3);
		const unsigned b = pad(), hit = b & ~old;
		old = b;
		if (hit & INPUT_GAMEPAD_BACK) break;
		if (hit & INPUT_GAMEPAD_START) paused = !paused;
		// esquerda, baixo, cima, direita: direcional ou X, A, Y, B
		const unsigned mask[4] = { INPUT_GAMEPAD_DPAD_LEFT | INPUT_GAMEPAD_X, INPUT_GAMEPAD_DPAD_DOWN | INPUT_GAMEPAD_A,
			INPUT_GAMEPAD_DPAD_UP | INPUT_GAMEPAD_Y, INPUT_GAMEPAD_DPAD_RIGHT | INPUT_GAMEPAD_B };
		unsigned held = 0;
		for (int l = 0; l < 4; l++) {
			if (b & mask[l]) held |= 1u << l;
			if (!paused && hit & mask[l]) {
				const char *r = press(&p, n, count, l, now);
				if (r) { rating = r; rating_until = now + 400; sing(&scene, 2, l, now, 0); }
			}
		}
		if (!paused) {
			hold(&p, n, count, held, now, now - last);
			last = now;
			expire(&p, n, count, now);
			for (int i = 0; i < count && (int)n[i].t <= now; i++)
				if (!n[i].player && !n[i].done) {
					n[i].done = 1;
					sing(&scene, 1, n[i].lane, now, n[i].len);
				}
		}
		draw_play(canvas, &assets, n, count, &p, now, held, paused ? "PAUSA" : now < rating_until ? rating : "", &scene);
		if (!show()) break;
		if (p.health <= 0) { result = "Voce perdeu"; break; }
		if (ended || now > (int)n[count - 1].t + n[count - 1].len + 3000) {
			static char final[64];
			snprintf(final, sizeof final, "Fim: %d pontos, %d%% de acerto", p.score, accuracy(&p));
			result = final;
			break;
		}
	}
	stop = 1;
	pthread_join(thread, 0);
close_audio:
	xsdk_audio_close();
close_file:
	fclose(song.f);
	free(n);
	return result;
}

int main(void)
{
	if (!load_assets(&assets, DIR)) { xsdk_log_write("FAIL: recursos em data"); return 1; }
	uint32_t width = 0, height = 0;
	if (!NT_SUCCESS(xsdk_gpu_open()) || !NT_SUCCESS(xsdk_present_open(XSDK_DISPLAY_720P, 2, 2, &width, &height))
		|| width != W || height != H) return 1;
	if (!NT_SUCCESS(xsdk_texture_init(&frame, XSDK_FORMAT_A8R8G8B8, W, H, 1, true))) return 1;
	if (!world_init()) xsdk_log_write("FAIL: shaders 3D");
	int sel[2] = { 0 }, mode = 0;
	unsigned old = 0;
	const char *message = 0;
	for (;;) {
		const unsigned b = pad(), hit = b & ~old;
		old = b;
		const int count = mode ? assets.nworlds : assets.count;
		if (hit & INPUT_GAMEPAD_BACK) break;
		if (hit & INPUT_GAMEPAD_Y && assets.nworlds) { mode ^= 1; message = 0; continue; }
		if (hit & INPUT_GAMEPAD_DPAD_UP) sel[mode] = (sel[mode] + count - 1) % count;
		if (hit & INPUT_GAMEPAD_DPAD_DOWN) sel[mode] = (sel[mode] + 1) % count;
		if (hit & INPUT_GAMEPAD_A) {
			if (mode) {
				draw_menu(canvas, &assets, mode, sel[mode], "Carregando...");
				show();
				message = explore(DIR, assets.worlds[sel[mode]].file);
			} else {
				message = play(&assets.songs[sel[mode]]);
			}
			old = pad();
		}
		draw_menu(canvas, &assets, mode, sel[mode], message ? message
			: mode ? "A: abrir   Y: musicas   BACK: sair" : "A: jogar   Y: 3D   BACK: sair");
		if (!show()) break;
	}
	xsdk_present_close();
	xsdk_gpu_close();
	return 0;
}
