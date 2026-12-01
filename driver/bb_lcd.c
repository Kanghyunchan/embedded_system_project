// SPDX-License-Identifier: GPL-2.0
/*
 * bb_lcd.c - LCD1602 (HD44780, 4비트 모드)                 담당: C
 *
 * /dev/bb_lcd
 *   write() : "1줄\n2줄" (각 최대 16자). \n이 없으면 1줄만 바꾼다
 *   ioctl() : LCD_CLEAR
 *
 * 명령마다 기다려야 해서 잠들 수 있는 프로세스 문맥(init, write)에서만 동작한다.
 */
#include <linux/module.h>
#include <linux/fs.h>
#include <linux/cdev.h>
#include <linux/device.h>
#include <linux/uaccess.h>
#include <linux/mutex.h>
#include <linux/delay.h>
#include <linux/string.h>

#include "bb_gpio.h"
#include "bb_pins.h"
#include "bb_ioctl.h"
#include "bb_compat.h"

#define DEV_NAME	"bb_lcd"
#define WBUF		(LCD_COLS * 2 + 2)

static void __iomem *base;
static dev_t devno;
static struct cdev bb_cdev;
static struct class *bb_class;

static DEFINE_MUTEX(mtx);
static char shown[2][LCD_COLS + 1];	/* 지금 화면에 있는 내용 (같은 줄은 다시 안 씀) */

static const int lcd_pins[] = {
	PIN_LCD_RS, PIN_LCD_E, PIN_LCD_D4, PIN_LCD_D5, PIN_LCD_D6, PIN_LCD_D7,
};

/* D4~D7에 4비트를 놓고 E 펄스 */
static void __maybe_unused lcd_nibble(u8 v)
{
	/* TODO(C): D4~D7 = v의 bit0~3, E HIGH → udelay(1) → LOW → udelay(50) */
}

static void lcd_cmd(u8 c)
{
	/* TODO(C): RS = 0, 상위 니블 → 하위 니블. 0x01/0x02는 끝나고 msleep(2) */
}

static void lcd_data(u8 ch)
{
	/* TODO(C): RS = 1, 상위 니블 → 하위 니블 */
}

static void lcd_hw_init(void)
{
	/*
	 * TODO(C): HD44780 4비트 초기화
	 *  msleep(50)
	 *  nibble 0x3 → msleep(5) → nibble 0x3 → udelay(150) → nibble 0x3
	 *  nibble 0x2 (여기서부터 4비트)
	 *  cmd 0x28 (2줄, 5x8) → 0x08 (끄기) → 0x01 (지우기) → 0x06 (커서 →) → 0x0C (켜기)
	 */
}

/* 한 줄을 16자로 채워서 쓴다 */
static void lcd_line(int row, const char *s, int n)
{
	char line[LCD_COLS + 1];
	int i;

	for (i = 0; i < LCD_COLS; i++) {
		char ch = (i < n) ? s[i] : ' ';

		line[i] = (ch >= 0x20 && ch < 0x7F) ? ch : '?';
	}
	line[LCD_COLS] = '\0';
	if (!strcmp(line, shown[row]))
		return;

	lcd_cmd(row == 0 ? 0x80 : 0xC0);
	for (i = 0; i < LCD_COLS; i++)
		lcd_data(line[i]);
	strscpy(shown[row], line, sizeof(shown[row]));
}

static ssize_t lcd_write(struct file *f, const char __user *buf, size_t len, loff_t *off)
{
	char k[WBUF + 1];
	size_t n = min_t(size_t, len, WBUF);
	char *nl;

	if (copy_from_user(k, buf, n))
		return -EFAULT;
	k[n] = '\0';
	if (n && k[n - 1] == '\n')	/* echo가 붙이는 끝 줄바꿈 무시 */
		k[--n] = '\0';

	mutex_lock(&mtx);
	nl = strchr(k, '\n');
	if (nl) {
		lcd_line(0, k, nl - k);
		lcd_line(1, nl + 1, strlen(nl + 1));
	} else {
		lcd_line(0, k, n);
	}
	mutex_unlock(&mtx);
	return len;
}

static long lcd_ioctl(struct file *f, unsigned int cmd, unsigned long arg)
{
	switch (cmd) {
	case LCD_CLEAR:
		mutex_lock(&mtx);
		lcd_cmd(0x01);
		memset(shown, ' ', sizeof(shown));
		shown[0][LCD_COLS] = shown[1][LCD_COLS] = '\0';
		mutex_unlock(&mtx);
		return 0;
	default:
		return -ENOTTY;
	}
}

static const struct file_operations bb_fops = {
	.owner		= THIS_MODULE,
	.write		= lcd_write,
	.unlocked_ioctl	= lcd_ioctl,
};

static int __init bb_lcd_init(void)
{
	struct device *dev;
	int i, ret;

	base = ioremap(BB_GPIO_BASE, BB_GPIO_SIZE);
	if (!base)
		return -ENOMEM;

	for (i = 0; i < ARRAY_SIZE(lcd_pins); i++) {
		bb_fsel(base, lcd_pins[i], BB_OUT);
		bb_clr(base, lcd_pins[i]);
	}
	lcd_hw_init();
	lcd_line(0, "BASEBALL GAME", 13);
	lcd_line(1, "PRESS TO START", 14);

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

	pr_info(DEV_NAME ": loaded\n");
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

static void __exit bb_lcd_exit(void)
{
	lcd_cmd(0x01);
	device_destroy(bb_class, devno);
	class_destroy(bb_class);
	cdev_del(&bb_cdev);
	unregister_chrdev_region(devno, 1);
	iounmap(base);
	pr_info(DEV_NAME ": unloaded\n");
}

module_init(bb_lcd_init);
module_exit(bb_lcd_exit);
MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("Baseball game - LCD1602");
