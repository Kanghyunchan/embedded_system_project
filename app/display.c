/*
 * display.c - 게임 상태를 화면으로                          담당: C
 *
 * LCD 1줄: "1T YOU 1:AI 0"  (이닝, T=초(YOU 타격) / B=말(AI 타격), 점수)
 * LCD 2줄: "2B HIT  -0.03s"  (결과 + 타이밍 오차, 음수 = 빨리 침. AI 타석이면 AI의 오차)
 */
#include <stdio.h>
#include <time.h>
#include "display.h"
#include "hw.h"

static void line1(const struct game *g, char *buf, size_t n)
{
	snprintf(buf, n, "%d%c YOU %d:AI %d", g->inning, g->half ? 'B' : 'T',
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
	hw_lcd("BASEBALL vs AI", "B1 EASY  B2 HARD");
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

	/* 효과음: 액티브 부저는 음 높이가 없어서 길이·리듬으로 구분한다 (bb_buzzer.c 패턴 표) */
	switch (r) {
	case R_HOMER:
		hw_buzzer_play(BB_BUZ_HOMER);
		break;
	case R_SINGLE:
	case R_DOUBLE:
	case R_TRIPLE:
		hw_buzzer_play(BB_BUZ_HIT);
		break;
	case R_OUT_FLY:
	case R_OUT_GROUND:
		hw_buzzer_play(BB_BUZ_OUT);
		break;
	default:	/* 헛스윙·루킹·이른 스윙·파울 */
		hw_buzzer_play(BB_BUZ_STRIKE);
		break;
	}
}

void show_game_over(const struct game *g)
{
	char l2[LCD_COLS + 1];

	if (g->score[0] == g->score[1])
		snprintf(l2, sizeof(l2), "DRAW %d:%d", g->score[0], g->score[1]);
	else
		snprintf(l2, sizeof(l2), "%s %d:%d",
			 g->score[0] > g->score[1] ? "YOU WIN!" : "AI WINS",
			 g->score[0], g->score[1]);
	hw_lcd("GAME OVER", l2);
	hw_buzzer_play(BB_BUZ_CHANGE);

	/* LED 8개 전부 3번 깜빡임 (0.3초 켜고 0.3초 끄기) */
	for (int i = 0; i < 3; i++) {
		struct timespec ts = { 0, 300 * 1000 * 1000 };

		hw_led(0xFF);
		nanosleep(&ts, NULL);
		hw_led(0);
		nanosleep(&ts, NULL);
	}
}
