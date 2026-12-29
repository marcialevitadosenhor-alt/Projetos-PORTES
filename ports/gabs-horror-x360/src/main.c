// Gabs Horror 3D, Xbox 360: menu de musicas e jogo de ritmo.
#include <pthread.h>
#include <time.h>
#include <dirent.h>
#include "adpcm.h"
#include "par.h"
#define PAR_ROWS(fn, arg) par_rows(fn, arg)
#include "game.h"
#include "progress.h"
#include "modfx.h"
#include "psych.h"
#include "intro.h"
#include "world.h"
#include "qt_draw.h"
#include "xsdk/audio.h"
#include "xsdk/gpu.h"
#include "xsdk/kernel.h"
#include "xsdk/log.h"
#include "xsdk/present.h"
#include "xsdk/texture.h"
#include "xsdk/thread.h"
#include "xsdk/xam.h"

#define DATA_DIR "game:\\data\\"
static uint32_t canvas[W * H] __attribute__((aligned(16)));
static Assets assets;
static Adpcm song;
static int song_psych;
static volatile int stop, paused, ended;
static volatile unsigned audio_queued;
static Scene scene;
static Qt qt;
static QtArt qt_art;
static volatile unsigned dodge_sounds;
static volatile int qt_on;
static Scene menu_preview_scene;
static int menu_preview_index = -2, menu_preview_mode = -1;
static int world_ready;

static int audio_open_ok;
static unsigned audio_base, silent_base; // contadores no inicio da musica
static void song_stats(XsdkAudioStats *st)
{
	xsdk_audio_stats(st);
	st->played = st->played > audio_base ? st->played - audio_base : 0;
	st->silent -= silent_base;
}
static void *feed(void *unused)
{
	(void)unused;
	xsdk_thread_move(2);
	while (!stop && !ended) {
		if (paused) { xsdk_thread_sleep(5); continue; }
		float *out;
		if (!NT_SUCCESS(xsdk_audio_next_frame(100, &out))) continue;
		memset(out, 0, XSDK_AUDIO_FRAME_FLOATS * sizeof *out);
		int eof = 0;
		for (int i = 0; i < XSDK_AUDIO_FRAME_SAMPLES; i++) {
			float v[2];
			if (song_psych) {
				if (!psych_next(v)) { eof = 1; break; }
			} else {
				int16_t s[2];
				if (!adpcm_next(&song, s)) { eof = 1; break; }
				v[0] = s[0] / 32768.0f;
				v[1] = s[1] / 32768.0f;
			}
			out[XSDK_AUDIO_FRONT_LEFT * XSDK_AUDIO_FRAME_SAMPLES + i] = v[0];
			out[XSDK_AUDIO_FRONT_RIGHT * XSDK_AUDIO_FRAME_SAMPLES + i] = v[1];
		}
		if (qt_on) /* sons dos ataques no ponto exato da musica */
			qt_mix(&qt, audio_queued * XSDK_AUDIO_FRAME_SAMPLES, dodge_sounds,
				out + XSDK_AUDIO_FRONT_LEFT * XSDK_AUDIO_FRAME_SAMPLES,
				out + XSDK_AUDIO_FRONT_RIGHT * XSDK_AUDIO_FRAME_SAMPLES, XSDK_AUDIO_FRAME_SAMPLES);
		xsdk_audio_queue_frame();
		++audio_queued;
		/* EOF so vale depois que o ultimo bloco entrou na fila de reproducao. */
		if (eof) ended = 1;
	}
	return 0;
}

static Config cfg = { 1, 1, 0, 0 };
/* O desenho pode levar dezenas de ms por quadro. Uma linha so para o controle guarda cada
   toque com o relogio do audio, para nenhuma nota se perder nem chegar atrasada. */
/* LT e RT sao analogicos: viram bits proprios, com folga para nao repetir toque. */
#define BTN_LT 0x10000u
#define BTN_RT 0x20000u
static unsigned buttons_of(const INPUT_GAMEPAD *g, unsigned before)
{
	unsigned b = g->buttons;
	if (g->left_trigger > (before & BTN_LT ? 30 : 60)) b |= BTN_LT;
	if (g->right_trigger > (before & BTN_RT ? 30 : 60)) b |= BTN_RT;
	return b;
}
// esquerda, baixo, cima, direita: direcional, X A Y B, ou LT LB RB RT
static const unsigned lane_mask[4] = { INPUT_GAMEPAD_DPAD_LEFT | INPUT_GAMEPAD_X | BTN_LT,
	INPUT_GAMEPAD_DPAD_DOWN | INPUT_GAMEPAD_A | INPUT_GAMEPAD_LEFT_SHOULDER,
	INPUT_GAMEPAD_DPAD_UP | INPUT_GAMEPAD_Y | INPUT_GAMEPAD_RIGHT_SHOULDER,
	INPUT_GAMEPAD_DPAD_RIGHT | INPUT_GAMEPAD_B | BTN_RT };
