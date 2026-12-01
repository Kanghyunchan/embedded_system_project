# 라즈베리파이에서: make        → ./baseball
# 노트북에서도:     make test   → 진루·점수 규칙 (game.c)
#                   make sim    → 물리 엔진 결과 표 (sim.c)
# 둘 다 하드웨어가 필요 없다.

CC      ?= gcc
CFLAGS  ?= -Wall -Wextra -O2
CFLAGS  += -I../include -I.
LDLIBS  += -lm

OBJS := main.o game.o sim.o hw.o display.o link.o

all: baseball

baseball: $(OBJS)
	$(CC) $(CFLAGS) -o $@ $^ $(LDLIBS)

$(OBJS): game.h sim.h hw.h display.h link.h ../include/bb_ioctl.h ../include/bb_stadium.h

test: test_game
	./test_game

sim: test_sim
	./test_sim

test_game: ../test/test_game.c game.c sim.c game.h sim.h
	$(CC) $(CFLAGS) -o $@ ../test/test_game.c game.c sim.c $(LDLIBS)

test_sim: ../test/test_sim.c game.c sim.c game.h sim.h
	$(CC) $(CFLAGS) -o $@ ../test/test_sim.c game.c sim.c $(LDLIBS)

clean:
	rm -f baseball test_game test_sim *.o

.PHONY: all test sim clean
