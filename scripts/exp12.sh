#!/bin/sh
# 실험 1·2 측정 (파이의 ~/bb 에서 실행)                         담당: A
#   사용: ./scripts/exp12.sh c1 1000     → c1.csv, c1_temp.log (~/bb 에 저장)
#   준비: GPIO12 ─저항(1kΩ, 없으면 10kΩ)─ GPIO16 연결
#         ./scripts/unload.sh; TEST_PIN=16 ./scripts/load.sh
#   조건 부하(렌더러, stress-ng)는 다른 터미널에서 먼저 켜 둔다 (docs/experiments.md).
#   한 번 실행으로 실험 1(CSV 1000줄)과 실험 2(마지막 '# tick' 줄)가 같이 재진다.
NAME=${1:?조건 이름 (c1, c2, c3, c4)}
N=${2:-1000}
cd "$(dirname "$0")/.." || exit 1

# 온도·스로틀링을 1초마다 기록 (측정이 끝나면 같이 멈춤)
( while true; do
	echo "$(date +%T) $(vcgencmd measure_temp) $(vcgencmd get_throttled)"
	sleep 1
  done ) > "${NAME}_temp.log" &
LOGPID=$!
trap 'kill $LOGPID 2>/dev/null' EXIT INT TERM

echo "isolated cores: $(cat /sys/devices/system/cpu/isolated)" >&2
# 측정 프로그램은 코어 1에 고정 (조건 ③ 격리 없음에서도 같은 코어)
sudo taskset -c 1 ./test/test_latency "$N" > "${NAME}.csv"

kill $LOGPID 2>/dev/null
echo "저장: ${NAME}.csv ($(($(wc -l < "${NAME}.csv") - 1))줄), ${NAME}_temp.log" >&2
tail -1 "${NAME}.csv" >&2                     # 실험 2 결과 (# tick ...)
echo "최고 온도: $(grep -o "temp=[0-9.]*" "${NAME}_temp.log" | cut -d= -f2 | sort -n | tail -1)'C" >&2
# get_throttled 아래 4비트 = 지금 걸려 있는 제한 (1 전압 부족, 2 클럭 제한, 4 스로틀, 8 온도 소프트 제한)
# 위쪽 비트(0x10000~0x80000)는 '부팅 후 한 번이라도'라 재부팅 전까지 남는다 → 아래 4비트만 센다
echo "지금 스로틀링 중이던 초: $(grep -c "throttled=0x[0-9a-f]*[1-9a-f]$" "${NAME}_temp.log")" >&2