static struct { int lane, time; } taps[64];
static volatile unsigned tap_head, tap_tail;
static volatile int tap_stop;
static volatile int wall_ms = -1; // relogio reserva, usado so se o driver nao consumir audio
static uint64_t clock_ms(void)
{
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return (uint64_t)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}
static int audio_ms(void)
{
	static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
	static double base, last_raw;
	static uint64_t changed;
	XsdkAudioStats st;
	if (wall_ms >= 0) return wall_ms;
	pthread_mutex_lock(&lock);
	song_stats(&st);
	const double raw = st.played * (16.0 / 3);
	const uint64_t now = clock_ms();
	if (raw != last_raw) { last_raw = raw; changed = now; }
	const double error = (double)now - base - raw;
	double value = raw;
	if (now - changed < 100) { // audio andando
		if (error > 60 || error < -60) base = (double)now - raw;
		else base += error / 64;
		value = (double)now - base;
	}
	pthread_mutex_unlock(&lock);
	return value < 0 ? 0 : (int)value;
}
static void *read_taps(void *unused)
{
	(void)unused;
	xsdk_thread_move(4);
	INPUT_STATE in = { 0 };
	unsigned old = XamInputGetState(0, 0, &in) == ERROR_SUCCESS ? buttons_of(&in.gamepad, 0) : 0;
	while (!tap_stop) {
		if (XamInputGetState(0, 0, &in) == ERROR_SUCCESS) {
			const unsigned b = buttons_of(&in.gamepad, old), hit = b & ~old;
			old = b;
			for (int l = 0; !paused && l < 4; l++)
				if ((hit & lane_mask[l]) && tap_head - tap_tail < 64) {
					taps[tap_head % 64].lane = l;
					taps[tap_head % 64].time = audio_ms() - cfg.offset;
					__sync_synchronize();
					tap_head++;
				}
		}
		xsdk_thread_sleep(4);
	}
	return 0;
}
static XsdkTexture frame;
#define CONFIG "hdd:\\gabs_horror_config.txt"
#define LIBRARY_FILE "hdd:\\gabs_horror_biblioteca.txt"
static Song all_songs[MAX_SONGS];
static LibraryEntry library_entries[MAX_SONGS];
static int all_song_count, library_selected;
static int library_original_index(const Song *song) { for (int i = 0; i < all_song_count; ++i) if (!strcmp(all_songs[i].name, song->name)) return i; return 0; }
static int itishe_unlocked_now(void)
{
    return progress_itishe_unlocked(progress_completed_base(all_songs, records, all_song_count, DATA_DIR));
}
static int itishe_song(const Song *song)
{
    return song && strstr(song->dir, "\\mods\\trans\\active\\itishe\\") != 0;
}
static void library_rebuild_assets(void) {
    assets.count = 0;
    const int unlocked = itishe_unlocked_now();
    for (int i = 0; i < all_song_count; ++i)
        if (!library_entries[i].hidden && (unlocked || !itishe_song(&all_songs[i])) && assets.count < MAX_SONGS)
            assets.songs[assets.count++] = all_songs[i];
}
static int safe_mod_component(const char *s)
{
    if (!s || !*s || strlen(s) > 47 || !strcmp(s, ".") || !strcmp(s, "..")) return 0;
    for (; *s; ++s)
        if (!( (*s >= 'a' && *s <= 'z') || (*s >= 'A' && *s <= 'Z') ||
               (*s >= '0' && *s <= '9') || *s == '-' || *s == '_' )) return 0;
    return 1;
}
static int safe_mod_song_name(const char *s)
{
    if (!s || !*s || strlen(s) > 47) return 0;
    for (; *s; ++s) {
        unsigned char ch = (unsigned char)*s;
        if (ch < 0x20 || ch == 0x7f || ch == '|' || ch == '/' || ch == '\\') return 0;
    }
    return 1;
}
static int mod_path_join(char *out, size_t cap, const char *a, const char *b, const char *c)
{
    const size_t na = strlen(a), nb = strlen(b), nc = strlen(c);
    if (na + nb + nc >= cap) return 0;
    memcpy(out, a, na);
    memcpy(out + na, b, nb);
    memcpy(out + na + nb, c, nc + 1);
    return 1;
}
static int mod_asset_exists(const char *dir, const char *base, const char *ext)
{
    char path[192];
    if (snprintf(path, sizeof path, "%s%s%s", dir, base, ext) >= (int)sizeof path) return 0;
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    fclose(f);
    return 1;
}
/* Mods externos: mods/<categoria>/active/<id>/songs.txt + WAV/CHR/cenas no mesmo diretorio. */
static void load_folder_mods(void)
{
    void *root = opendir("game:\\mods");
    struct dirent *category;
    int categories_seen = 0, manifests_seen = 0, songs_loaded = 0;
    if (!root) {
        xsdk_log_write("mods: pasta game:\\mods indisponivel; nenhum mod externo carregado");
        return;
    }
    while ((category = readdir(root)) != NULL && assets.count < MAX_SONGS) {
        char category_path[64], active_path[80];
        if (!safe_mod_component(category->d_name)) continue;
        categories_seen++;
        if (!mod_path_join(category_path, sizeof category_path, "game:\\mods\\", category->d_name, "") ||
            !mod_path_join(active_path, sizeof active_path, category_path, "\\active", "")) continue;
        /* Nao dependa de dirent.d_type: alguns filesystems do console retornam DT_UNKNOWN. */
        void *category_dir = opendir(category_path);
        if (!category_dir) continue;
        closedir(category_dir);
        void *active = opendir(active_path);
        struct dirent *mod;
        if (!active) continue;
        while ((mod = readdir(active)) != NULL && assets.count < MAX_SONGS) {
            char mod_path[128], manifest[144], line[160];
            FILE *f;
            if (!safe_mod_component(mod->d_name)) continue;
            if (!mod_path_join(mod_path, sizeof mod_path, active_path, "\\", mod->d_name)) continue;
            void *mod_dir = opendir(mod_path);
            if (!mod_dir) continue;
            closedir(mod_dir);
            size_t mod_len = strlen(mod_path);
            if (mod_len + 1 >= sizeof mod_path) continue;
            mod_path[mod_len] = '\\';
            mod_path[mod_len + 1] = 0;
            if (!mod_path_join(manifest, sizeof manifest, mod_path, "", "songs.txt")) continue;
            f = fopen(manifest, "rb");
            if (!f) continue;
            manifests_seen++;
            while (assets.count < MAX_SONGS && fgets(line, sizeof line, f)) {
                Song candidate = {0};
                char world_file[17] = {0};
                int fields = parse_song_line(line, candidate.name, candidate.audio, &candidate.scene, candidate.chart, world_file);
                if (!fields || candidate.scene < -1 || candidate.scene > 999 ||
                    !safe_mod_component(candidate.audio)) continue;
                if (fields == 5) snprintf(candidate.world_file, sizeof candidate.world_file, "%s", world_file);
                if (!safe_mod_song_name(candidate.name) || !safe_mod_component(candidate.chart) ||
                    (candidate.world_file[0] && !safe_world_filename(candidate.world_file))) continue;
                int duplicate = 0;
                for (int i = 0; i < assets.count; ++i)
                    if (!strcmp(assets.songs[i].name, candidate.name)) { duplicate = 1; break; }
                if (duplicate) continue;
                snprintf(candidate.dir, sizeof candidate.dir, "%s", mod_path);
                if (!mod_asset_exists(mod_path, candidate.audio, ".wav") ||
                    !mod_asset_exists(mod_path, candidate.chart, ".chr")) {
                    xsdk_log_write("mods: faixa %s ignorada; WAV ou CHR ausente", candidate.name);
                    continue;
                }
                assets.songs[assets.count++] = candidate;
                songs_loaded++;
            }
            fclose(f);
        }
        closedir(active);
    }
    closedir(root);
    xsdk_log_write("mods: %d categorias, %d manifestos, %d musicas carregadas", categories_seen, manifests_seen, songs_loaded);
}
static void library_init(void) {
    all_song_count = assets.count;
    for (int i = 0; i < all_song_count; ++i) {
        all_songs[i] = assets.songs[i];
        snprintf(library_entries[i].name, sizeof library_entries[i].name, "%s", all_songs[i].name);
        library_entries[i].hidden = 0;
    }
    library_load(library_entries, all_song_count, LIBRARY_FILE);
    /* O mod fica fora da lista principal ate o jogador concluir 10 fases base. */
    if (!itishe_unlocked_now())
        for (int i = 0; i < all_song_count; ++i)
            if (itishe_song(&all_songs[i])) library_entries[i].hidden = 1;
    library_rebuild_assets();
}
static void library_restore_all(void) {
    int previous[MAX_SONGS];
    for (int i = 0; i < all_song_count; ++i) {
        previous[i] = library_entries[i].hidden;
        library_entries[i].hidden = 0;
    }
    if (!library_save(library_entries, all_song_count, LIBRARY_FILE)) {
        for (int i = 0; i < all_song_count; ++i) library_entries[i].hidden = previous[i];
        xsdk_log_write("falha ao salvar restauracao da biblioteca");
    } else {
        menu_preview_index = -2;
    }
    library_rebuild_assets();
}
static void library_toggle_selected(void) {
    if (library_selected < 0 || library_selected >= all_song_count) return;
    library_toggle(library_entries, all_song_count, library_selected);
    if (!library_save(library_entries, all_song_count, LIBRARY_FILE)) {
        library_toggle(library_entries, all_song_count, library_selected);
        xsdk_log_write("falha ao salvar alteracao da biblioteca");
    } else {
        menu_preview_index = -2;
    }
    library_rebuild_assets();
}
static void load_config(void)
{
	FILE *f = fopen(CONFIG, "rb");
	Config c;
	if (f && fscanf(f, "%d %d %d", &c.gfx, &c.opt, &c.offset) == 3 && c.gfx >= 0 && c.gfx < 3 && c.opt >= 0 && c.opt < 4
		&& c.offset >= -100 && c.offset <= 100) {
		cfg.gfx = c.gfx; cfg.opt = c.opt; cfg.offset = c.offset;
		int player_only;
		if (fscanf(f, "%d", &player_only) == 1 && (player_only == 0 || player_only == 1)) cfg.player_only = player_only;
		if (fscanf(f, "%d", &player_only) == 1) down_scroll = player_only == 1;
	}
	if (f) fclose(f);
}
static void save_config(void)
{
	FILE *f = fopen(CONFIG, "wb");
	if (!f) { xsdk_log_write("sem permissao para gravar config"); return; }
	fprintf(f, "%d %d %d %d %d\n", cfg.gfx, cfg.opt, cfg.offset, cfg.player_only, down_scroll);
	fclose(f);
}
static void show_rows(int y0, int y1, void *arg)
{
	(void)arg;
	for (uint32_t *px = canvas + y0 * W, *end = canvas + y1 * W; px < end; px += 8) { // 8 por volta
		px[0] = __builtin_bswap32(px[0]); px[1] = __builtin_bswap32(px[1]);
		px[2] = __builtin_bswap32(px[2]); px[3] = __builtin_bswap32(px[3]);
		px[4] = __builtin_bswap32(px[4]); px[5] = __builtin_bswap32(px[5]);
		px[6] = __builtin_bswap32(px[6]); px[7] = __builtin_bswap32(px[7]);
	}
	xsdk_texture_upload_rows(&frame, 0, y0, y1 - y0, canvas + y0 * W, W * 4);
}
static int show(void)
{
	uint32_t address;
	if (!NT_SUCCESS(xsdk_present_begin(&address, 5000))) return 0;
	// a tela le cada pixel como B,G,R,A na memoria: sem inverter, tudo sai com filtro azul.
	// Cada quadro redesenha o canvas inteiro, entao pode inverter no proprio buffer.
	xsdk_texture_attach(&frame, xsdk_present_pixels(address));
	par_rows(show_rows, 0);
	xsdk_present_end();
	return 1;
}
static unsigned pad(void)
{
	INPUT_STATE in = { 0 };
	return XamInputGetState(0, 0, &in) == ERROR_SUCCESS ? buttons_of(&in.gamepad, 0) : 0;
}

