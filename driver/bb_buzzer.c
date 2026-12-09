// SPDX-License-Identifier: GPL-2.0
/*
 * bb_buzzer.c - 액티브 부저 (투구 신호 + 효과음)          담당: A
 *
 * /dev/bb_buzzer
 *   write() : 패턴 번호 1바이트(BB_BUZ_*), 즉시 반환하고 커널 타이머가 재생
 *   ioctl() : BUZ_GET_T0 - 마지막 투구 신호가 켜진 시각(ns, ktime_get_ns)
 *             BUZ_STOP   - 재생 중단
 *
 * t0는 판정의 기준이다. 응용이 아니라 이 드라이버가 GPIO를 켜는
 * 바로 다음 줄에서 찍어야 스케줄링 지연이 판정에 섞이지 않는다.
 *
 * [확장판 구조] 타이머는 init에서 한 번만, 코어 0에 고정(PINNED)해서 시작하고
 * 1ms마다 계속 돈다. write()는 타이머를 건드리지 않는다.
 *   - write()가 hrtimer_start()를 부르면 그 호출은 baseball(코어 1)에서 오므로
 *     콜백도 코어 1로 옮겨 간다. 그래서 write()는 첫 칸만 켜고 상태만 바꾼다.
 *   - 콜백은 남은 ms(remain)를 1씩 줄이다가 0이 되면 다음 칸으로 넘어간다.
 */
#include <linux/module.h>
#include <linux/atomic.h>
#include <linux/fs.h>
#include <linux/cdev.h>
#include <linux/device.h>
#include <linux/uaccess.h>
#include <linux/spinlock.h>
#include <linux/hrtimer.h>
#include <linux/ktime.h>
#include <linux/timekeeping.h>

#include "bb_gpio.h"
#include "bb_pins.h"
#include "bb_ioctl.h"
#include "bb_compat.h"

#define DEV_NAME	"bb_buzzer"
#define PAT_LEN		12
#define TICK_NS		(1 * NSEC_PER_MSEC)

/* ms 단위, 켜짐/꺼짐 번갈아, 0이면 끝 */
static const u16 pat[BB_BUZ_NPAT][PAT_LEN] = {
	[BB_BUZ_PITCH]  = { 80, 0 },
	[BB_BUZ_STRIKE] = { 60, 60, 60, 0 },
	[BB_BUZ_OUT]    = { 500, 0 },
	[BB_BUZ_HIT]    = { 60, 60, 60, 60, 60, 0 },
	[BB_BUZ_HOMER]  = { 300, 100, 80, 100, 300, 0 },
	[BB_BUZ_CHANGE] = { 150, 150, 600, 0 },
};

static void __iomem *base;
static dev_t devno;
static struct cdev bb_cdev;
static struct class *bb_class;

static DEFINE_SPINLOCK(lock);
static struct hrtimer tmr;	/* 1ms 주기, init에서 한 번만 시작 (코어 0 고정) */
static int cur_pat = -1;	/* 재생 중인 패턴, -1 = 없음 */
static int cur_step;	/* 패턴 안의 칸 */
static int remain;	/* 지금 칸의 남은 ms */
static u64 t0_ns;		/* 마지막 투구 신호 켜진 시각 */

static enum hrtimer_restart buz_tick(struct hrtimer *t)
{
	/*
	 * 패턴 재생. 콜백은 hardirq 문맥(인터럽트 꺼짐)에서 불리므로
	 * irqsave 없이 spin_lock만으로 write()/ioctl()과 배타가 된다.
	 * 재생할 것이 없어도, 재생이 끝나도 타이머는 멈추지 않는다.
	 */
	spin_lock(&lock);
	if (cur_pat >= 0 && --remain <= 0) {
		cur_step++;
		if (cur_step >= PAT_LEN || pat[cur_pat][cur_step] == 0) {
			bb_clr(base, PIN_BUZZER);	/* 패턴 끝 */
			cur_pat = -1;
		} else {
			if (cur_step % 2 == 0)
				bb_set(base, PIN_BUZZER);	/* 짝수 칸 = 켜짐 */
			else
				bb_clr(base, PIN_BUZZER);	/* 홀수 칸 = 꺼짐 */
			remain = pat[cur_pat][cur_step];
		}
	}
	spin_unlock(&lock);

