# stadium - HDMI 중계 화면 (raylib)                           담당: C
#
# 노트북 (raylib을 패키지로 설치: Ubuntu는 소스 빌드, macOS는 brew install raylib)
#   make                → ./stadium --demo
#   make fake           → ./fake_game (stadium에 진짜 타구 보내기, A·B 코드 필요)
# 라즈베리파이 (raylib을 DRM 모드로 소스 빌드, docs/rpi-setup.md)
#   make PLATFORM=DRM   → taskset -c 2 ./stadium
#
# raylib 위치가 다르면 RAYLIB_DIR=~/raylib/src 처럼 지정한다.

CC       ?= gcc
CFLAGS   ?= -Wall -Wextra -O2
CFLAGS   += -I../include -I../app
PLATFORM ?= DESKTOP

SRCS := main.c scene.c net.c field.c camera.c montecarlo.c demo.c ../app/sim.c

ifdef RAYLIB_DIR
  CFLAGS += -I$(RAYLIB_DIR)
  RL_LIBS := -L$(RAYLIB_DIR) -lraylib
else
  CFLAGS += $(shell pkg-config --cflags raylib 2>/dev/null)
  RL_LIBS := $(shell pkg-config --libs raylib 2>/dev/null || echo -lraylib)
endif

ifeq ($(PLATFORM),DRM)
  LDLIBS := $(RL_LIBS) -lGLESv2 -lEGL -lgbm -ldrm -lpthread -lm -ldl
else
  LDLIBS := $(RL_LIBS) -lGL -lpthread -lm -ldl -lrt -lX11
endif

all: stadium

stadium: $(SRCS) stadium.h ../include/bb_stadium.h ../app/sim.h
	$(CC) $(CFLAGS) -o $@ $(SRCS) $(LDLIBS)

fake: fake_game

fake_game: fake_game.c ../app/link.c ../app/sim.c ../app/link.h ../include/bb_stadium.h
	$(CC) $(CFLAGS) -o $@ fake_game.c ../app/link.c ../app/sim.c -lm

clean:
	rm -f stadium fake_game

.PHONY: all fake clean
