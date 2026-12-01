/* SPDX-License-Identifier: GPL-2.0 */
/*
 * bb_ioctl.h - 커널 모듈과 응용 프로그램이 같이 쓰는 인터페이스
 *
 * 세 사람 사이의 계약이다. 바꿀 때는 PR에서 세 명 모두 확인한다.
 */
#ifndef BB_IOCTL_H
#define BB_IOCTL_H

#ifdef __KERNEL__
#include <linux/ioctl.h>
#include <linux/types.h>
#else
#include <sys/ioctl.h>
#include <linux/types.h>
#endif

#define BB_MAGIC 'B'

/* 장치 파일 경로 */
#define BB_DEV_BUTTON	"/dev/bb_button"
#define BB_DEV_BUZZER	"/dev/bb_buzzer"
#define BB_DEV_ENCODER	"/dev/bb_encoder"
#define BB_DEV_LED	"/dev/bb_led"
#define BB_DEV_LCD	"/dev/bb_lcd"

/* ---- bb_button: read() → 1바이트 (1=직구, 2=변화구), poll() 지원 ---- */
#define BB_BTN_FAST	1
#define BB_BTN_CURVE	2
#define BTN_FLUSH	_IO(BB_MAGIC, 0x01)	/* 쌓인 입력 버리기 */

/* ---- bb_buzzer: write() ← 패턴 번호 1바이트, 즉시 반환 ---- */
enum {
	BB_BUZ_PITCH,	/* 투구 신호, 켜지는 순간이 t0 */
	BB_BUZ_STRIKE,
	BB_BUZ_OUT,
	BB_BUZ_HIT,
	BB_BUZ_HOMER,
	BB_BUZ_CHANGE,
	BB_BUZ_NPAT
};
#define BUZ_GET_T0	_IOR(BB_MAGIC, 0x10, __u64)	/* 마지막 투구 신호 시각(ns) */
#define BUZ_STOP	_IO(BB_MAGIC, 0x11)

/* ---- bb_encoder: read() → struct enc_swing, poll() 지원 ---- */
struct enc_swing {
	__u64 t_first_ns;	/* 첫 유효 전이 시각, ktime_get_ns() */
	__u32 clicks;		/* 첫 전이 후 ENC_WINDOW_MS 동안의 클릭 수 */
	__s32 dir;		/* 마지막 클릭 방향 +1 / -1 */
};
#define ENC_FLUSH	_IO(BB_MAGIC, 0x20)	/* 투구 버튼 직후: 쌓인 펄스 버리기 */
#define ENC_WINDOW_MS	150

/* 실험 2: 인코더 hrtimer 콜백이 실제로 불린 간격 (목표 0.5ms) */
struct enc_stats {
	__u64 n;		/* 측정한 간격 수 */
	__u64 min_ns;
	__u64 max_ns;
	__u64 sum_ns;		/* 평균 = sum_ns / n */
};
#define ENC_GET_STATS	_IOR(BB_MAGIC, 0x21, struct enc_stats)
#define ENC_RESET_STATS	_IO(BB_MAGIC, 0x22)
/* 실험 1: insmod bb_encoder.ko test_pin=16 → GPIO 16 상승 엣지를 t_first로 즉시 READY */

/* ---- bb_led: write() ← 비트마스크 1바이트 ---- */
#define BB_LED_S1	(1u << 0)	/* 스트라이크 1 */
#define BB_LED_S2	(1u << 1)	/* 스트라이크 2 */
#define BB_LED_O1	(1u << 2)	/* 아웃 1 */
#define BB_LED_O2	(1u << 3)	/* 아웃 2 */
#define BB_LED_B1	(1u << 4)	/* 1루 */
#define BB_LED_B2	(1u << 5)	/* 2루 */
#define BB_LED_B3	(1u << 6)	/* 3루 */
#define BB_LED_CURVE	(1u << 7)	/* 구종 공개 (결과 후 변화구였으면) */

/* ---- bb_lcd: write() ← "1줄\n2줄" (각 16자) ---- */
#define LCD_COLS	16
#define LCD_CLEAR	_IO(BB_MAGIC, 0x40)

#endif /* BB_IOCTL_H */