/* Efeitos curtos de interface: onda quadrada sintetizada, sem arquivo externo. */
/* Sons de interface desligados: abrir e fechar o driver a cada toque e o suspeito do "AUDIO PARADO". */
static void ui_tone(unsigned frequency, unsigned milliseconds) { (void)frequency; (void)milliseconds; }
static void ui_move_sound(void) { ui_tone(660, 42); }
static void ui_confirm_sound(void) { ui_tone(880, 55); }

static void refresh_menu_preview(int mode, int selected)
{
    if (menu_preview_mode == mode && menu_preview_index == selected) return;
    // So le a previa do disco quando a escolha para: passar rapido pelos cartoes nao trava.
    static int wanted_mode = -1, wanted = -1, still;
    if (wanted_mode != mode || wanted != selected) {
        wanted_mode = mode; wanted = selected; still = 0;
        free_scene(&menu_preview_scene);
        menu_preview_mode = -1;
    }
    if (++still < 8) return;
    menu_preview_mode = mode;
    menu_preview_index = selected;
    free_scene(&menu_preview_scene);
    if (mode || selected < 0 || selected >= assets.count) return;
    const Song *song = &assets.songs[selected];
    if (song->scene >= 0) {
        const char *dir = song->dir[0] ? song->dir : DATA_DIR;
        if (!load_scene_preview(&menu_preview_scene, dir, song->scene))
            xsdk_log_write("menu: previa de cenario indisponivel para %s", song->name);
    }
}

