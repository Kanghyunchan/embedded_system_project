/* SPDX-License-Identifier: GPL-2.0 */
/*
 * bb_gpio.h - BCM2711(Raspberry Pi 4B) GPIO 레지스터 헬퍼 (커널 전용)
 *
 * 수업 규칙: gpiod/WiringPi나 커널 기존 GPIO 드라이버를 쓰지 않고
 * 레지스터를 ioremap해서 직접 제어한다.
 *
 * 사용법: 모듈마다 init에서 base = ioremap(BB_GPIO_BASE, BB_GPIO_SIZE) 후
 *         아래 함수에 base를 넘긴다. request_mem_region은 하지 않는다
 *         (여러 모듈이 같은 영역을 쓰기 때문).
 */
#ifndef BB_GPIO_H
#define BB_GPIO_H

#ifdef __KERNEL__

#include <linux/io.h>
#include <linux/types.h>

#define BB_GPIO_BASE	0xFE200000	/* Pi 4B. (Pi 3은 0x3F200000) */
#define BB_GPIO_SIZE	0xF4

/* 레지스터 오프셋 */
#define BB_GPFSEL0	0x00	/* 핀 기능, 핀당 3비트, 레지스터당 10핀 */
#define BB_GPSET0	0x1C	/* 1을 쓴 비트만 HIGH */
#define BB_GPCLR0	0x28	/* 1을 쓴 비트만 LOW */
#define BB_GPLEV0	0x34	/* 현재 핀 레벨 */
#define BB_GPPUPPDN0	0xE4	/* 풀업/풀다운, 핀당 2비트, 레지스터당 16핀 (BCM2711) */

enum { BB_IN = 0, BB_OUT = 1 };
enum { BB_PULL_NONE = 0, BB_PULL_UP = 1, BB_PULL_DOWN = 2 };

/* 읽고-고치고-쓰기라서 init/exit에서만 부른다 */
static inline void bb_fsel(void __iomem *b, int pin, int mode)
{
	void __iomem *r = b + BB_GPFSEL0 + (pin / 10) * 4;
	u32 v = ioread32(r);

	v &= ~(7u << ((pin % 10) * 3));
	v |= (mode & 7u) << ((pin % 10) * 3);
	iowrite32(v, r);
}

/* 읽고-고치고-쓰기라서 init/exit에서만 부른다 */
static inline void bb_pull(void __iomem *b, int pin, int pull)
{
	void __iomem *r = b + BB_GPPUPPDN0 + (pin / 16) * 4;
	u32 v = ioread32(r);

	v &= ~(3u << ((pin % 16) * 2));
	v |= (pull & 3u) << ((pin % 16) * 2);
	iowrite32(v, r);
}

/* GPSET/GPCLR은 1을 쓴 비트에만 작용하므로 다른 모듈의 핀을 건드리지 않는다 */
static inline void bb_set(void __iomem *b, int pin)
{
	iowrite32(1u << pin, b + BB_GPSET0);
}

static inline void bb_clr(void __iomem *b, int pin)
{
	iowrite32(1u << pin, b + BB_GPCLR0);
}

static inline void bb_write(void __iomem *b, int pin, int v)
{
	if (v)
		bb_set(b, pin);
	else
		bb_clr(b, pin);
}

static inline int bb_lev(void __iomem *b, int pin)
{
	return (ioread32(b + BB_GPLEV0) >> pin) & 1;
}

#endif /* __KERNEL__ */
#endif /* BB_GPIO_H */
