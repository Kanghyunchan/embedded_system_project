/*
 * display.c - 게임 상태를 화면으로                          담당: C
 *
 * LCD 1줄: "1T A 1 : H 0"   (이닝, T=초 / B=말, 점수)
 * LCD 2줄: "2B HIT  -0.03s" (결과 + 타이밍 오차, 음수 = 빨리 침)
 */
#include <stdio.h>
#include "display.h"
#include "hw.h"

static void line1(const struct game *g, char *buf, size_t n)
{
	snprintf(buf, n, "%d%c A %d : H %d", g->inning, g->half ? 'B' : 'T',
		 g->score[0], g->score[1]);
}

static unsigned char led_mask(const struct game *g)
{
	unsigned char m = 0;

	if (g->strikes >= 1) m |= BB_LED_S1;
	if (g->strikes >= 2) m |= BB_LED_S2;
	if (g->outs >= 1)    m |= BB_LED_O1;
	if (g->outs >= 2)    m |= BB_LED_O2;
	if (g->bases & 1)    m |= BB_LED_B1;
	if (g->bases & 2)    m |= BB_LED_B2;
	if (g->bases & 4)    m |= BB_LED_B3;
	return m;
}

void show_idle(void)
{
	hw_led(0);
	hw_lcd("BASEBALL GAME", "PRESS TO START");
}

void show_state(const struct game *g, const char *l2)
{
	char l1[LCD_COLS + 1];

	line1(g, l1, sizeof(l1));
	hw_led(led_mask(g));
	hw_lcd(l1, l2);
}

void show_result(const struct game *g, enum result r, long err_ms, enum pitch p)
{
	char l1[LCD_COLS + 1], l2[LCD_COLS + 8];
	unsigned char m = led_mask(g);

	line1(g, l1, sizeof(l1));
	if (r == R_EARLY)
		snprintf(l2, sizeof(l2), "EARLY SWING");
	else if (r == R_LOOKING)
		snprintf(l2, sizeof(l2), "LOOKING STRIKE");
	else
		snprintf(l2, sizeof(l2), "%-8s%+.2fs", result_text(r), err_ms / 1000.0);

	if (p == PITCH_CURVE)
		m |= BB_LED_CURVE;	/* 결과가 나온 뒤에만 구종 공개 */
	hw_led(m);
	hw_lcd(l1, l2);

	/* TODO(C): 결과에 맞는 효과음 hw_buzzer_play(BB_BUZ_*)
	 *  스트라이크류·파울 → BB_BUZ_STRIKE, 아웃 → BB_BUZ_OUT,
	 *  안타~3루타 → BB_BUZ_HIT, 홈런 → BB_BUZ_HOMER */
}

void show_game_over(const struct game *g)
{
	char l2[LCD_COLS + 1];

	if (g->score[0] == g->score[1])
		snprintf(l2, sizeof(l2), "DRAW %d:%d", g->score[0], g->score[1]);
	else
		snprintf(l2, sizeof(l2), "%s WIN %d:%d",
			 g->score[0] > g->score[1] ? "AWAY" : "HOME",
			 g->score[0], g->score[1]);
	hw_lcd("GAME OVER", l2);
	hw_buzzer_play(BB_BUZ_CHANGE);
	/* TODO(C): LED 3번 깜빡임 */
}
