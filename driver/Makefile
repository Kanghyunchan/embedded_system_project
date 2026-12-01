# 라즈베리파이에서 실행: make
# 필요 패키지: sudo apt install raspberrypi-kernel-headers (또는 linux-headers-$(uname -r))

obj-m := bb_button.o bb_buzzer.o bb_encoder.o bb_led.o bb_lcd.o
ccflags-y := -I$(src)/../include

KDIR ?= /lib/modules/$(shell uname -r)/build

all:
	$(MAKE) -C $(KDIR) M=$(CURDIR) modules

clean:
	$(MAKE) -C $(KDIR) M=$(CURDIR) clean

.PHONY: all clean
