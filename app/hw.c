/*
 * hw.c - 장치 파일 래퍼                                     담당: A
 */
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

#include "hw.h"

static int fd_button = -1, fd_buzzer = -1, fd_encoder = -1, fd_led = -1, fd_lcd = -1;

static int open_dev(const char *path, int flags)
{
	int fd = open(path, flags);

	if (fd < 0)
		fprintf(stderr, "open %s: %s%s\n", path, strerror(errno),
			errno == EBUSY ? " (다른 프로그램이 열고 있음: test_* 또는 다른 baseball을 끄세요)" : "");
	return fd;
}

int hw_open_all(void)
{
	fd_button = open_dev(BB_DEV_BUTTON, O_RDONLY);
	fd_buzzer = open_dev(BB_DEV_BUZZER, O_WRONLY);
	fd_encoder = open_dev(BB_DEV_ENCODER, O_RDONLY);
	fd_led = open_dev(BB_DEV_LED, O_RDWR);
	fd_lcd = open_dev(BB_DEV_LCD, O_WRONLY);

	if (fd_button < 0 || fd_buzzer < 0 || fd_encoder < 0 || fd_led < 0 || fd_lcd < 0) {
		hw_close_all();
		return -1;
	}
	return 0;
}

void hw_close_all(void)
{
	int *fds[] = { &fd_button, &fd_buzzer, &fd_encoder, &fd_led, &fd_lcd };

	for (size_t i = 0; i < sizeof(fds) / sizeof(fds[0]); i++) {
		if (*fds[i] >= 0)
			close(*fds[i]);
		*fds[i] = -1;
	}
}

int hw_button_read(void)
{
	uint8_t v;

	if (read(fd_button, &v, 1) != 1)
		return -1;
	return v;
}

void hw_button_flush(void)
{
	ioctl(fd_button, BTN_FLUSH);
}

void hw_buzzer_play(int pattern)
{
	uint8_t p = (uint8_t)pattern;

	if (write(fd_buzzer, &p, 1) != 1)
		perror("buzzer write");
}

uint64_t hw_buzzer_t0(void)
{
	uint64_t t = 0;

	if (ioctl(fd_buzzer, BUZ_GET_T0, &t) < 0)
		perror("BUZ_GET_T0");
	return t;
}

void hw_encoder_flush(void)
{
	ioctl(fd_encoder, ENC_FLUSH);
}

int hw_encoder_wait(int timeout_ms, struct enc_swing *out)
{
	struct pollfd p = { .fd = fd_encoder, .events = POLLIN };
	int r = poll(&p, 1, timeout_ms);

	if (r <= 0)
		return r;	/* 0 = 타임아웃 */
	if (read(fd_encoder, out, sizeof(*out)) != (ssize_t)sizeof(*out))
		return -1;
	return 1;
}

void hw_led(uint8_t mask)
{
	if (write(fd_led, &mask, 1) != 1)
		perror("led write");
}

void hw_lcd(const char *line1, const char *line2)
{
	char buf[LCD_COLS * 2 + 2];
	int n;

	if (line2)
		n = snprintf(buf, sizeof(buf), "%.16s\n%.16s", line1 ? line1 : "", line2);
	else
		n = snprintf(buf, sizeof(buf), "%.16s", line1 ? line1 : "");
	if (n > 0 && write(fd_lcd, buf, (size_t)n) < 0)
		perror("lcd write");
}
