/* test_encoder.c - 스윙마다 t_first·clicks·dir 출력. 통과: 한 칸 돌리면 clicks 1, 반대로 돌리면 dir 반전   (B) */
#include <fcntl.h>
#include <poll.h>
#include <stdio.h>
#include <unistd.h>
#include "bb_ioctl.h"

int main(void)
{
	int fd = open(BB_DEV_ENCODER, O_RDONLY);
	struct enc_swing s;

	if (fd < 0) {
		perror(BB_DEV_ENCODER);
		return 1;
	}
	printf("인코더를 돌리세요 (3초 동안 없으면 timeout 출력, Ctrl+C 종료)\n");
	for (;;) {
		struct pollfd p = { .fd = fd, .events = POLLIN };
		int r = poll(&p, 1, 3000);

		if (r < 0)
			break;
		if (r == 0) {
			printf("timeout\n");
			continue;
		}
		if (read(fd, &s, sizeof(s)) != sizeof(s))
			break;
		printf("t_first=%llu clicks=%u dir=%+d\n",
		       (unsigned long long)s.t_first_ns, s.clicks, s.dir);
	}
	close(fd);
	return 0;
}