static int training;
static int records[MAX_SONGS];
#define RECORDS "hdd:\\gabs_horror_recordes.txt"
static void load_records(void)
{
	FILE *f = fopen(RECORDS, "rb");
	if (!f) return;
	char line[96], name[48];
	int score;
	while (fgets(line, sizeof line, f))
		if (sscanf(line, "%47[^|]|%d", name, &score) == 2)
			for (int i = 0; i < all_song_count; i++)
				if (!strcmp(name, all_songs[i].name)) records[i] = score;
	fclose(f);
}
static void save_records(void)
{
	FILE *f = fopen(RECORDS, "wb");
	if (!f) { xsdk_log_write("sem permissao para gravar recordes"); return; }
	for (int i = 0; i < all_song_count; i++)
		if (records[i]) fprintf(f, "%s|%d\n", all_songs[i].name, records[i]);
	fclose(f);
}

static int completed_base_phases(void)
{
    return progress_completed_base(all_songs, records, all_song_count, DATA_DIR);
}
static int is_itishe_mod(const Song *song) { return itishe_song(song); }
static char unlock_message[64];

static const char RESTART[] = "";
static int song_won; // libera a cutscene final

static void play_video(const char *dir, const char *name);
static const char *play(const Song *s)
{
	char path[192];
	const char *song_dir = s->dir[0] ? s->dir : DATA_DIR;
	int count = 0;
	Note *n;
	song_psych = s->psych;
	note_px = 0.6f;
	if (s->psych) { // mod solto na pasta: le o JSON e o OGG originais
		char json[256];
		if (s->psych == 2) snprintf(json, sizeof json, "%s%s.json", song_dir, s->chart);
		else snprintf(json, sizeof json, "%sdata\\%s\\%s.json", song_dir, s->folder, s->chart);
		n = psych_chart(json, &count);
		if (psych_speed > 0.3 && psych_speed < 8) note_px = (float)(0.45 * psych_speed);
		if (!n || !psych_audio_open(song_dir, s->psych == 2 ? 0 : s->audio)) {
			xsdk_log_write("mod: falhou %s (%s)", json, n ? "Inst.ogg" : psych_why);
			free(n);
			return "Falha ao carregar o mod";
		}
	} else {
		snprintf(path, sizeof path, "%s%s.chr", song_dir, s->chart[0] ? s->chart : s->name);
		n = load_chart(path, &count);
		snprintf(path, sizeof path, "%s%s.wav", song_dir, s->audio);
		if (!n || !adpcm_open(&song, path)) { free(n); return "Falha ao carregar musica"; }
	}
	const char *result = "Musica interrompida";
	Play p;
	play_init_song(&p, play_name_contains(s->name, "termination"));
	// Calcula uma vez a maior duracao de hold para limitar os scans ao trecho ativo.
	for (int i = 0; i < count; i++)
		if (n[i].len > p.max_hold_ms) p.max_hold_ms = n[i].len;
	{ // tela de carregamento propria da faixa, se existir
		char splash_name[48];
		snprintf(splash_name, sizeof splash_name, "%s.load", s->audio);
		Image splash, normal = assets.load;
		if (load_image(&splash, song_dir, splash_name) && splash.w == W && splash.h == H) assets.load = splash;
		draw_loading(canvas, &assets, s->name);
		assets.load = normal;
		free(splash.px);
	}
	show();
	xsdk_thread_sleep(1200); // tempo de ver a tela de carregamento
	if (s->scene >= 0) {
		if (!load_scene(&scene, song_dir, s->scene))
			xsdk_log_write("sem cena para %s", s->name);
	} else {
		/* Faixas de mods sem stage usam o palco padrao, sem falso erro de arquivo. */
		free_scene(&scene);
		char bg_name[48];
		snprintf(bg_name, sizeof bg_name, "%s.bg", s->audio); // fundo proprio da faixa de mod, se houver
		if (s->psych) {
			if ((scene.bg.px = psych_background(song_dir, s->psych == 2 ? 0 : s->folder))) { scene.bg.w = W; scene.bg.h = H; }
		} else if (load_image(&scene.bg, song_dir, bg_name) && (scene.bg.w != W || scene.bg.h != H)) free_scene(&scene);
	}
	{ // legendas, sprites das notas e efeitos proprios da faixa
		char prefix[224];
		if (s->psych == 2) snprintf(prefix, sizeof prefix, "%sfase", song_dir);
		else if (s->psych) snprintf(prefix, sizeof prefix, "%sdata\\%s\\fase", song_dir, s->folder);
		else snprintf(prefix, sizeof prefix, "%s%s", song_dir, s->audio);
		stagefx_load(prefix, DATA_DIR);
		if (!s->psych) {
			const float speed = modfx_load(prefix, &scene);
			if (speed > 0) note_px = 0.45f * speed;
		}
	}
	/* notas mais rapidas que o original: mais desafio (a janela de acerto nao muda) */
	note_px *= 1.75f;
	if (note_px < 1.3f) note_px = 1.3f;
	if (note_px > 2.3f) note_px = 2.3f;
	WorldRuntime world = { 0 };
	int world_loaded = 0;
	if (s->world_file[0]) {
		if (!world_ready || !world_load(&world, song_dir, s->world_file, cfg.gfx, cfg.opt)) {
			result = "Falha ao carregar o cenario 3D da musica";
			goto close_file;
		}
		world_loaded = 1;
	}
	/* ataques de serra: so quando a musica tem arquivo .atk (Termination) */
	qt_on = 0;
	snprintf(path, sizeof path, "%s%s.atk", song_dir, s->chart[0] ? s->chart : s->name);
	if (qt_load_events(&qt, path)) {
		int ok = qt_art_load(&qt_art, DATA_DIR);
		for (int i = 0; ok && i < QT_SOUNDS; i++) {
			snprintf(path, sizeof path, DATA_DIR "qt%d.pcm", i);
			ok = qt_load_sound(&qt.sound[i], path);
		}
		if (ok) { qt_on = 1; p.termination = 1; }
		else { qt_free(&qt); result = "Arquivos do ataque de serra ausentes"; goto close_file; }
	}
	pthread_t thread;
	int finished = 0;
	stop = paused = ended = 0;
	// contagem regressiva antes da musica
	fx_reset();
	fx_opt = cfg.opt;
	static const char *const count_text[4] = { "3", "2", "1", "VAI!" };
	for (int k = 0; k < 4; k++) {
		if (world_loaded) {
			draw_play_overlay(canvas, &assets, n, count, &p, 0, 0, count_text[k], &scene, cfg.player_only);
			uint32_t address;
			if (!NT_SUCCESS(xsdk_present_begin(&address, 5000))) break;
			const int presented = world_composite_present(&world, canvas, address);
			xsdk_present_end();
			if (!presented) break;
		} else {
			draw_play(canvas, &assets, n, count, &p, 0, 0, count_text[k], &scene, cfg.player_only);
			if (!show()) break;
		}
		xsdk_thread_sleep(600);
	}
	if (!audio_open_ok) { result = "Falha no audio"; goto close_file; }
	{ // espera o resto da musica anterior sair da fila e zera o relogio
		static unsigned total;
		XsdkAudioStats st;
		total = audio_base + audio_queued;
		for (int w = 0; w < 100; w++) { xsdk_audio_stats(&st); if (st.played >= total) break; xsdk_thread_sleep(5); }
		audio_base = total;
		silent_base = st.silent;
		audio_queued = 0;
	}
	pthread_attr_t attr; // o decodificador OGG usa bastante pilha
	pthread_attr_init(&attr);
	pthread_attr_setstacksize(&attr, 512 * 1024);
	if (pthread_create(&thread, &attr, feed, 0)) { result = "Falha na thread"; goto close_audio; }
	pthread_t input_thread;
	tap_head = tap_tail = 0;
	tap_stop = 0;
	const int input_ok = !pthread_create(&input_thread, 0, read_taps, 0);
	int frames = 0;
	int choice = 0, stalled = 0;
	unsigned old = pad();
	XsdkAudioStats stats;
	const char *rating = "";
	int rating_until = 0, last = 0;
	wall_ms = -1;
	const uint64_t began = clock_ms();
	uint64_t tick = began;
	for (;;) {
		song_stats(&stats);
		const uint64_t t = clock_ms();
		if (wall_ms < 0 && !paused && !stats.played && t - began > 1500) {
			wall_ms = 0;
			xsdk_log_write("audio parado: notas seguindo o relogio");
		} else if (wall_ms >= 0 && !paused) wall_ms += (int)(t - tick);
		tick = t;
		// quadros tocados de 256 amostras a 48 kHz = 16/3 ms cada
		const int now = audio_ms() - cfg.offset;
		INPUT_STATE camera_input = { 0 };
		XamInputGetState(0, 0, &camera_input);
		const unsigned b = buttons_of(&camera_input.gamepad, old), hit = b & ~old;
		old = b;
		if (hit & INPUT_GAMEPAD_BACK) break;
		if (hit & INPUT_GAMEPAD_START) { paused = !paused; choice = 0; }
		// No original, Space inicia a esquiva somente em Termination; aqui R3 ou L3 (LB/RB sao notas).
		if (!paused && p.termination && (hit & (INPUT_GAMEPAD_LEFT_THUMB | INPUT_GAMEPAD_RIGHT_THUMB)) && dodge_start(&p, now)) {
			++dodge_sounds;
			rating = "ESQUIVA";
			rating_until = now + 400;
		}
		else if (paused) {
			if (hit & INPUT_GAMEPAD_DPAD_UP) { choice = (choice + 2) % 3; ui_move_sound(); }
			if (hit & INPUT_GAMEPAD_DPAD_DOWN) { choice = (choice + 1) % 3; ui_move_sound(); }
			if (hit & INPUT_GAMEPAD_A) {
				if (choice == 1) { result = RESTART; break; }
				if (choice == 2) break;
				paused = 0;
				continue; // o A desta escolha nao vale como nota
			}
		}
		unsigned held = 0;
		for (int l = 0; l < 4; l++)
			if (b & lane_mask[l]) held |= 1u << l;
		++frames;
		// toques guardados pela linha do controle (sem ela, usa a leitura do quadro)
		for (int l = 0; !input_ok && !paused && l < 4; l++)
			if ((hit & lane_mask[l]) && tap_head - tap_tail < 64) { taps[tap_head % 64].lane = l; taps[tap_head++ % 64].time = now; }
		while (tap_tail != tap_head) {
			__sync_synchronize();
			const int l = taps[tap_tail % 64].lane, when = taps[tap_tail % 64].time;
			tap_tail++;
			if (paused) continue;
			const char *r = press(&p, n, count, l, when);
			if (r) { rating = r; rating_until = now + 400; if (*r != 'E' || r[1] != 'V') fx_hit(l, now, *r == 'P'); if (p.last_note_kind != NOTE_NO_ANIM) sing(&scene, 2, l, now, 0); }
		}
		if (!paused) {
			hold(&p, n, count, held, now, now - last);
			last = now;
			expire(&p, n, count, now);
			while (p.opponent_cursor < count && (int)n[p.opponent_cursor].t <= now) {
				Note *note = &n[p.opponent_cursor++];
				if (note->kind == NOTE_GF_SING)
					sing(&scene, 0, note->lane, now, note->len);
				if (!note->player && !note->done) {
					note->done = 1;
					sing(&scene, 1, note->lane, now, note->len);
				}
			}
			} else {
			last = now; /* nao acumula hold enquanto o audio esta pausado */
		}
		if (!paused) {
			// cursor do oponente conta as notas passadas dos dois lados: separa as dele
			static int seen, opp;
			if (frames == 1) seen = opp = 0;
			while (seen < p.opponent_cursor) opp += !n[seen++].player;
			modfx_update(now, opp, &p.health);
		}
		if (world_loaded && !paused) {
			/* Analógicos controlam a câmera; botões e gatilhos são das notas. */
			camera_input.gamepad.buttons = 0;
			camera_input.gamepad.left_trigger = camera_input.gamepad.right_trigger = 0;
			world_runtime_update(&world, &camera_input);
		}
		if (world_loaded)
			draw_play_overlay(canvas, &assets, n, count, &p, now, held, !paused && now < rating_until ? rating : "", &scene, cfg.player_only);
		else
			draw_play(canvas, &assets, n, count, &p, now, held, !paused && now < rating_until ? rating : "", &scene, cfg.player_only);
		if (!paused && !world_loaded) modfx_shake(canvas, now);
		if (qt_on) {
			if (!paused) qt_update(&qt, &p, now);
			qt_draw(canvas, &assets, &qt, &qt_art, now);
		}
		if (paused) {
			static const char *const options[3] = { "CONTINUAR", "REINICIAR", "SAIR DA MUSICA" };
			draw_box(canvas, &assets, "PAUSA", options, 3, choice, 220);
		}
		if (world_loaded) {
			uint32_t address;
			if (!NT_SUCCESS(xsdk_present_begin(&address, 5000))) break;
			const int presented = world_composite_present(&world, canvas, address);
			xsdk_present_end();
			if (!presented) break;
		} else if (!show()) break;
		if (training && p.health < 0.05f) p.health = 0.05f;
		if (!paused && stats.played == 0 && ++stalled > 240) rating = "AUDIO PARADO", rating_until = now + 400;
		const int won = audio_queue_drained(ended, (unsigned)stats.played, audio_queued) || now > (int)n[count - 1].t + n[count - 1].len + 3000;
		if (p.health <= 0 || won) { finished = won && p.health > 0 ? 2 : 1; break; }
	}
	stop = 1;
	pthread_join(thread, 0);
	tap_stop = 1;
	if (input_ok) pthread_join(input_thread, 0);
	xsdk_log_write("desempenho %s: %d quadros em %d ms", s->name, frames, audio_ms());
	/* diagnostico em gabs.log para "notas nao aparecem": relogio de audio x chart */
	song_stats(&stats);
	xsdk_log_write("musica %s: %d notas, primeira em %u ms, %u quadros tocados, %u na fila, %u silenciosos",
		s->name, count, (unsigned)n[0].t, (unsigned)stats.played, audio_queued, (unsigned)stats.silent);
close_audio:
close_file:
	qt_on = 0;
	qt_free(&qt);
	qt_art_free(&qt_art);
	if (world_loaded) world_free(&world);
	if (song.f) fclose(song.f);
	song.f = 0;
	psych_audio_close();
	stagefx_free();
	modfx_free();
	free(n);
	if (finished) {
		if (finished == 2) song_won = 1;
		const int i = library_original_index(s), record = !training && finished == 2 && p.score > records[i];
		if (record) { records[i] = p.score; save_records(); }
		draw_results(canvas, &assets, s->name, &p, finished == 2, record, training);
		unsigned old_b = pad();
		while (show()) {
			const unsigned b = pad(), hit = b & ~old_b;
			old_b = b;
			// show() inverte os bytes do canvas: redesenha a cada quadro
			if (hit & INPUT_GAMEPAD_Y) return RESTART;
			if (hit & (INPUT_GAMEPAD_A | INPUT_GAMEPAD_BACK)) break;
			draw_results(canvas, &assets, s->name, &p, finished == 2, record, training);
		}
		return 0;
	}
	return result;
}

