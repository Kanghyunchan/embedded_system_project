// SPDX-License-Identifier: GPL-2.0
/*
 * bb_encoder.c - 로터리 인코더 (타자의 배트)              담당: B
 *
 * /dev/bb_encoder
 *   read()  : struct enc_swing (READY가 될 때까지 블로킹)
 *   poll()  : READY면 POLLIN. 응용은 poll(fd, 1, 1350)으로 루킹 스트라이크를 판정
 *   ioctl() : ENC_FLUSH - IDLE로 되돌리고 쌓인 펄스 버리기
 *
 *           ENC_GET_STATS / ENC_RESET_STATS - 타이머 호출 간격 통계 (실험 2)
 *
 * 동작: hrtimer 0.5ms 주기로 A/B를 읽어 쿼드러처 디코딩.
 *       IDLE --첫 유효 전이--> CAPTURE --150ms 후--> READY --read/FLUSH--> IDLE
 *
 * 테스트 모드 (실험 1): sudo insmod bb_encoder.ko test_pin=16
 *   GPIO 16(부저 핀과 1kΩ으로 연결)의 상승 엣지를 같은 타이머로 감지해
 *   t_first에 찍고, 150ms 창 없이 바로 READY로 만든다(clicks = 0).
 *   응용은 평소처럼 poll/read 하면 된다. 핀 모드는 init에서만 설정한다.
 */
#include <linux/module.h>
#include <linux/atomic.h>
#include <linux/fs.h>
#include <linux/cdev.h>
#include <linux/device.h>
#include <linux/uaccess.h>
#include <linux/wait.h>
#include <linux/poll.h>
#include <linux/spinlock.h>
#include <linux/hrtimer.h>
#include <linux/ktime.h>
#include <linux/timekeeping.h>
#include <linux/string.h>
#include <linux/moduleparam.h>

#include "bb_gpio.h"
#include "bb_pins.h"
#include "bb_ioctl.h"
#include "bb_compat.h"

#define DEV_NAME	"bb_encoder"
#define SAMPLE_NS	(500 * NSEC_PER_USEC)

static int test_pin = -1;
module_param(test_pin, int, 0444);
MODULE_PARM_DESC(test_pin, "실험 1용 루프백 입력 핀 (BCM), -1 = 끔");

/*
 * (prev << 2 | cur) → -1, 0, +1
 * 두 비트가 동시에 바뀐 전이는 0 (바운스·누락으로 보고 무시)
 */
static const s8 qdec[16] = {
	 0, -1, +1,  0,
	+1,  0,  0, -1,
	-1,  0,  0, +1,
	 0, +1, -1,  0,
};

enum enc_state { ENC_IDLE, ENC_CAPTURE, ENC_READY };

static struct {
	u8 prev;		/* 직전 A/B 2비트 */
	s8 acc;			/* 전이 누적, ±4가 되면 클릭 1 */
	enum enc_state st;
	u64 t_first;		/* 첫 유효 전이 시각 */
	u64 t_end;		/* 스윙 창이 닫히는 시각 */
	u32 clicks;
	s32 dir;
} e;

static void __iomem *base;
static dev_t devno;
static struct cdev bb_cdev;
static struct class *bb_class;

static DECLARE_WAIT_QUEUE_HEAD(wq);
static DEFINE_SPINLOCK(lock);
static struct hrtimer tmr;

static struct enc_stats stats;	/* 실험 2: 콜백 호출 간격 */
static u64 last_tick;
static int test_prev;		/* 테스트 모드: 직전 GPIO 16 값 */

static inline u8 read_ab(void)
{
	return (bb_lev(base, PIN_ENC_CLK) << 1) | bb_lev(base, PIN_ENC_DT);
}

static enum hrtimer_restart enc_tick(struct hrtimer *t)
{
	u64 now = ktime_get_ns();
	int wake = 0;

	/*
	 * 콜백은 hardirq 문맥(인터럽트 꺼짐)이므로 irqsave 없이 spin_lock으로 충분.
	 * wake_up_interruptible()은 락을 푼 뒤 호출한다.
	 */
	spin_lock(&lock);

	/* 실험 2: 0.5ms 타이머 호출 간격 통계 */
	if (last_tick != 0) {
		u64 dt = now - last_tick;

		stats.n++;
		stats.sum_ns += dt;
		if (dt < stats.min_ns)
			stats.min_ns = dt;
		if (dt > stats.max_ns)
			stats.max_ns = dt;
	}
	last_tick = now;