	hrtimer_forward_now(t, ns_to_ktime(TICK_NS));
	return HRTIMER_RESTART;
}

static ssize_t buz_write(struct file *f, const char __user *buf, size_t len, loff_t *off)
{
	unsigned long flags;
	u8 p;

	if (len < 1)
		return -EINVAL;
	if (copy_from_user(&p, buf, 1))
		return -EFAULT;
	if (p >= BB_BUZ_NPAT)
		return -EINVAL;

	/*
	 * 재생 시작 - 타이머는 건드리지 않는다 (hrtimer_start/cancel 금지).
	 * 첫 칸만 여기서 켜고, 이후 칸은 1ms 콜백이 넘긴다.
	 * 인터럽트를 막은 채로 켜고 찍으므로 두 줄 사이에 끼어드는 것이 없다.
	 * 재생 중에 새 패턴이 오면 그냥 덮어쓴다.
	 */
	spin_lock_irqsave(&lock, flags);
	cur_pat = p;
	cur_step = 0;
	remain = pat[p][0];
	bb_set(base, PIN_BUZZER);
	if (p == BB_BUZ_PITCH)
		t0_ns = ktime_get_ns();	/* bb_set 바로 다음: 소리가 난 순간 */
	spin_unlock_irqrestore(&lock, flags);

	return 1;
}

static long buz_ioctl(struct file *f, unsigned int cmd, unsigned long arg)
{
	unsigned long flags;
	u64 t;

	switch (cmd) {
	case BUZ_GET_T0:
		spin_lock_irqsave(&lock, flags);
		t = t0_ns;
		spin_unlock_irqrestore(&lock, flags);
		if (copy_to_user((void __user *)arg, &t, sizeof(t)))
			return -EFAULT;
		return 0;
	case BUZ_STOP:
		spin_lock_irqsave(&lock, flags);
		bb_clr(base, PIN_BUZZER);
		cur_pat = -1;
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

static int buz_open(struct inode *inode, struct file *file)
{
	if (atomic_cmpxchg(&already_open, CDEV_NOT_USED, CDEV_EXCLUSIVE_OPEN))
		return -EBUSY;
	/* 쓰는 동안 rmmod 방지 (fops.owner = THIS_MODULE도 같은 일을 한다. 실습과 같이 명시) */
	try_module_get(THIS_MODULE);
	return 0;
}

static int buz_release(struct inode *inode, struct file *file)
{
	atomic_set(&already_open, CDEV_NOT_USED);	/* 다음 사용자가 열 수 있게 */
	module_put(THIS_MODULE);
	return 0;
}

static const struct file_operations bb_fops = {
	.owner		= THIS_MODULE,
	.open		= buz_open,
	.release	= buz_release,
	.write		= buz_write,
	.unlocked_ioctl	= buz_ioctl,
};

static int __init bb_buzzer_init(void)
{
	struct device *dev;
	int ret;

	base = ioremap(BB_GPIO_BASE, BB_GPIO_SIZE);
	if (!base)
		return -ENOMEM;

	bb_fsel(base, PIN_BUZZER, BB_OUT);
	bb_clr(base, PIN_BUZZER);
	BB_HRTIMER_INIT(&tmr, buz_tick);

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

	/* PINNED: insmod를 실행한 코어(scripts/load.sh가 코어 0으로 고정)에 붙는다 */
	hrtimer_start(&tmr, ns_to_ktime(TICK_NS), HRTIMER_MODE_REL_PINNED);

	pr_info(DEV_NAME ": loaded (GPIO %d)\n", PIN_BUZZER);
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

static void __exit bb_buzzer_exit(void)
{
	hrtimer_cancel(&tmr);
	bb_clr(base, PIN_BUZZER);	/* rmmod 후 계속 울리지 않게 */
	bb_fsel(base, PIN_BUZZER, BB_IN);
	device_destroy(bb_class, devno);
	class_destroy(bb_class);
	cdev_del(&bb_cdev);
	unregister_chrdev_region(devno, 1);
	iounmap(base);
	pr_info(DEV_NAME ": unloaded\n");
}

module_init(bb_buzzer_init);
module_exit(bb_buzzer_exit);
MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("Baseball game - active buzzer");
