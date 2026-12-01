#!/bin/sh
# 드라이버 5개를 하나씩 올린다. GPFSEL·풀업 레지스터의 읽고-고치고-쓰기가
# 겹치지 않도록 동시에 올리지 않는다. 하나라도 실패하면 멈춘다.
set -e
cd "$(dirname "$0")/../driver"

for m in bb_led bb_lcd bb_buzzer bb_button bb_encoder; do
	echo "insmod $m"
	sudo insmod "$m.ko"
done

sudo chmod 666 /dev/bb_*
ls -l /dev/bb_*