	if (test_pin >= 0) {
		/* 실험 1 테스트 모드: GPIO 상승 엣지를 150ms 창 없이 즉시 READY */
		int v = bb_lev(base, test_pin);

		if (test_prev == 0 && v == 1 && e.st == ENC_IDLE) {
			e.t_first = now;
			e.clicks = 0;
			e.dir = 0;
			WRITE_ONCE(e.st, ENC_READY);
			wake = 1;
		}
		test_prev = v;
	} else {
		/* 일반 모드: A/B 쿼드러처 디코딩 + 150ms 스윙 창 */
		u8 cur = read_ab();
		s8 d = qdec[(e.prev << 2) | cur];

		e.prev = cur;

		switch (e.st) {
		case ENC_IDLE:
			if (d != 0) {
				e.t_first = now;
				e.t_end = now + (u64)ENC_WINDOW_MS * NSEC_PER_MSEC;
				e.acc = d;
				e.clicks = 0;
				e.dir = d;
				WRITE_ONCE(e.st, ENC_CAPTURE);
			}
			break;
		case ENC_CAPTURE:
			e.acc += d;
			if (e.acc >= 4 || e.acc <= -4) {
				e.clicks++;
				e.dir = e.acc > 0 ? 1 : -1;
				e.acc = 0;
			}
			if (now >= e.t_end) {
				if (e.acc >= 2 || e.acc <= -2) {
					e.clicks++;
					e.dir = e.acc > 0 ? 1 : -1;
				}
				e.acc = 0;
				if (e.clicks > 0) {
					WRITE_ONCE(e.st, ENC_READY);
					wake = 1;
				} else {
					/* 1전이 바운스만 튄 경우는 스윙으로 치지 않고 복귀 */
					WRITE_ONCE(e.st, ENC_IDLE);
				}
			}
			break;
		case ENC_READY:
			/* 한 투구에 스윙 하나: read()/ENC_FLUSH 전까지 무시 (e.prev만 최신 유지) */
			break;
		}
	}

	spin_unlock(&lock);

	if (wake)
		wake_up_interruptible(&wq);

	hrtimer_forward_now(t, ns_to_ktime(SAMPLE_NS));
	return HRTIMER_RESTART;
}

static ssize_t enc_read(struct file *f, char __user *buf, size_t len, loff_t *off)
{
	struct enc_swing s;
	unsigned long flags;
	int ret;

	if (len < sizeof(s))
		return -EINVAL;

	for (;;) {
		spin_lock_irqsave(&lock, flags);
		if (e.st == ENC_READY) {
			s.t_first_ns = e.t_first;
			s.clicks = e.clicks;
			s.dir = e.dir;
			WRITE_ONCE(e.st, ENC_IDLE);
			e.acc = 0;
			e.clicks = 0;
			spin_unlock_irqrestore(&lock, flags);
			break;
		}
		spin_unlock_irqrestore(&lock, flags);
		if (f->f_flags & O_NONBLOCK)
			return -EAGAIN;
		ret = wait_event_interruptible(wq, READ_ONCE(e.st) == ENC_READY);
		if (ret)
			return ret;
	}

	if (copy_to_user(buf, &s, sizeof(s)))
		return -EFAULT;
	return sizeof(s);
}

static __poll_t enc_poll(struct file *f, poll_table *wait)
{
	poll_wait(f, &wq, wait);
	return READ_ONCE(e.st) == ENC_READY ? (EPOLLIN | EPOLLRDNORM) : 0;
}

static long enc_ioctl(struct file *f, unsigned int cmd, unsigned long arg)
{
	unsigned long flags;

	switch (cmd) {
	case ENC_FLUSH:
		spin_lock_irqsave(&lock, flags);
		WRITE_ONCE(e.st, ENC_IDLE);
		e.acc = 0;
		e.clicks = 0;
		e.dir = 0;
		e.prev = read_ab();
		if (test_pin >= 0)
			test_prev = bb_lev(base, test_pin);
		spin_unlock_irqrestore(&lock, flags);
		return 0;
	case ENC_GET_STATS: {
		struct enc_stats s;

		spin_lock_irqsave(&lock, flags);
		s = stats;
		spin_unlock_irqrestore(&lock, flags);
		if (copy_to_user((void __user *)arg, &s, sizeof(s)))
			return -EFAULT;
		return 0;
	}
	case ENC_RESET_STATS:
		spin_lock_irqsave(&lock, flags);
		memset(&stats, 0, sizeof(stats));
		stats.min_ns = U64_MAX;
		last_tick = 0;
		spin_unlock_irqrestore(&lock, flags);
		return 0;
	default:
		return -ENOTTY;
	}
}

