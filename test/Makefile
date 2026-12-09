# 드라이버 단독 테스트 프로그램 (실습 Makefile 형식: 크로스 컴파일 + 정적 링크)
#   PC:  source ~/linux/envsetup && make   → scp test_* pi@192.168.200.100:~/bb/
#   파이: make                             → CROSS_COMPILE이 비어 있으면 그냥 gcc
#   sudo ./test_led → 하나씩 실행
# -static: 파이의 C 라이브러리 버전과 상관없이 돈다.
# test_game, test_sim, test_ai는 app/에서 make test, make sim, make ai로 실행한다 (노트북 가능).

CC      := $(CROSS_COMPILE)gcc
CFLAGS  := -Wall -Wextra -O2 -I../include
LDFLAGS := -static

TESTS := test_button test_buzzer test_encoder test_led test_lcd test_latency

all: $(TESTS)

%: %.c
	$(CC) $(CFLAGS) -o $@ $< $(LDFLAGS)

clean:
	rm -f $(TESTS)

.PHONY: all clean
