# baseball - 게임 본체: 게임 스레드 + 렌더 스레드(stadium/) 한 프로그램
#
# 라즈베리파이에서: make            → ./baseball          (raylib DRM 빌드 필요, docs/rpi-setup.md)
#                   make SCREEN=0   → 화면 없이 LCD·LED만 (raylib 없어도 빌드됨)
# 노트북에서도:     make test       → 진루·점수 규칙 (game.c)
#                   make sim        → 물리 엔진 결과 표 (sim.c)
#                   make ai         → AI 난이도별 타율 표 (ai.c)
# test·sim·ai는 하드웨어도 raylib도 필요 없다.
#
# raylib 위치가 다르면 RAYLIB_DIR=~/raylib/src 처럼 지정한다.

CC       ?= gcc
CFLAGS   ?= -Wall -Wextra -O2
CFLAGS   += -I../include -I.
LDLIBS   += -lm -lpthread
SCREEN   ?= 1
PLATFORM ?= DRM

GAME_SRCS := main.c game.c sim.c ai.c hw.c display.c screen.c
GAME_HDRS := game.h sim.h ai.h hw.h display.h screen.h ../include/bb_ioctl.h

ifeq ($(SCREEN),1)
  ST := ../stadium
  SRCS := $(GAME_SRCS) $(ST)/render.c $(ST)/scene.c $(ST)/field.c $(ST)/camera.c \
          $(ST)/montecarlo.c $(ST)/demo.c
  HDRS := $(GAME_HDRS) $(ST)/stadium.h $(ST)/render.h
  CFLAGS += -I$(ST)
  ifdef RAYLIB_DIR
    CFLAGS += -I$(RAYLIB_DIR)
    RL_LIBS := -L$(RAYLIB_DIR) -lraylib
  else
    CFLAGS += $(shell pkg-config --cflags raylib 2>/dev/null)
    RL_LIBS := $(shell pkg-config --libs raylib 2>/dev/null || echo -lraylib)
  endif
  ifeq ($(PLATFORM),DRM)
    LDLIBS += $(RL_LIBS) -lGLESv2 -lEGL -lgbm -ldrm -ldl
  else
    LDLIBS += $(RL_LIBS) -lGL -ldl -lrt -lX11
  endif
else
  SRCS := $(GAME_SRCS)
  HDRS := $(GAME_HDRS)
  CFLAGS += -DNO_SCREEN
endif

all: baseball

baseball: $(SRCS) $(HDRS)
	$(CC) $(CFLAGS) -o $@ $(SRCS) $(LDLIBS)

test: test_game
	./test_game

sim: test_sim
	./test_sim

ai: test_ai
	./test_ai

test_game: ../test/test_game.c game.c sim.c game.h sim.h
	$(CC) $(CFLAGS) -o $@ ../test/test_game.c game.c sim.c -lm

test_sim: ../test/test_sim.c game.c sim.c game.h sim.h
	$(CC) $(CFLAGS) -o $@ ../test/test_sim.c game.c sim.c -lm

test_ai: ../test/test_ai.c ai.c game.c sim.c ai.h game.h sim.h
	$(CC) $(CFLAGS) -o $@ ../test/test_ai.c ai.c game.c sim.c -lm

clean:
	rm -f baseball test_game test_sim test_ai *.o

.PHONY: all test sim ai clean
