#!/bin/sh
# 올라가 있는 드라이버만 내린다.
for m in bb_encoder bb_button bb_buzzer bb_lcd bb_led; do
	if lsmod | grep -q "^$m "; then
		echo "rmmod $m"
		sudo rmmod "$m"
	fi
done
