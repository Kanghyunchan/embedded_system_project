# 라즈베리파이에서: make        → ./baseball
# 노트북에서도:     make test   → game.c 규칙 테스트 (하드웨어 불필요)

CC      ?= gcc
CFLAGS  ?= -Wall -Wextra -O2
CFLAGS  += -I../include

OBJS := main.o game.o hw.o display.o

all: baseball

baseball: $(OBJS)
	$(CC) $(CFLAGS) -o $@ $^

test: test_game
	./test_game

test_game: ../test/test_game.c game.c game.h
	$(CC) $(CFLAGS) -I. -o $@ ../test/test_game.c game.c

clean:
	rm -f baseball test_game *.o

.PHONY: all test clean
