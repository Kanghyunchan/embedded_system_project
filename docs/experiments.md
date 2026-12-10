# 근거 실험 (라즈베리파이가 필요한 이유를 숫자로)

이 프로젝트의 주장: **직접 만든 커널 드라이버의 실시간 판정과 GPU 3D 중계·물리 시뮬레이션을 한 보드에서 동시에 돌리면서, 무거운 쪽이 판정 정확도를 해치지 않는다.**

| 실험 | 담당 | 도구 | 증명하는 것 |
| --- | --- | --- | --- |
| 1. 입력 감지 지연 | A | `test/test_latency` | 판정 시각을 커널에서 찍어야 하는 이유, 코어 분리의 효과 |
| 2. 샘플링 주기 | A (인코더 통계는 B) | `test_latency` 마지막 줄 | 0.5ms 폴링이 부하 속에서도 유지됨 |
| 3. 화면 성능 | C | 렌더 스레드 stderr (fps, worst_frame) | 3D 720p 60fps 유지 |
| 4. 병렬 시뮬레이션 | C | `stadium --bench` | 멀티코어 가속비 |

모든 측정에서 `vcgencmd measure_temp`, `vcgencmd get_throttled`를 같이 기록한다.

## 실험 1·2: 입력 감지 지연

배선: GPIO 12(부저) ──**1kΩ**── GPIO 16. 저항은 설정 실수로 두 핀이 다 출력이 돼도 전류를 약 3.3mA로 막는다.

```sh
./scripts/unload.sh && TEST_PIN=16 ./scripts/load.sh
make -C test test_latency
```

| 조건 | 부팅 옵션 | 부하 (다른 터미널) | 측정 |
| --- | --- | --- | --- |
| ① 게임만 | 격리 | 없음 | `taskset -c 1 ./test/test_latency 1000 > c1.csv` |
| ② + 화면 | 격리 | `taskset -c 2 ./stadium/stadium --demo` (렌더러 단독 빌드, rpi-setup 5절) | `... > c2.csv` |
| ③ 전 코어 부하 | **격리 없음** | `stress-ng --cpu 4` | `... > c3.csv` |
| ④ 응용 코어 부하 | 격리 | `taskset -c 1-3 stress-ng --cpu 3` | `... > c4.csv` |

- **부하 코어를 반드시 지정한다.** 격리를 켠 채 `stress-ng`를 그냥 돌리면 부하가 전부 코어 0으로 몰려 응용 코어가 한가해지고, 실험이 아무것도 보여주지 못한다.
- 기대 결과: ③에서 `user_us`만 크게 흔들리고 `kernel_us`는 그대로. ③ vs ④에서 코어 분리가 `user_us`의 흔들림도 줄인다.
- 그래프: 조건별 `kernel_us`, `user_us` 분포(상자 그림 또는 히스토그램) 두 장.

## 실험 3: 화면 성능

```sh
./scripts/run.sh -v          # 게임과 같이 돌리면서 → /tmp/baseball.log
```

1초마다 `fps=60 worst_frame=16.7ms draw_avg=1.84ms draw_max=3.10ms` 형식으로 남는다. 조건 ①~④에서 각각 1분.

- `worst_frame`: 프레임 간격의 최댓값. 모니터 주기(16.7ms) 대기가 포함돼 60fps면 늘 16.7ms 근처다.
- `draw_avg` / `draw_max`: 한 프레임의 일(우편함 확인 + 그리기 명령)에 든 시간, 모니터 대기 제외. **16.7ms에서 이 값을 뺀 것이 여유**다. 디테일을 늘리기 전후로 비교한다.
- 한계: CPU가 그리기 명령을 만드는 시간이다. GPU가 실제로 그리는 시간은 비동기라 잡히지 않는다(GPU가 밀리면 fps가 떨어지는 것으로 보인다).

## 실험 4: 병렬 시뮬레이션

```sh
./stadium/stadium --bench    # 게임과 동시에 돌리지 않는다
```

스레드 1·2·3개(코어 1~3)에서 초당 시뮬레이션 횟수와 가속비. `sim_swing()`의 난수 상태가 전역이라 스레드 안전하지 않다. 측정 전에 B와 같이 고친다(montecarlo.c 머리 주석).
