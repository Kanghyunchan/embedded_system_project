// SPDX-License-Identifier: GPL-2.0
/*
 * bb_encoder.c - 로터리 인코더 (타자의 배트)              담당: B
 *
 * /dev/bb_encoder
 *   read()  : struct enc_swing (READY가 될 때까지 블로킹)
 *   poll()  : READY면 POLLIN. 응용은 poll(fd, 1, 1350)으로 루킹 스트라이크를 판정
 *   ioctl() : ENC_FLUSH - IDLE로 되돌리고 쌓인 펄스 버리기
 *
 * 동작: hrtimer 0.5ms 주기로 A/B를 읽어 쿼드러처 디코딩.
 *       IDLE --첫 유효 전이--> CAPTURE --150ms 후--> READY --read/FLUSH--> IDLE
 */
#include <linux/module.h>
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

#include "bb_gpio.h"
#include "bb_pins.h"
#include "bb_ioctl.h"
#include "bb_compat.h"

#define DEV_NAME	"bb_encoder"
#define SAMPLE_NS	(500 * NSEC_PER_USEC)

/*
 * (prev << 2 | cur) → -1, 0, +1
 * 두 비트가 동시에 바뀐 전이는 0 (바운스·누락으로 보고 무시)
 */
static const s8 qdec[16] __maybe_unused = {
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

static inline u8 read_ab(void)
{
	return (bb_lev(base, PIN_ENC_CLK) << 1) | bb_lev(base, PIN_ENC_DT);
}

static enum hrtimer_restart enc_tick(struct hrtimer *t)
{
	/*
	 * TODO(B): 쿼드러처 디코딩 + 상태 전이 (spin_lock 안에서)
	 *  cur = read_ab(); d = qdec[e.prev << 2 | cur]; e.prev = cur;
	 *  IDLE    : d != 0 이면 t_first = ktime_get_ns(), t_end = t_first + 150ms, CAPTURE
	 *  CAPTURE : acc += d, |acc| == 4 마다 clicks++, dir 기록, acc = 0
	 *            now >= t_end 이면 (|acc| >= 2 남아 있으면 clicks++) READY, wake_up_interruptible(&wq)
	 *  READY   : 무시 (한 투구에 스윙 하나)
	 */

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
			e.st = ENC_IDLE;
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
		e.st = ENC_IDLE;
		e.acc = 0;
		e.clicks = 0;
		e.prev = read_ab();
		spin_unlock_irqrestore(&lock, flags);
		return 0;
	default:
		return -ENOTTY;
	}
}

static const struct file_operations bb_fops = {
	.owner		= THIS_MODULE,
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
	hrtimer_start(&tmr, ns_to_ktime(SAMPLE_NS), HRTIMER_MODE_REL);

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