// Erro de inicializacao na tela e no log, em vez de voltar calado ao painel.
static int fail(const char *what, uint32_t status)
{
	static uint16_t title[32], text[128], ok_text[] = { 'O', 'K', 0 };
	char line[128];
	xsdk_log_write("FAIL: %s 0x%08X", what, (unsigned)status);
	snprintf(line, sizeof line, "%s (0x%08X)", what, (unsigned)status);
	for (int i = 0; line[i]; i++) text[i] = (unsigned char)line[i];
	for (int i = 0; "Friday Corigames Caos"[i]; i++) title[i] = "Friday Corigames Caos"[i];
	const uint16_t *const buttons[] = { ok_text };
	uint32_t pressed;
	static XAM_OVERLAPPED box;
	xsdk_xam_prepare(&box);
	uint32_t user = 0;
	char tag[XSDK_XAM_GAMERTAG_BYTES];
	if (xsdk_xam_signed_in_user(&user, tag) != ERROR_SUCCESS) user = 0;
	const uint32_t r = xsdk_xam_returned(&box, xsdk_xam_message_box(user, title, text, buttons, 1, &pressed, &box));
	if (r == ERROR_IO_PENDING)
		while (xsdk_xam_wait(&box, 100, 0) == ERROR_IO_INCOMPLETE) {}
	return 1;
}

