// SPDX-License-Identifier: GPL-2.0
/*
 * bb_led.c - 74HC595 + LED 8개 (카운트·주자·구종 공개)      담당: C
 *
 * /dev/bb_led
 *   write() : 비트마스크 1바이트 (BB_LED_* 참고)
 *   read()  : 마지막으로 내보낸 값 (디버그용)
 *
 * 타이머 없음. 프로세스 문맥에서만 불리므로 mutex로 보호한다.
 */
#include <linux/module.h>
#include <linux/atomic.h>
#include <linux/fs.h>
#include <linux/cdev.h>
#include <linux/device.h>
#include <linux/uaccess.h>
#include <linux/mutex.h>
#include <linux/delay.h>

#include "bb_gpio.h"
#include "bb_pins.h"
#include "bb_ioctl.h"
#include "bb_compat.h"

#define DEV_NAME	"bb_led"

static void __iomem *base;
static dev_t devno;
static struct cdev bb_cdev;
static struct class *bb_class;

static DEFINE_MUTEX(mtx);
static u8 cur;

/*
 * 8비트를 MSB부터 밀어 넣고 래치한다.
 *  - SH_CP 상승 엣지마다 DS 값이 시프트 레지스터에 한 칸씩 들어간다 (8번 = 8비트).
 *  - 그동안 출력(Q0~Q7)은 바뀌지 않는다. ST_CP 상승 엣지에서 8개가 한꺼번에 바뀐다(래치).
 *    그래서 밀어 넣는 중간 상태가 LED에 깜빡이며 보이지 않는다.
 *  - MSB(bit7)를 먼저 넣으면 8번 민 뒤 bit7이 맨 끝 Q7, bit0이 Q0에 온다.
 *  - 74HC595는 수 MHz까지 받으므로 1us 펄스면 충분히 여유 있다.
 */
static void shift_out(u8 v)
{
	int i;

	for (i = 7; i >= 0; i--) {
		bb_write(base, PIN_595_DS, (v >> i) & 1);
		udelay(1);			/* DS가 안정된 뒤 클록 (setup time) */
		bb_set(base, PIN_595_SHCP);
		udelay(1);
		bb_clr(base, PIN_595_SHCP);
	}
	bb_set(base, PIN_595_STCP);		/* 래치: 8개 출력이 동시에 바뀜 */
	udelay(1);
	bb_clr(base, PIN_595_STCP);
}

static ssize_t led_write(struct file *f, const char __user *buf, size_t len, loff_t *off)
{
	u8 v;

	if (len < 1)
		return -EINVAL;
	if (copy_from_user(&v, buf, 1))
		return -EFAULT;

	mutex_lock(&mtx);
	shift_out(v);
	cur = v;
	mutex_unlock(&mtx);
	return 1;
}

static ssize_t led_read(struct file *f, char __user *buf, size_t len, loff_t *off)
{
	u8 v;

	if (len < 1)
		return -EINVAL;
	mutex_lock(&mtx);
	v = cur;
	mutex_unlock(&mtx);
	if (copy_to_user(buf, &v, 1))
		return -EFAULT;
	return 1;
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

static int led_open(struct inode *inode, struct file *file)
{
	if (atomic_cmpxchg(&already_open, CDEV_NOT_USED, CDEV_EXCLUSIVE_OPEN))
		return -EBUSY;
	/* 쓰는 동안 rmmod 방지 (fops.owner = THIS_MODULE도 같은 일을 한다. 실습과 같이 명시) */
	try_module_get(THIS_MODULE);
	return 0;
}

static int led_release(struct inode *inode, struct file *file)
{
	atomic_set(&already_open, CDEV_NOT_USED);	/* 다음 사용자가 열 수 있게 */
	module_put(THIS_MODULE);
	return 0;
}

static const struct file_operations bb_fops = {
	.owner	= THIS_MODULE,
	.open		= led_open,
	.release	= led_release,
	.write	= led_write,
	.read	= led_read,
};

static int __init bb_led_init(void)
{
	struct device *dev;
	int ret;

	base = ioremap(BB_GPIO_BASE, BB_GPIO_SIZE);
	if (!base)
		return -ENOMEM;

	bb_fsel(base, PIN_595_DS, BB_OUT);
	bb_fsel(base, PIN_595_SHCP, BB_OUT);
	bb_fsel(base, PIN_595_STCP, BB_OUT);
	bb_clr(base, PIN_595_DS);
	bb_clr(base, PIN_595_SHCP);
	bb_clr(base, PIN_595_STCP);
	shift_out(0);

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

	pr_info(DEV_NAME ": loaded (DS %d, SHCP %d, STCP %d)\n",
		PIN_595_DS, PIN_595_SHCP, PIN_595_STCP);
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

static void __exit bb_led_exit(void)
{
	shift_out(0);	/* rmmod 후 LED가 켜진 채 남지 않게 */
	device_destroy(bb_class, devno);
	class_destroy(bb_class);
	cdev_del(&bb_cdev);
	unregister_chrdev_region(devno, 1);
	iounmap(base);
	pr_info(DEV_NAME ": unloaded\n");
}

module_init(bb_led_init);
module_exit(bb_led_exit);
MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("Baseball game - 74HC595 LEDs");
