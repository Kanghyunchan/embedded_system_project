# 커널 모듈 5개 - PC(우분투)에서 크로스 컴파일 (실습 7주차 Makefile 형식)
#
#   source ~/linux/envsetup      (ARCH=arm64, CROSS_COMPILE=aarch64-linux-gnu-)
#   make
#   scp *.ko pi@192.168.200.100:~/bb/
#
# KDIR = 파이에 올린 커널을 빌드한 소스 트리. 각자 경로가 다르면 make KDIR=... 로 덮어쓴다.
# envsetup을 안 했어도 아래 기본값으로 arm64 크로스 빌드가 된다
# (예전 기본값 /lib/modules/$(uname -r)/build는 PC의 x86 헤더라서 "Invalid module format"이 났다).

ARCH          ?= arm64
CROSS_COMPILE ?= aarch64-linux-gnu-
export ARCH CROSS_COMPILE

CC   := $(CROSS_COMPILE)gcc
LD   := $(CROSS_COMPILE)ld
KDIR ?= $(HOME)/linux
PWD  := $(CURDIR)

obj-m := bb_button.o bb_buzzer.o bb_encoder.o bb_led.o bb_lcd.o
ccflags-y := -I$(src)/../include

all:
	$(MAKE) -C $(KDIR) M=$(PWD) modules

clean:
	$(MAKE) -C $(KDIR) M=$(PWD) clean

.PHONY: all clean
