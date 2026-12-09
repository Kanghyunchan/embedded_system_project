#!/bin/sh
# 게임 실행: 프로그램 하나(baseball), 스레드는 코드 안에서 코어에 고정한다.
#   코어 0: 커널 (드라이버 hrtimer, 인터럽트)   ← load.sh가 taskset -c 0 insmod
#   코어 1: 게임 스레드 (상태머신 + 물리 판정 + AI)  ← app/main.c pin_self(1)
#   코어 2: 렌더 스레드 (raylib, HDMI)              ← app/main.c render_thread()
#   코어 3: 기대 타율 스레드                        ← stadium/montecarlo.c
# 예전에는 baseball·stadium 두 프로세스를 taskset으로 따로 띄우고 소켓으로 이었다.
#
#   ./scripts/run.sh          중계 화면과 같이
#   ./scripts/run.sh -n       화면 없이 (LCD·LED만)
#   추가 인자는 그대로 baseball로 (예: -i 3 -v)
# 종료: 화면에서 ESC 또는 Ctrl+C
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
exec "$ROOT/app/baseball" "$@" 2>/tmp/baseball.log
