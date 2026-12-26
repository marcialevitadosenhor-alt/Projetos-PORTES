#include <assert.h>
#include <stdio.h>
#include "qt.h"

int main(int argc, char **argv)
{
	static QtEvent ev[] = { { 1000, QT_ALERT, 1 }, { 1300, QT_PREPARE, 1 }, { 1600, QT_FIRE, 1 } };
	Qt q = { .ev = ev, .count = 3 };
	Play p;
	play_init_song(&p, 1);
	assert(qt_update(&q, &p, 1689) == 0 && p.health > 0); /* impacto so em 1690 */
	assert(qt_update(&q, &p, 1700) == 1 && p.health == 0.0f);
	q.impact = q.prepare = 0;
	play_init_song(&p, 1);
	assert(dodge_start(&p, 1600));
	assert(qt_update(&q, &p, 1800) == 0 && p.health > 0);
	q.impact = q.prepare = 0;
	play_init_song(&p, 1);
	assert(dodge_start(&p, 1400)); /* cedo demais: a janela acaba antes do impacto */
	assert(qt_update(&q, &p, 1800) == 1);
	assert(qt_visible(&q, QT_ALERT, 999, 380, 6, 0) == -1);
	assert(qt_visible(&q, QT_ALERT, 1100, 380, 6, 0) == 2);
	static int16_t tone[] = { 16384, -16384, 16384, -16384 };
	Qt m = { .ev = ev, .count = 3, .sound = { [0] = { tone, 2 } }, .dodge_pos = UINT32_MAX };
	float l[4] = { 0 }, r[4] = { 0 };
	qt_mix(&m, 1000 * 48 - 2, 0, l, r, 4);
	assert(l[0] == 0 && l[2] == 0.5f && r[3] == -0.5f);
	for (int i = 1; i < argc; i++) { /* arquivos gerados pelo conversor */
		Qt real = { 0 };
		assert(qt_load_events(&real, argv[i]));
		play_init_song(&p, 1);
		int fires = 0;
		for (int k = 0; k < real.count; k++) {
			if (real.ev[k].type != QT_FIRE) continue;
			fires++;
			p.health = 1.0f;
			assert(qt_update(&real, &p, (int)real.ev[k].t) == 0);
			/* reage no disparo ou assim que a recarga acaba: precisa ser antes do impacto */
			const int due = (int)real.ev[k].t + QT_IMPACT_MS;
			const int press_at = (int)real.ev[k].t > p.dodge_cooldown_until ? (int)real.ev[k].t : p.dodge_cooldown_until;
			assert(press_at <= due && dodge_start(&p, press_at));
			qt_update(&real, &p, due);
			assert(p.health > 0);
		}
		printf("%s: %d ataques, todos esquivaveis\n", argv[i], fires);
		free(real.ev);
	}
	puts("qt: OK");
	return 0;
}
