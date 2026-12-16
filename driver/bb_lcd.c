// SPDX-License-Identifier: GPL-2.0
/*
 * bb_lcd.c - LCD1602 (HD44780, 4비트 모드)                 담당: C
 *
 * /dev/bb_lcd
 *   write() : "1줄\n2줄" (각 최대 16자). \n이 없으면 1줄만 바꾼다
 *   ioctl() : LCD_CLEAR
 *
 * 명령마다 기다려야 하므로 프로세스 문맥(init, write)에서만 쓴다.
 */
#include <linux/module.h>
#include <linux/atomic.h>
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
#define WBUF		128	/* 전체를 받은 뒤 줄마다 16자로 자른다 */

static void __iomem *base;
static dev_t devno;
static struct cdev bb_cdev;
static struct class *bb_class;

static DEFINE_MUTEX(mtx);
static char shown[2][LCD_COLS + 1];	/* 지금 화면에 있는 내용 (같은 줄은 다시 안 씀) */

static const int lcd_pins[] = {
	PIN_LCD_RS, PIN_LCD_E, PIN_LCD_D4, PIN_LCD_D5, PIN_LCD_D6, PIN_LCD_D7,
};

/*
 * D4~D7에 4비트를 놓고 E 펄스 (LCD는 E 하강 엣지에서 읽는다).
 * RW가 GND라 busy 플래그를 못 읽으므로 실행 시간(37us)보다 넉넉히 50us 기다린다.
 */
static void lcd_nibble(u8 v)
{
	bb_write(base, PIN_LCD_D4, v & 1);
	bb_write(base, PIN_LCD_D5, (v >> 1) & 1);
	bb_write(base, PIN_LCD_D6, (v >> 2) & 1);
	bb_write(base, PIN_LCD_D7, (v >> 3) & 1);
	udelay(1);				/* 데이터 안정 */
	bb_set(base, PIN_LCD_E);
	udelay(1);				/* E 펄스 폭 최소 450ns */
	bb_clr(base, PIN_LCD_E);
	udelay(50);				/* 명령 실행 37us + 여유 */
}

/* 4비트 모드: 한 바이트를 상위 니블 → 하위 니블 순서로 두 번 보낸다 */
static void lcd_byte(u8 b, int rs)
{
	bb_write(base, PIN_LCD_RS, rs);		/* RS 0 = 명령, 1 = 글자 */
	lcd_nibble(b >> 4);
	lcd_nibble(b & 0x0F);
}

static void lcd_cmd(u8 c)
{
	lcd_byte(c, 0);
	if (c == 0x01 || c == 0x02)		/* 지우기·홈은 1.52ms 걸린다 */
		msleep(2);
}

static void lcd_data(u8 ch)
{
	lcd_byte(ch, 1);
}

/*
 * 4비트 초기화 (데이터시트 Initializing by Instruction)
 * 전원 직후 모드를 모르니 0x3을 세 번 보내 8비트로 맞추고 0x2로 4비트 전환.
 * 이 네 번은 니블 하나씩만 보낸다.
 */
static void lcd_hw_init(void)
{
	bb_clr(base, PIN_LCD_RS);
	bb_clr(base, PIN_LCD_E);
	msleep(50);			/* 전원 안정 (VDD 4.5V 도달 후 40ms 이상) */

	lcd_nibble(0x3);
	msleep(5);			/* 4.1ms 이상 */
	lcd_nibble(0x3);
	udelay(150);			/* 100us 이상 */
	lcd_nibble(0x3);
	lcd_nibble(0x2);		/* 여기부터 4비트 모드 */

	lcd_cmd(0x28);			/* 기능 설정: 4비트, 2줄, 5x8 글꼴 */
	lcd_cmd(0x08);			/* 화면 끄기 */
	lcd_cmd(0x01);			/* 지우기 (2ms 대기 포함) */
	lcd_cmd(0x06);			/* 입력 모드: 글자를 쓰면 커서가 오른쪽으로 */
	lcd_cmd(0x0C);			/* 화면 켜기, 커서·깜빡임 없음 */

	memset(shown, ' ', sizeof(shown));	/* 지운 화면 = 공백 16칸 두 줄 */
	shown[0][LCD_COLS] = shown[1][LCD_COLS] = '\0';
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

/*
 * 단독 열기: 한 번에 한 프로그램만 연다 (이미 열려 있으면 -EBUSY).
 * 확인과 변경을 atomic_cmpxchg 한 번에 해서 동시에 열어도 둘 다 통과하지 못한다.
 */
enum {
	CDEV_NOT_USED = 0,
	CDEV_EXCLUSIVE_OPEN = 1,
};

static atomic_t already_open = ATOMIC_INIT(CDEV_NOT_USED);

static int lcd_open(struct inode *inode, struct file *file)
{
	if (atomic_cmpxchg(&already_open, CDEV_NOT_USED, CDEV_EXCLUSIVE_OPEN))
		return -EBUSY;
	/* 열려 있는 동안 rmmod 방지 */
	try_module_get(THIS_MODULE);
	return 0;
}

static int lcd_release(struct inode *inode, struct file *file)
{
	atomic_set(&already_open, CDEV_NOT_USED);
	module_put(THIS_MODULE);
	return 0;
}

static const struct file_operations bb_fops = {
	.owner		= THIS_MODULE,
	.open		= lcd_open,
	.release	= lcd_release,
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
