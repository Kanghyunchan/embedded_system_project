#!/bin/sh
# 게임 실행: 코어를 고정해서 두 프로세스를 띄운다.
#   코어 0: 커널 (드라이버 타이머, 인터럽트)   ← load.sh + 부팅 옵션
#   코어 1: baseball (게임 + 물리 판정)
#   코어 2: stadium (렌더러)
#   코어 3: stadium의 기대 타율 스레드        ← montecarlo.c가 직접 고정
# isolcpus=1-3 부팅 옵션을 켰다면 taskset 없이 띄운 프로세스는 전부 코어 0으로 간다.
# 그래서 여기서 반드시 코어를 지정한다.
#
#   ./scripts/run.sh            중계 화면과 같이
#   ./scripts/run.sh --no-screen  화면 없이 (LCD·LED만)
#   추가 인자는 baseball로 넘어간다 (예: -i 3 -v)
ROOT="$(cd "$(dirname "$0")/.." && pwd)"

SCREEN=1
if [ "$1" = "--no-screen" ]; then
	SCREEN=0
	shift
fi

if [ "$SCREEN" = 1 ]; then
	taskset -c 2 "$ROOT/stadium/stadium" 2>/tmp/stadium.log &
	STADIUM_PID=$!
	trap 'kill $STADIUM_PID 2>/dev/null' EXIT INT TERM
	sleep 1		# 소켓이 열릴 때까지. 늦어도 baseball이 투구마다 다시 붙는다
fi

taskset -c 1 "$ROOT/app/baseball" "$@"
