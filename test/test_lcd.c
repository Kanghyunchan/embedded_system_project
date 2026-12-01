/* test_lcd.c - 두 줄 쓰기, 17자 이상, \n 없는 입력. 통과: 잘림·공백 채움이 설계대로   (C) */
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>
#include "bb_ioctl.h"

static void show(int fd, const char *s)
{
	printf("write: \"%s\"\n", s);
	if (write(fd, s, strlen(s)) < 0)
		perror("write");
	sleep(2);
}

int main(void)
{
	int fd = open(BB_DEV_LCD, O_WRONLY);

	if (fd < 0) {
		perror(BB_DEV_LCD);
		return 1;
	}
	show(fd, "1T A 1 : H 0\n2B HIT  -0.03s");
	show(fd, "0123456789ABCDEFGHIJ\nline 2 is cut at 16");
	show(fd, "only line 1");
	ioctl(fd, LCD_CLEAR);
	close(fd);
	return 0;
}
