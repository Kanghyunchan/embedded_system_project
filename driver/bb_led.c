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

/* 8비트를 MSB부터 밀어 넣고 래치한다 */
static void shift_out(u8 v)
{
	/*
	 * TODO(C):
	 *  for (i = 7; i >= 0; i--) {
	 *      DS = (v >> i) & 1;  SHCP HIGH → udelay(1) → LOW
	 *  }
	 *  STCP HIGH → udelay(1) → LOW   (래치 순간에 8개가 한꺼번에 바뀐다)
	 */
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

static const struct file_operations bb_fops = {
	.owner	= THIS_MODULE,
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
