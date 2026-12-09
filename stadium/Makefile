# stadium - 렌더러 단독 실행 (노트북 개발·실험 4)              담당: C
#
# 게임에서는 렌더러가 baseball 안의 스레드로 돈다 (app/Makefile이 이 폴더 소스를 같이 빌드).
# 여기는 드라이버 없이 화면만 만들 때 쓴다.
#
# 노트북 (raylib을 패키지로 설치: Ubuntu는 소스 빌드, macOS는 brew install raylib)
#   make      → ./stadium --demo   (가짜 포물선)
#               ./stadium --fake   (sim.c 진짜 타구를 우편함으로)
# 라즈베리파이
#   make PLATFORM=DRM  → ./stadium --bench  (실험 4)
#
# raylib 위치가 다르면 RAYLIB_DIR=~/raylib/src 처럼 지정한다.

CC       ?= gcc
CFLAGS   ?= -Wall -Wextra -O2
CFLAGS   += -I../include -I../app -I.
PLATFORM ?= DESKTOP

SRCS := main.c render.c scene.c field.c camera.c montecarlo.c demo.c fake.c \
        ../app/sim.c ../app/screen.c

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

stadium: $(SRCS) stadium.h render.h ../app/screen.h ../app/sim.h
	$(CC) $(CFLAGS) -o $@ $(SRCS) $(LDLIBS)

clean:
	rm -f stadium

.PHONY: all clean
