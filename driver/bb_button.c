// SPDX-License-Identifier: GPL-2.0
/*
 * bb_button.c - 투수 버튼 2개 (직구 / 변화구)            담당: A
 *
 * /dev/bb_button
 *   read()  : 눌린 버튼 번호 1바이트 (BB_BTN_FAST=1, BB_BTN_CURVE=2), 없으면 블로킹
 *   poll()  : 큐가 비어 있지 않으면 POLLIN
 *   ioctl() : BTN_FLUSH - 쌓인 입력 버리기
 *
 * 1ms hrtimer로 GPLEV를 읽어 5ms 디바운스하고, 눌림(0→1)만 kfifo에 넣는다.
 */
#include <linux/module.h>
#include <linux/atomic.h>
#include <linux/fs.h>
#include <linux/cdev.h>
#include <linux/device.h>
#include <linux/uaccess.h>
#include <linux/kfifo.h>
#include <linux/wait.h>
#include <linux/poll.h>
#include <linux/spinlock.h>
#include <linux/hrtimer.h>
#include <linux/ktime.h>

#include "bb_gpio.h"
#include "bb_pins.h"
#include "bb_ioctl.h"
#include "bb_compat.h"

#define DEV_NAME	"bb_button"
#define SAMPLE_NS	(1 * NSEC_PER_MSEC)
#define DEBOUNCE_MS	5

struct bb_btn {
	int pin;
	u8 id;		/* BB_BTN_FAST / BB_BTN_CURVE */
	int stable;	/* 디바운스된 상태, 1 = 눌림 */
	int cnt;	/* 새 값이 유지된 횟수(ms) */
};

static struct bb_btn btn[2] = {
	{ .pin = PIN_BTN_FAST,  .id = BB_BTN_FAST },
	{ .pin = PIN_BTN_CURVE, .id = BB_BTN_CURVE },
};

static void __iomem *base;
static dev_t devno;
static struct cdev bb_cdev;
static struct class *bb_class;

static DECLARE_KFIFO(evq, u8, 8);
static DECLARE_WAIT_QUEUE_HEAD(wq);
static DEFINE_SPINLOCK(lock);
static struct hrtimer tmr;

static enum hrtimer_restart btn_tick(struct hrtimer *t)
{
	/* 새 값이 DEBOUNCE_MS번 연속이면 상태를 바꾼다. hardirq 문맥이라 spin_lock으로 충분 */
	int i, raw;

	for (i = 0; i < 2; i++) {
		struct bb_btn *b = &btn[i];

		raw = !bb_lev(base, b->pin);	/* 외부 풀업: 누르면 LOW → 1 */
		if (raw == b->stable) {
			b->cnt = 0;		/* 튀었다가 돌아옴 → 처음부터 */
			continue;
		}
		if (++b->cnt < DEBOUNCE_MS)
			continue;

		b->stable = raw;
		b->cnt = 0;
		if (raw) {			/* 0→1 눌림만 이벤트, 뗄 때는 없음 */
			spin_lock(&lock);
			kfifo_put(&evq, b->id);	/* 꽉 차면 버려진다 (0 반환) */
			spin_unlock(&lock);
			wake_up_interruptible(&wq);
		}
	}

	hrtimer_forward_now(t, ns_to_ktime(SAMPLE_NS));
	return HRTIMER_RESTART;
}

static ssize_t btn_read(struct file *f, char __user *buf, size_t len, loff_t *off)
{
	unsigned long flags;
	u8 v;
	int got;
	int ret;

	if (len < 1)
		return -EINVAL;

	for (;;) {
		spin_lock_irqsave(&lock, flags);
		got = kfifo_get(&evq, &v);
		spin_unlock_irqrestore(&lock, flags);
		if (got)
			break;
		if (f->f_flags & O_NONBLOCK)
			return -EAGAIN;
		ret = wait_event_interruptible(wq, !kfifo_is_empty(&evq));
		if (ret)
			return ret;
	}

	if (copy_to_user(buf, &v, 1))
		return -EFAULT;
	return 1;
}

static __poll_t btn_poll(struct file *f, poll_table *wait)
{
	poll_wait(f, &wq, wait);
	return kfifo_is_empty(&evq) ? 0 : (EPOLLIN | EPOLLRDNORM);
}

static long btn_ioctl(struct file *f, unsigned int cmd, unsigned long arg)
{
	unsigned long flags;

	switch (cmd) {
	case BTN_FLUSH:
		spin_lock_irqsave(&lock, flags);
		kfifo_reset(&evq);
		spin_unlock_irqrestore(&lock, flags);
		return 0;
	default:
		return -ENOTTY;
	}
}

/*
 * 단독 열기: 한 번에 한 프로그램만 연다 (이미 열려 있으면 -EBUSY).
 * 확인과 변경을 atomic_cmpxchg 한 번에 해서 동시에 열어도 둘 다 통과하지 못한다.
 */
enum {
	CDEV_NOT_USED = 0,
	CDEV_EXCLUSIVE_OPEN = 1,
};

static atomic_t already_open = ATOMIC_INIT(CDEV_NOT_USED);

static int btn_open(struct inode *inode, struct file *file)
{
	if (atomic_cmpxchg(&already_open, CDEV_NOT_USED, CDEV_EXCLUSIVE_OPEN))
		return -EBUSY;
	/* 열려 있는 동안 rmmod 방지 */
	try_module_get(THIS_MODULE);
	return 0;
}

static int btn_release(struct inode *inode, struct file *file)
{
	atomic_set(&already_open, CDEV_NOT_USED);
	module_put(THIS_MODULE);
	return 0;
}

static const struct file_operations bb_fops = {
	.owner		= THIS_MODULE,
	.open		= btn_open,
	.release	= btn_release,
	.read		= btn_read,
	.poll		= btn_poll,
	.unlocked_ioctl	= btn_ioctl,
};

static int __init bb_button_init(void)
{
	struct device *dev;
	int i, ret;

	base = ioremap(BB_GPIO_BASE, BB_GPIO_SIZE);
	if (!base)
		return -ENOMEM;

	for (i = 0; i < 2; i++) {
		bb_fsel(base, btn[i].pin, BB_IN);
		bb_pull(base, btn[i].pin, BB_PULL_NONE);	/* 외부 10kΩ 풀업 사용 */
	}
	INIT_KFIFO(evq);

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

	BB_HRTIMER_INIT(&tmr, btn_tick);
	/* PINNED: insmod한 코어(load.sh에서 코어 0)에 고정. 다른 곳에서 다시 시작하지 않는다 */
	hrtimer_start(&tmr, ns_to_ktime(SAMPLE_NS), HRTIMER_MODE_REL_PINNED);

	pr_info(DEV_NAME ": loaded (GPIO %d, %d)\n", PIN_BTN_FAST, PIN_BTN_CURVE);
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

static void __exit bb_button_exit(void)
{
	hrtimer_cancel(&tmr);
	device_destroy(bb_class, devno);
	class_destroy(bb_class);
	cdev_del(&bb_cdev);
	unregister_chrdev_region(devno, 1);
	iounmap(base);
	pr_info(DEV_NAME ": unloaded\n");
}

module_init(bb_button_init);
module_exit(bb_button_exit);
MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("Baseball game - pitcher buttons");
