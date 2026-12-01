/* test_led.c - 비트를 하나씩 옮기며 켜기. 통과: LED 순서가 비트표와 일치   (C) */
#include <fcntl.h>
#include <stdio.h>
#include <unistd.h>
#include "bb_ioctl.h"

static const char *name[8] = { "S1", "S2", "O1", "O2", "1루", "2루", "3루", "구종" };

int main(void)
{
	int fd = open(BB_DEV_LED, O_WRONLY);

	if (fd < 0) {
		perror(BB_DEV_LED);
		return 1;
	}
	for (int i = 0; i < 8; i++) {
		unsigned char m = (unsigned char)(1u << i);

		printf("bit %d (%s)\n", i, name[i]);
		if (write(fd, &m, 1) != 1)
			perror("write");
		usleep(500 * 1000);
	}
	unsigned char all = 0xFF, off = 0;

	printf("all on\n");
	if (write(fd, &all, 1) != 1)
		perror("write");
	sleep(1);
	if (write(fd, &off, 1) != 1)
		perror("write");
	close(fd);
	return 0;
}
