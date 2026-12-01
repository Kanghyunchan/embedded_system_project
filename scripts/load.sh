#!/bin/sh
# 드라이버 5개를 하나씩, 코어 0에서 올린다.
#  - 동시에 올리지 않는다: GPFSEL·풀업 레지스터의 읽고-고치고-쓰기가 겹치지 않게.
#  - taskset -c 0: 각 드라이버가 init에서 PINNED 모드로 시작한 hrtimer가 코어 0에 붙는다.
#    (판정 시각을 찍는 타이머 콜백이 게임·렌더러 코어와 섞이지 않게)
#  - 실험 1: TEST_PIN=16 ./scripts/load.sh → 인코더를 테스트 모드로 (GPIO 12 ─1kΩ─ GPIO 16)
set -e
cd "$(dirname "$0")/../driver"

for m in bb_led bb_lcd bb_buzzer bb_button bb_encoder; do
	args=""
	if [ "$m" = bb_encoder ] && [ -n "$TEST_PIN" ]; then
		args="test_pin=$TEST_PIN"
	fi
	echo "insmod $m $args (core 0)"
	sudo taskset -c 0 insmod "$m.ko" $args
done

sudo chmod 666 /dev/bb_*
ls -l /dev/bb_*