// Video de abertura, antes do menu. A, B ou START pulam. Sem os arquivos, vai direto ao menu.
static void intro_rows(int y0, int y1, void *arg)
{
	const uint8_t *rgb = arg;
	for (int y = y0; y < y1; y++) {
		uint32_t *out = canvas + y * W;
		const uint8_t *in = rgb + (size_t)(y / 2) * INTRO_W * 3;
		for (int x = 0; x < INTRO_W; x++, in += 3, out += 2)
			out[0] = out[1] = 0xFF000000u | in[0] << 16 | in[1] << 8 | in[2];
	}
}
// name sem extensao: <dir><name>.mjv + <dir><name>.wav
static void play_video(const char *dir, const char *name)
{
	char file[224];

	static Intro video;
	snprintf(file, sizeof file, "%s%s.mjv", dir, name);
	if (!intro_open(&video, file)) return; // sem video: segue direto
	snprintf(file, sizeof file, "%s%s.wav", dir, name);
	pthread_t thread;
	int sound = 0;
	{ // o video pode vir depois de uma musica: esvazia a fila antiga e zera o relogio
		const unsigned total = audio_base + audio_queued;
		XsdkAudioStats st = { 0 };
		for (int w = 0; audio_open_ok && w < 100; w++) { xsdk_audio_stats(&st); if (st.played >= total) break; xsdk_thread_sleep(5); }
		audio_base = total;
		silent_base = st.silent;
		audio_queued = 0;
	}
	qt_on = 0;
	stop = paused = ended = 0;
	song_psych = 0;
	if (audio_open_ok && adpcm_open(&song, file)) {
		pthread_attr_t attr; // mesma pilha usada nas musicas
		pthread_attr_init(&attr);
		pthread_attr_setstacksize(&attr, 512 * 1024);
		sound = !pthread_create(&thread, &attr, feed, 0);
		if (!sound) fclose(song.f);
	}
	wall_ms = sound ? -1 : 0;
	unsigned old = pad();
	const uint64_t began = clock_ms();
	uint64_t tick = began;
	for (;;) {
		const unsigned b = pad(), hit = b & ~old;
		old = b;
		if (hit & (INPUT_GAMEPAD_A | INPUT_GAMEPAD_B | INPUT_GAMEPAD_START)) break;
		XsdkAudioStats st;
		song_stats(&st);
		const uint64_t t = clock_ms();
		if (wall_ms < 0 && !st.played && t - began > 1500) wall_ms = 0; // audio parado: segue o relogio
		else if (wall_ms >= 0) wall_ms += (int)(t - tick);
		tick = t;
		const int target = (int)((int64_t)audio_ms() * video.fps / 1000);
		// o audio pode acabar antes do ultimo quadro, ou parar no meio: nunca ficar preso na tela
		if (target >= video.count || video.next >= video.count ||
			t - began > (uint64_t)video.count * 1000 / video.fps + 1000) break;
		if (target < video.next) { xsdk_thread_sleep(3); continue; }
		uint8_t *rgb = intro_frame(&video, target);
		if (!rgb) break;
		par_rows(intro_rows, rgb);
		stbi_image_free(rgb);
		if (!show()) break;
	}
	if (sound) {
		stop = 1;
		pthread_join(thread, 0);
		fclose(song.f);
		song.f = 0;
	}
	wall_ms = -1;
	fclose(video.f);
}

