/*
 * display.h - 게임 상태 → LED 비트마스크·LCD 문자열·효과음     담당: C
 */
#ifndef DISPLAY_H
#define DISPLAY_H

#include "game.h"

void show_idle(void);
void show_state(const struct game *g, const char *line2);	/* LED + LCD 1줄 */
void show_result(const struct game *g, enum result r, long err_ms, enum pitch p);
void show_game_over(const struct game *g);

#endif /* DISPLAY_H */
