/* SPDX-License-Identifier: GPL-2.0 */
/*
 * bb_compat.h - 커널 버전별 API 차이를 감추는 매크로 (커널 전용)
 */
#ifndef BB_COMPAT_H
#define BB_COMPAT_H

#ifdef __KERNEL__

#include <linux/version.h>
#include <linux/device.h>
#include <linux/hrtimer.h>

/* class_create()는 6.4부터 owner 인자가 빠졌다 */
#if LINUX_VERSION_CODE >= KERNEL_VERSION(6, 4, 0)
#define BB_CLASS_CREATE(name)	class_create(name)
#else
#define BB_CLASS_CREATE(name)	class_create(THIS_MODULE, name)
#endif

/* hrtimer_setup()은 6.13부터, 그 전에는 hrtimer_init() + function 대입 */
#if LINUX_VERSION_CODE >= KERNEL_VERSION(6, 13, 0)
#define BB_HRTIMER_INIT(t, fn) \
	hrtimer_setup((t), (fn), CLOCK_MONOTONIC, HRTIMER_MODE_REL)
#else
#define BB_HRTIMER_INIT(t, fn) do { \
	hrtimer_init((t), CLOCK_MONOTONIC, HRTIMER_MODE_REL); \
	(t)->function = (fn); \
} while (0)
#endif

#endif /* __KERNEL__ */
#endif /* BB_COMPAT_H */
