/*
 * test_latency.c - 실험 1·2: 부하 속 입력 감지 지연 (커널 vs 응용)   담당: A
 *
 * 준비 (라즈베리파이)
 *   1. GPIO 12(부저) ──1kΩ── GPIO 16 연결
 *   2. ./scripts/unload.sh && TEST_PIN=16 ./scripts/load.sh   (인코더 테스트 모드)
 *   3. taskset -c 1 ./test_latency 1000 > cond3.csv           (baseball과 같은 코어 1)
 *      다른 터미널에서 조건별 부하를 건다 (docs/experiments.md)
 *
 * 한 번 측정 = 부저에 투구 신호 → GPIO 16이 올라감 → 인코더 드라이버가 t1을 찍고 바로 깨움
 *   kernel_us = t1 - t0           (커널이 찍은 시각끼리. 부하와 상관없이 작아야 한다)
 *   user_us   = t_user - t0       (poll()에서 깨어난 순간 응용이 찍은 시각. 부하에 흔들린다)
 * 둘 다 CLOCK_MONOTONIC(= ktime_get_ns)라서 바로 뺄 수 있다.
 *
 * 출력: CSV (i,kernel_us,user_us) + 마지막 줄에 실험 2 통계(# 로 시작)
 */
#include <fcntl.h>
#include <poll.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/ioctl.h>
#include <time.h>
#include <unistd.h>
#include "bb_ioctl.h"

#define INTERVAL_MS	200	/* 투구 신호 80ms + 여유. 1,000회 ≈ 3~4분 */

static uint64_t now_ns(void)
{
	struct timespec ts;

	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (uint64_t)ts.tv_sec * 1000000000ull + (uint64_t)ts.tv_nsec;
}

int main(int argc, char **argv)
{
	int n = argc > 1 ? atoi(argv[1]) : 1000;
	int fb = open(BB_DEV_BUZZER, O_WRONLY);
	int fe = open(BB_DEV_ENCODER, O_RDONLY);

	if (fb < 0 || fe < 0) {
		perror("open /dev/bb_buzzer, /dev/bb_encoder");
		return 1;
	}
	ioctl(fe, ENC_RESET_STATS);
	printf("i,kernel_us,user_us\n");

	for (int i = 0; i < n; i++) {
		/*
		 * TODO(A): 한 번 측정
		 *  1. ioctl(fe, ENC_FLUSH)
		 *  2. 패턴 BB_BUZ_PITCH 1바이트 write(fb, ...)
		 *  3. poll(fe, POLLIN, 500) → 깨어나자마자 t_user = now_ns()   ← 다른 일보다 먼저
		 *     0(타임아웃)이면 배선·test_pin 확인 메시지를 stderr로 내고 continue
		 *  4. read(fe, &struct enc_swing) → t1 = s.t_first_ns
		 *  5. ioctl(fb, BUZ_GET_T0, &t0)
		 *  6. printf("%d,%.1f,%.1f\n", i, (t1 - t0) / 1e3, (t_user - t0) / 1e3)
		 *  7. usleep(INTERVAL_MS * 1000)
		 */
		(void)now_ns;
		break;
	}

	/*
	 * TODO(A): 실험 2 - ioctl(fe, ENC_GET_STATS, &st) 후
	 *  printf("# tick n=%llu min=%.1fus avg=%.1fus max=%.1fus\n", ...)
	 */
	close(fb);
	close(fe);
	return 0;
}
