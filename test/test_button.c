/* test_button.c - 누를 때마다 버튼 번호 출력. 통과: 빠르게 20번 눌러 20개, 중복 없음   (A) */
#include <fcntl.h>
#include <stdio.h>
#include <unistd.h>
#include "bb_ioctl.h"

int main(void)
{
	int fd = open(BB_DEV_BUTTON, O_RDONLY);
	unsigned char v;
	int n = 0;

	if (fd < 0) {
		perror(BB_DEV_BUTTON);
		return 1;
	}
	printf("버튼을 누르세요 (Ctrl+C 종료)\n");
	while (read(fd, &v, 1) == 1)
		printf("%3d: %s\n", ++n, v == BB_BTN_CURVE ? "변화구" : "직구");
	close(fd);
	return 0;
}
