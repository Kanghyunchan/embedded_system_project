/* test_buzzer.c - 패턴 0~5를 1초 간격으로 재생하고 t0 출력. 통과: 6개가 귀로 구분됨   (A) */
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <sys/ioctl.h>
#include <unistd.h>
#include "bb_ioctl.h"

int main(void)
{
	int fd = open(BB_DEV_BUZZER, O_WRONLY);

	if (fd < 0) {
		perror(BB_DEV_BUZZER);
		return 1;
	}
	for (int i = 0; i < BB_BUZ_NPAT; i++) {
		unsigned char p = (unsigned char)i;
		uint64_t t0 = 0;

		if (write(fd, &p, 1) != 1)
			perror("write");
		ioctl(fd, BUZ_GET_T0, &t0);
		printf("pattern %d  t0=%llu\n", i, (unsigned long long)t0);
		sleep(1);
	}
	close(fd);
	return 0;
}
