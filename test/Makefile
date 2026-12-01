# 드라이버 단독 테스트 프로그램 (라즈베리파이에서 실행)
#   make            → 전부 빌드
#   sudo ./test_led → 하나씩 실행
# test_game은 app/에서 make test로 실행한다.

CC      ?= gcc
CFLAGS  ?= -Wall -Wextra -O2
CFLAGS  += -I../include

TESTS := test_button test_buzzer test_encoder test_led test_lcd

all: $(TESTS)

%: %.c
	$(CC) $(CFLAGS) -o $@ $<

clean:
	rm -f $(TESTS)

.PHONY: all clean