int main(void)
{
	xsdk_log_write("inicio");
	if (!load_assets(&assets, DATA_DIR)) {
		static char why[96];
		snprintf(why, sizeof why, "Arquivo faltando ou cortado: data\\%s", load_missing);
		return fail(why, 0);
	}
	load_folder_mods();
	psych_scan("game:\\mods", assets.songs, &assets.count, MAX_SONGS); // mods soltos (Psych Engine)
	xsdk_log_write("recursos ok: %d musicas (incluindo mods), %d cenas 3D", assets.count, assets.nworlds);
	uint32_t width = 0, height = 0;
	NTSTATUS status = xsdk_gpu_open();
	if (!NT_SUCCESS(status)) return fail("Falha ao abrir a GPU", status);
	xsdk_log_write("gpu ok");
	status = xsdk_present_open(XSDK_DISPLAY_720P, 2, 1, &width, &height) /* ate 60 fps */;
	if (!NT_SUCCESS(status)) return fail("Falha ao abrir o video", status);
	xsdk_log_write("video %ux%u", (unsigned)width, (unsigned)height);
	if (width != W || height != H) return fail("Resolucao de video inesperada", width << 16 | height);
	status = xsdk_texture_init(&frame, XSDK_FORMAT_A8R8G8B8, W, H, 1, true);
	if (!NT_SUCCESS(status)) return fail("Falha na textura da tela", status);
	// audio aberto uma vez e nunca fechado enquanto o jogo roda
	audio_open_ok = NT_SUCCESS(xsdk_audio_open(XSDK_AUDIO_FRAMES_AHEAD_MAX));
	xsdk_log_write("audio %s", audio_open_ok ? "ok" : "FALHOU");
	world_ready = world_init();
	if (!world_ready) xsdk_log_write("FAIL: shaders 3D; modo 3D desativado para evitar acesso a shaders invalidos");
	int sel[2] = { 0 }, mode = 0;
	uint64_t next_repeat = 0;
	const uint64_t boot = clock_ms(); // animacoes dos menus em tempo real, a 30 ou 60 fps
	par_start();
	int title_sel = 0, title_page = 0, library_page = 0;
	load_config();
	load_records();
	library_init();
	play_video(DATA_DIR, "intro");
	unsigned old = pad(); // o botao que pulou o video nao confirma nada no menu
	const char *message = 0;
title_menu:
	// Menu principal animado; selecao e confirmacao no controle Xbox.
	for (;;) {
		const unsigned b = pad(), hit = b & ~old;
		old = b;
		if (title_page) {
			/* B/START/BACK voltam; na tela de opcoes os controles alteram a configuracao */
			if (hit & (INPUT_GAMEPAD_B | INPUT_GAMEPAD_START | INPUT_GAMEPAD_BACK)) title_page = 0;
			else if (title_page == 1) {
				const Config before = cfg;
				if (hit & INPUT_GAMEPAD_X) cfg.gfx = (cfg.gfx + 1) % 3;
				if (hit & INPUT_GAMEPAD_DPAD_LEFT) cfg.opt = (cfg.opt + 3) % 4;
				if (hit & INPUT_GAMEPAD_DPAD_RIGHT) cfg.opt = (cfg.opt + 1) % 4;
				if (hit & INPUT_GAMEPAD_Y) { cfg.player_only ^= 1; ui_confirm_sound(); }
				if (hit & INPUT_GAMEPAD_A) { down_scroll ^= 1; save_config(); }
				if (memcmp(&before, &cfg, sizeof cfg)) save_config();
			}
		} else {
			if (hit & (INPUT_GAMEPAD_DPAD_UP | INPUT_GAMEPAD_DPAD_LEFT)) { title_sel = (title_sel + 3) % 4; ui_move_sound(); }
			if (hit & (INPUT_GAMEPAD_DPAD_DOWN | INPUT_GAMEPAD_DPAD_RIGHT)) { title_sel = (title_sel + 1) % 4; ui_move_sound(); }
			if (hit & (INPUT_GAMEPAD_BACK | INPUT_GAMEPAD_B)) goto shutdown;
			if (hit & INPUT_GAMEPAD_A) {
				ui_confirm_sound();
				if (title_sel == 0) break;
				if (title_sel == 1) title_page = 1;
				if (title_sel == 2) title_page = 2;
				if (title_sel == 3) goto shutdown;
			}
		}
		draw_title_menu(canvas, &assets, (int)(clock_ms() - boot), title_sel, title_page, &cfg);
		if (!show()) goto shutdown;
	}
	for (;;) {
		const unsigned b = pad();
		unsigned hit = b & ~old;
		old = b;
        if (library_page) {
            if (hit & INPUT_GAMEPAD_B) { library_page = 0; if (sel[0] >= assets.count) sel[0] = assets.count > 0 ? assets.count - 1 : 0; }
            if (all_song_count > 0 && (hit & INPUT_GAMEPAD_DPAD_UP)) library_selected = (library_selected + all_song_count - 1) % all_song_count;
            if (all_song_count > 0 && (hit & INPUT_GAMEPAD_DPAD_DOWN)) library_selected = (library_selected + 1) % all_song_count;
            if (hit & INPUT_GAMEPAD_X) { library_toggle_selected(); ui_confirm_sound(); }
            if (hit & INPUT_GAMEPAD_Y) { library_restore_all(); ui_confirm_sound(); }
            draw_library_menu(canvas, &assets, library_entries, all_song_count, library_selected, (int)(clock_ms() - boot));
            if (!show()) break;
            continue;
        }
        if (hit & INPUT_GAMEPAD_B) { library_page = 1; library_selected = 0; message = 0; continue; }
		// direcional segurado continua andando
		const unsigned nav_mask = INPUT_GAMEPAD_DPAD_UP | INPUT_GAMEPAD_DPAD_DOWN |
			INPUT_GAMEPAD_DPAD_LEFT | INPUT_GAMEPAD_DPAD_RIGHT;
		if (!(b & nav_mask) || (hit & nav_mask)) next_repeat = clock_ms() + 400;
		else if (clock_ms() >= next_repeat) { hit |= b & nav_mask; next_repeat = clock_ms() + 100; }
		const int count = mode ? assets.nworlds : assets.count;
		if (hit & INPUT_GAMEPAD_BACK) { title_page = 0; goto title_menu; }
		const Config before = cfg;
		if (hit & INPUT_GAMEPAD_X) cfg.gfx = (cfg.gfx + 1) % 3;
		if (count > 0 && (hit & INPUT_GAMEPAD_DPAD_LEFT)) sel[mode] = (sel[mode] + count - 1) % count;
		if (count > 0 && (hit & INPUT_GAMEPAD_DPAD_RIGHT)) sel[mode] = (sel[mode] + 1) % count;
		if (hit & INPUT_GAMEPAD_RIGHT_THUMB) cfg.offset = cfg.offset >= 100 ? -100 : cfg.offset + 10;
		if (memcmp(&before, &cfg, sizeof cfg)) save_config();
		if (hit & INPUT_GAMEPAD_START) training ^= 1;
		if (count > 0 && (hit & INPUT_GAMEPAD_LEFT_SHOULDER)) sel[mode] = sel[mode] >= 12 ? sel[mode] - 12 : 0;
		if (count > 0 && (hit & INPUT_GAMEPAD_RIGHT_SHOULDER)) sel[mode] = sel[mode] + 12 < count ? sel[mode] + 12 : count - 1;
		if (count > 0 && (hit & INPUT_GAMEPAD_DPAD_UP)) sel[mode] = (sel[mode] + count - 1) % count;
		if (count > 0 && (hit & INPUT_GAMEPAD_DPAD_DOWN)) sel[mode] = (sel[mode] + 1) % count;
		if (count > 0 && (hit & INPUT_GAMEPAD_A)) {
			if (mode) {
				draw_loading(canvas, &assets, assets.worlds[sel[mode]].name);
				show();
				message = explore(DATA_DIR, assets.worlds[sel[mode]].file, cfg.gfx, cfg.opt);
			} else {
                const Song *chosen = &assets.songs[sel[mode]];
                const int completed = completed_base_phases();
                if (is_itishe_mod(chosen) && !progress_itishe_unlocked(completed)) {
                    snprintf(unlock_message, sizeof unlock_message,
                             "BLOQUEADO: %d/10 fases concluidas", completed);
                    message = unlock_message;
                } else {
                    { // cutscene da musica, se houver data\\cut-<audio>.mjv (nao repete no REINICIAR)
                        char cut[64];
                        snprintf(cut, sizeof cut, "cut-%s", chosen->audio);
                        play_video(DATA_DIR, cut);
                    }
                    song_won = 0;
                    do message = play(chosen); while (message == RESTART);
                    if (song_won) { // final da musica: data\\cut-<audio>-fim.mjv
                        char cut[64];
                        snprintf(cut, sizeof cut, "cut-%s-fim", chosen->audio);
                        play_video(DATA_DIR, cut);
                    }
                }
			}
			old = pad();
		}
		refresh_menu_preview(mode, sel[mode]);
		char info[40] = "LB/RB: pagina";
		if (!mode) {
            int ri = assets.count > 0 ? library_original_index(&assets.songs[sel[0]]) : 0;
            if (assets.count > 0 && is_itishe_mod(&assets.songs[sel[0]]) &&
                !progress_itishe_unlocked(completed_base_phases()))
                snprintf(info, sizeof info, "BLOQUEADO: %d/10", completed_base_phases());
            else
                snprintf(info, sizeof info, "RECORDE:%d %s", records[ri], training ? "[TREINO]" : "START:treino");
        }
		draw_selection_menu(canvas, &assets, mode, sel[mode], &cfg, (int)(clock_ms() - boot), info, message ? message
			: mode ? "A:abrir Y:musicas BACK:menu" : "A:jogar Y:3D B:gerenciar BACK:menu", &menu_preview_scene);
		if (!show()) break;
	}
shutdown:
	par_stop();
	free_scene(&menu_preview_scene);
	xsdk_present_close();
	if (world_ready) world_shutdown();
	xsdk_gpu_close();
	return 0;
}
