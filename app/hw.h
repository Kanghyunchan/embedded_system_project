/*
 * hw.h - 장치 파일 래퍼. ioctl·read·write는 여기서만 부른다.    담당: C
 */
#ifndef HW_H
#define HW_H

#include <stdint.h>
#include "bb_ioctl.h"

int hw_open_all(void);		/* 실패하면 어느 장치인지 출력하고 -1 */
void hw_close_all(void);

int hw_button_read(void);	/* 블로킹, BB_BTN_FAST / BB_BTN_CURVE, 에러 -1 */
void hw_button_flush(void);

void hw_buzzer_play(int pattern);	/* BB_BUZ_* */
uint64_t hw_buzzer_t0(void);		/* 마지막 투구 신호 시각(ns) */

void hw_encoder_flush(void);
/* 1 = 스윙 받음, 0 = 타임아웃, -1 = 에러 */
int hw_encoder_wait(int timeout_ms, struct enc_swing *out);

void hw_led(uint8_t mask);
void hw_lcd(const char *line1, const char *line2);	/* NULL이면 그 줄 유지 */

#endif /* HW_H */
