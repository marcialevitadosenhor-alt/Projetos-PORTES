// Regras das notas. cc -Wall -Wextra -Werror src/rules_test.c -o /tmp/rules && /tmp/rules
#include <assert.h>
#include <stdio.h>
#include "rhythm.h"
#include "world_name.h"
static int near(float a, float b) { return a - b < 0.0001f && b - a < 0.0001f; }
static Play tap(int kind, int termination, float loss, float gain)
{
	Note n = { .t = 1000, .kind = kind, .player = 1 };
	Play p;
	play_init(&p);
	p.termination = termination;
	play_set_multipliers(&p, loss, gain);
	assert(press(&p, &n, 1, 0, 1000));
	return p;
}
int main(void)
{
	assert(safe_world_filename("w0.scn"));
	assert(safe_world_filename("12345678901.scn"));
	assert(!safe_world_filename("../w0.scn"));
	assert(!safe_world_filename("w0/../x.scn"));
	assert(!safe_world_filename("abcdefghijkl.scn"));
	assert(!safe_world_filename("w0"));
	assert(!safe_world_filename(".scn"));
	const struct { int kind, termination; float damage; } trap[] = {
		{ NOTE_HURT, 0, 0.15f }, { NOTE_HURT, 1, 0.024f }, { NOTE_SUICIDE, 0, 0.0275f }, { NOTE_MUDDLE, 0, 0.035f } };
	for (int i = 0; i < 4; i++) {
		Play p = tap(trap[i].kind, trap[i].termination, 1.0f, 1.0f);
		assert(near(p.health, 0.5f - trap[i].damage) && p.misses == 1 && !p.hits && !p.combo);
		Note n = { .t = 1000, .kind = trap[i].kind, .player = 1 };
		play_init(&p);
		expire(&p, &n, 1, 2000);
		assert(near(p.health, 0.5f) && !p.misses);
	}
	Play p = tap(NOTE_HURT, 0, 2.0f, 1.0f);
	assert(near(p.health, 0.2f));
	p = tap(NOTE_NORMAL, 0, 1.0f, 2.0f);
	assert(p.hits == 1 && p.score == 350 && near(p.health, 0.54f));
	// O catalogo pode prefixar o titulo do mod; Termination deve continuar reconhecida.
	assert(play_name_contains("Fanon Chara - Termination", "termination"));
	assert(play_name_contains("TERMINATION", "Termination"));
	assert(!play_name_contains("Fanon Chara - Termination Remix", "terminationx"));
	// Inicializacao real da musica deve aplicar os multiplicadores do evento normal.
	play_init_song(&p, 1);
	assert(p.termination && near(p.loss_multiplier, 1.288f) && near(p.gain_multiplier, 1.051f));
	play_init_song(&p, 0);
	assert(!p.termination && near(p.loss_multiplier, 1.0f) && near(p.gain_multiplier, 1.0f));
	// Valores registrados no evento normal de Termination em code12.js.
	p = tap(NOTE_HURT, 0, 1.288f, 1.051f);
	assert(near(p.health, 0.3068f));
	// A recuperacao por acerto tambem usa o multiplicador original de Termination.
	p = tap(NOTE_NORMAL, 0, 1.288f, 1.051f);
	assert(near(p.health, 0.52102f));
	const int good[] = { NOTE_NORMAL, NOTE_MAJIN, NOTE_NO_ANIM };
	for (int i = 0; i < 3; i++) {
		p = tap(good[i], 0, 1.0f, 1.0f);
		assert(p.hits == 1 && p.score == 350 && near(p.health, 0.52f));
		if (good[i] == NOTE_NO_ANIM) assert(p.last_note_kind == NOTE_NO_ANIM);
	}
	// Busca binaria deve limitar a janela de julgamento sem perder notas proximas.
	Note sorted[] = {
		{ .t = 100, .lane = 0, .player = 1 }, { .t = 900, .lane = 1, .player = 1 },
		{ .t = 1000, .lane = 2, .player = 1 }, { .t = 1200, .lane = 3, .player = 1 }
	};
	assert(note_lower_bound(sorted, 4, 901) == 2);
	play_init(&p);
	assert(press(&p, sorted, 4, 2, 1000) != 0 && p.hits == 1);
	// Expiracao avanca um cursor e nunca aplica o mesmo miss duas vezes.
	Note misses[] = { { .t = 100, .player = 1 }, { .t = 200, .player = 1 }, { .t = 300, .player = 1 } };
	play_init(&p);
	expire(&p, misses, 3, 1000);
	assert(p.expire_cursor == 3 && p.misses == 3);
	expire(&p, misses, 3, 2000);
	assert(p.expire_cursor == 3 && p.misses == 3);
	// Esquiva protege o dano de um miss cujo instante de impacto cai na janela QT.
	Note dodge_miss = { .t = 1100, .player = 1 };
	play_init(&p);
	assert(dodge_start(&p, 1000));
	expire(&p, &dodge_miss, 1, 1300);
	assert(p.misses == 1 && near(p.health, 0.5f));
	// Fora da janela, o mesmo miss aplica dano normalmente.
	dodge_miss = (Note){ .t = 999, .player = 1 };
	play_init(&p);
	assert(dodge_start(&p, 1000));
	expire(&p, &dodge_miss, 1, 1300);
	assert(p.misses == 1 && near(p.health, 0.46f));
	// A esquiva neutraliza o dano de uma armadilha pressionada dentro da janela.
	Note dodge_trap = { .t = 1100, .kind = NOTE_HURT, .player = 1 };
	play_init(&p);
	assert(dodge_start(&p, 1000));
	assert(press(&p, &dodge_trap, 1, 0, 1100) != 0);
	assert(p.misses == 1 && near(p.health, 0.5f));
	// A mesma armadilha fora da janela continua causando dano.
	dodge_trap = (Note){ .t = 999, .kind = NOTE_HURT, .player = 1 };
	play_init(&p);
	assert(dodge_start(&p, 1000));
	assert(press(&p, &dodge_trap, 1, 0, 999) != 0);
	assert(p.misses == 1 && near(p.health, 0.35f));
	// Holds so consultam a janela de duracao maxima e mantem ganho proporcional ao tempo.
	Note held_note = { .t = 100, .len = 400, .lane = 0, .player = 1, .done = 2 };
	play_init(&p);
	p.max_hold_ms = 400;
	hold(&p, &held_note, 1, 1u, 300, 100);
	assert(p.score == 25 && near(p.health, 0.505f));
	// Esquiva QT: janela de 222 ms, seguida por 102 ms de recarga.
	play_init(&p);
	assert(p.dodge_until == -1 && p.dodge_cooldown_until == 0);
	assert(!dodge_start(&p, -1));
	assert(dodge_start(&p, 1000));
	assert(p.dodge_until == 1222 && p.dodge_cooldown_until == 1324);
	assert(dodge_active(&p, 1000) && dodge_active(&p, 1221));
	assert(!dodge_active(&p, 1222));
	assert(dodge_covers_impact(&p, 1000) && dodge_covers_impact(&p, 1222));
	assert(!dodge_covers_impact(&p, 999) && !dodge_covers_impact(&p, 1223));
	assert(!dodge_start(&p, 1221) && !dodge_start(&p, 1222) && !dodge_start(&p, 1323));
	assert(dodge_start(&p, 1324));
	assert(p.dodge_until == 1546 && p.dodge_cooldown_until == 1648);
	/* EOF nao significa que o ultimo bloco ja saiu pelos alto-falantes. */
	assert(!audio_queue_drained(0, 100, 100));
	assert(!audio_queue_drained(1, 99, 100));
	assert(audio_queue_drained(1, 100, 100));
	assert(audio_queue_drained(1, 120, 100));
	puts("regras ok");
	return 0;
}
