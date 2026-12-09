/* SPDX-License-Identifier: GPL-2.0 */
/*
 * bb_pins.h - 핀 배치 (BCM 번호, 라즈베리파이 4B)
 *
 * 최신 배선도 기준. 핀을 바꿀 때는 이 파일, README 핀표,
 * docs/pinmap.md를 같이 고친다.
 */
#ifndef BB_PINS_H
#define BB_PINS_H

/* bb_button: 외부 풀업(3V3-10kΩ), 누르면 LOW */
#define PIN_BTN_FAST	19	/* 직구 */
#define PIN_BTN_CURVE	26	/* 변화구 */

/* bb_buzzer: 액티브 부저, HIGH = 울림 */
#define PIN_BUZZER	12

/* bb_encoder: 모듈 풀업, + → 3V3, SW 비움 */
#define PIN_ENC_CLK	4	/* A, 7번 핀 (통합 보드에서 GPIO20 접촉 불량으로 이동) */
#define PIN_ENC_DT	13	/* B, 33번 핀 (GPIO21에서 이동) */

/* bb_led: 74HC595 1개, VCC·MR → 3V3, GND·OE → GND */
#define PIN_595_DS	17	/* 14번 핀 */
#define PIN_595_SHCP	5	/* 11번 핀 */
#define PIN_595_STCP	6	/* 12번 핀 */

/* bb_lcd: LCD1602 4비트 모드, VDD 5V, RW → GND, D0~D3 비움 */
#define PIN_LCD_RS	27
#define PIN_LCD_E	22
#define PIN_LCD_D4	25
#define PIN_LCD_D5	24
#define PIN_LCD_D6	23
#define PIN_LCD_D7	18

#endif /* BB_PINS_H */