/*
 * 단독 열기 (실습 7주차 led.c와 같은 방식)
 * 한 번에 한 프로그램만 연다. 게임(baseball)이 열고 있는데 테스트 프로그램을 또 실행하면
 * open()이 -EBUSY로 실패한다 → 두 프로그램이 같은 장치를 동시에 쓰며 섞이는 일이 없다.
 * atomic_cmpxchg: "값이 NOT_USED면 EXCLUSIVE_OPEN으로 바꾸고 이전 값을 돌려준다"를 한 번에(원자적으로) 한다.
 * 읽고-비교하고-쓰기가 쪼개지면 두 프로그램이 동시에 열 때 둘 다 통과할 수 있다.
 */
enum {
	CDEV_NOT_USED = 0,
	CDEV_EXCLUSIVE_OPEN = 1,
};

static atomic_t already_open = ATOMIC_INIT(CDEV_NOT_USED);

static int enc_open(struct inode *inode, struct file *file)
{
	if (atomic_cmpxchg(&already_open, CDEV_NOT_USED, CDEV_EXCLUSIVE_OPEN))
		return -EBUSY;
	/* 쓰는 동안 rmmod 방지 (fops.owner = THIS_MODULE도 같은 일을 한다. 실습과 같이 명시) */
	try_module_get(THIS_MODULE);
	return 0;
}

static int enc_release(struct inode *inode, struct file *file)
{
	atomic_set(&already_open, CDEV_NOT_USED);	/* 다음 사용자가 열 수 있게 */
	module_put(THIS_MODULE);
	return 0;
}

static const struct file_operations bb_fops = {
	.owner		= THIS_MODULE,
	.open		= enc_open,
	.release	= enc_release,
	.read		= enc_read,
	.poll		= enc_poll,
	.unlocked_ioctl	= enc_ioctl,
};

static int __init bb_encoder_init(void)
{
	struct device *dev;
	int ret;

	base = ioremap(BB_GPIO_BASE, BB_GPIO_SIZE);
	if (!base)
		return -ENOMEM;

	bb_fsel(base, PIN_ENC_CLK, BB_IN);
	bb_fsel(base, PIN_ENC_DT, BB_IN);
	/* 모듈에 풀업 저항이 없으면 BB_PULL_UP으로 바꾼다 */
	bb_pull(base, PIN_ENC_CLK, BB_PULL_NONE);
	bb_pull(base, PIN_ENC_DT, BB_PULL_NONE);
	e.prev = read_ab();
	e.st = ENC_IDLE;
	stats.min_ns = U64_MAX;
	if (test_pin >= 0) {
		/* 런타임에 핀 모드를 바꾸지 않는다: GPFSEL은 여러 모듈이 같이 쓰는 레지스터 */
		bb_fsel(base, test_pin, BB_IN);
		bb_pull(base, test_pin, BB_PULL_DOWN);
		test_prev = bb_lev(base, test_pin);
		pr_info(DEV_NAME ": test mode, loopback GPIO %d\n", test_pin);
	}

	ret = alloc_chrdev_region(&devno, 0, 1, DEV_NAME);
	if (ret)
		goto err_unmap;
	cdev_init(&bb_cdev, &bb_fops);
	ret = cdev_add(&bb_cdev, devno, 1);
	if (ret)
		goto err_region;
	bb_class = BB_CLASS_CREATE(DEV_NAME);
	if (IS_ERR(bb_class)) {
		ret = PTR_ERR(bb_class);
		goto err_cdev;
	}
	dev = device_create(bb_class, NULL, devno, NULL, DEV_NAME);
	if (IS_ERR(dev)) {
		ret = PTR_ERR(dev);
		goto err_class;
	}

	BB_HRTIMER_INIT(&tmr, enc_tick);
	/* PINNED: insmod를 실행한 코어(scripts/load.sh가 코어 0으로 고정)에 붙는다.
	 * 타이머는 여기서만 시작한다. ioctl(ENC_FLUSH)에서 다시 걸면 코어 1로 옮겨 간다. */
	hrtimer_start(&tmr, ns_to_ktime(SAMPLE_NS), HRTIMER_MODE_REL_PINNED);

	pr_info(DEV_NAME ": loaded (CLK %d, DT %d)\n", PIN_ENC_CLK, PIN_ENC_DT);
	return 0;

err_class:
	class_destroy(bb_class);
err_cdev:
	cdev_del(&bb_cdev);
err_region:
	unregister_chrdev_region(devno, 1);
err_unmap:
	iounmap(base);
	return ret;
}

static void __exit bb_encoder_exit(void)
{
	hrtimer_cancel(&tmr);
	if (test_pin >= 0)
		bb_pull(base, test_pin, BB_PULL_NONE);
	device_destroy(bb_class, devno);
	class_destroy(bb_class);
	cdev_del(&bb_cdev);
	unregister_chrdev_region(devno, 1);
	iounmap(base);
	pr_info(DEV_NAME ": unloaded\n");
}

module_init(bb_encoder_init);
module_exit(bb_encoder_exit);
MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("Baseball game - rotary encoder bat");
