# embedded_system_project

커널 디바이스 드라이버로 만든 Raspberry Pi 4B 야구 게임기 (임베디드시스템 기말 프로젝트)

**1인용: 사람 vs AI, 공수 교대.** 초에는 AI가 던지고 사람이 로터리 인코더를 돌려 친다. 말에는 사람이 직구·변화구 버튼으로 던지고 AI가 친다.
투구 후 랜덤 지연 뒤 부저가 울리고, 그 순간이 타이밍의 기준이다. AI 타자도 사람과 같은 입력(타이밍 오차, 스윙 크기)만 만들고 같은 물리 엔진을 거친다.
부저 대비 스윙 오차와 돌린 양으로 **물리 시뮬레이션**이 타구 속도·발사각·방향을 정하고, 궤적과 수비로 홈런·안타·아웃을 판정한다.
경기 상태는 LED·LCD에, 타구는 **HDMI 3D 중계 화면**에 나온다.

**왜 라즈베리파이인가:** 직접 만든 커널 드라이버의 실시간 판정과 GPU 3D 중계 화면·물리 시뮬레이션을 한 보드에서 동시에 돌리면서, 무거운 쪽이 판정 정확도를 해치지 않는다는 것을 실험 숫자로 보여준다 (`docs/experiments.md`).

- 확장 설계 (최신, 용어·원리 탭 포함): <https://claude.ai/artifact/Qc33BcLrWVQojaLbRY9ukp>
- 기본 설계 메모: <https://claude.ai/artifact/7g3yRF8oZQQA4rAJQMnE7x>
- 배선도: <https://claude.ai/artifact/LMJ9s8gLz1fkDdQsUscXH3>

## 구성

```
include/   bb_gpio.h     GPIO 레지스터 헬퍼 (커널 전용)
           bb_pins.h     핀 배치 (BCM)
           bb_ioctl.h    커널·응용 공용 인터페이스 (팀 계약, 바꿀 때 3명 합의)
           bb_compat.h   커널 버전 호환 매크로
driver/    bb_button.c  bb_buzzer.c  bb_encoder.c  bb_led.c  bb_lcd.c
app/       main.c (상태머신, 스레드 구성)  sim.c (물리 엔진)  game.c (카운트·진루·점수)  ai.c (AI 투수·타자)
           hw.c (장치 래퍼)  display.c (LED·LCD)  screen.c (게임 ↔ 렌더 스레드 우편함, A·C 계약)
stadium/   3D 중계 화면 (raylib, baseball 안의 렌더 스레드): render  scene  field  camera  montecarlo  demo
           main·fake: 렌더러 단독 실행(노트북 개발, 실험 4)
test/      드라이버별 단독 테스트, test_latency (실험 1·2), test_game·test_sim·test_ai (노트북)
scripts/   load.sh (코어 0에서 insmod)  run.sh (실행)  unload.sh
docs/      guide-A.md  guide-B.md  guide-C.md  (담당별 구현 가이드)
           rpi-setup.md  experiments.md  pinmap.md  worklog.md
```

## 코어 배치

| 코어 | 무엇 | 고정 방법 |
| --- | --- | --- |
| 0 | 커널: 드라이버 5개의 hrtimer, 장치 인터럽트 | `taskset -c 0 insmod` + 타이머는 init에서만 PINNED로 시작, `irqaffinity=0` |
| 1 | `baseball` 게임 스레드 (상태머신 + 물리 판정 + AI) | `pthread_setaffinity_np` (main.c) |
| 2 | `baseball` 렌더 스레드 (raylib, HDMI) | `pthread_setaffinity_np` (main.c) |
| 3 | 기대 타율 스레드 | `pthread_setaffinity_np` (montecarlo.c) |

프로그램은 `baseball` 하나다. 게임 스레드는 버튼·엔코더 `read()`에서 잠들고, 렌더 스레드는 절대 기다리지 않는다.
둘 사이는 소켓이 아니라 `app/screen.c`의 공유 구조체 + mutex + condvar.

부팅 옵션 `isolcpus=1-3 irqaffinity=0` (`docs/rpi-setup.md`).

## 빌드와 실행

노트북 (하드웨어 없이):

```sh
make -C app test          # 카운트·진루·점수 (B)
make -C app sim           # 물리 엔진 결과 표 (B)
make -C app ai            # AI 난이도별 타율 표 (B)
make -C stadium && ./stadium/stadium --demo     # 3D 화면 (C, raylib 필요)
./stadium/stadium --fake  # sim.c 진짜 타구를 우편함으로 (게임 스레드 흉내)
```

PC에서 크로스 컴파일 → 파이로 (실습과 같은 방식):

```sh
source ~/linux/envsetup
make -C driver && make -C test
scp driver/*.ko test/test_* pi@192.168.200.100:~/bb/
```

라즈베리파이 (처음이면 `docs/rpi-setup.md`):

```sh
./scripts/load.sh
make -C app RAYLIB_DIR=~/raylib/src    # 화면 없이: make -C app SCREEN=0
./scripts/run.sh -v       # -i 3 : 3이닝, -v : 투구마다 로그, -n : 화면 없이
./scripts/unload.sh
```

시작 화면에서 버튼1 = EASY, 버튼2 = HARD. 종료는 화면에서 ESC 또는 Ctrl+C.

## 핀 배치 (BCM)

| 부품 | 신호 | GPIO | 비고 |
| --- | --- | --- | --- |
| 버튼 | 직구 / 변화구 | 19 / 26 | 외부 10kΩ 풀업(3V3), 누르면 LOW |
| 액티브 부저 | + | 12 | − → GND (부저 단품이면 트랜지스터로 구동) |
| 로터리 인코더 | CLK / DT | 4 / 13 | + → 3V3 (5V 금지), SW 비움 |
| 74HC595 → LED 8개 | DS / SH_CP / ST_CP | 17 / 5 / 6 | VCC·MR → 3V3, GND·OE → GND, 각 LED 220Ω |
| LCD1602 (4비트) | RS / E | 27 / 22 | VDD 5V, RW → GND, V0 → 가변저항 |
| LCD1602 (4비트) | D4 / D5 / D6 / D7 | 25 / 24 / 23 / 18 | D0~D3 비움 |
| 실험 1 루프백 | 입력 | 16 | GPIO 12 ─1kΩ─ GPIO 16 (실험 때만) |

LED 비트: Q0·Q1 스트라이크, Q2·Q3 아웃, Q4·Q5·Q6 1·2·3루, Q7 구종 공개.

## 실험 결과

방법·원본 데이터·해석 전체는 `docs/experiments.md`.

**실험 1·2: 입력 감지 지연과 샘플링 주기** (12/10, 조건마다 1000회, 모든 조건 스로틀링 0초)

| 조건 | 커널 판정 시각 `kernel_us` 최대 | 응용이 깨어난 시각 `user_us` 최대 | 0.5ms 타이머 평균 주기 |
| --- | --- | --- | --- |
| ① 게임만 | 462µs | 489µs | 500.0µs |
| ② + 3D 화면 | 381µs | 391µs | 500.0µs |
| ③ 전 코어 부하 (격리 없음) | 459µs | 614µs | 500.0µs |
| ④ 응용 코어 부하 | 475µs | **4,358µs** | 500.0µs |

- 커널이 찍은 판정 시각은 화면·CPU 부하와 상관없이 늘 폴링 주기(0.5ms) 안이고, 타이머 주기도 500.0µs를 지킨다.
- 응용이 깨어난 시각은 부하가 있으면 ms 단위로 튄다 → **판정 시각을 커널에서 찍는 이유.**

| 커널 시각 (`kernel_us`) | 응용 시각 (`user_us`, 로그 눈금) |
| --- | --- |
| ![kernel_us](docs/img/exp1_kernel.png) | ![user_us](docs/img/exp1_user.png) |

**실험 3: 화면 성능** (12/14, 실제 게임 EASY 1이닝, 구장 디테일 전부 켬)

| 조건 | fps 60 유지 | 한 프레임 그리는 시간 (평균 / 최대) | 최고 온도 |
| --- | --- | --- | --- |
| ① 게임만 | 전 구간 | 약 4.0ms / 5.27ms | 41℃ |
| ③ 4코어 전부 부하 (`stress-ng --cpu 4`) | 136초 중 135초 | 약 4.0ms / 4.13ms | 54℃ |

- 16.7ms(60fps) 중 그리는 데 쓰는 CPU 시간은 약 4ms라, 코어 4개를 다 채워도 60fps를 유지한다.
- 구장 디테일을 처음 넣었을 때는 20fps까지 떨어졌다. raylib 배치 한도(GLES2 정점 8192개)를 넘은 게 원인이라 사람·공을 GPU 모델로 바꿔 해결했다 (`docs/worklog.md` 12/14).

**실험 4: 병렬 시뮬레이션** (12/10, `./stadium/stadium --bench`)

| 스레드 (코어) | 초당 시뮬레이션 | 가속비 |
| --- | --- | --- |
| 1 (코어 1) | 17,752 | 1.00 |
| 2 (코어 1~2) | 36,338 | 2.05 |
| 3 (코어 1~3) | 54,360 | 3.06 |

- 스레드끼리 공유하는 상태가 없어서 코어 수만큼 거의 그대로 빨라진다.
- 게임 중에는 기대 타율 스레드 1개만 코어 3에서 돌린다. 1만 번에 약 0.56초라 타구가 끝나기 전에 결과가 나온다.

## 담당

| 담당 | 이름 | 드라이버 | 확장에서 맡는 것 | 가이드 |
| --- | --- | --- | --- | --- |
| A | 이  준 | bb_button, bb_buzzer | 통합(main.c, 스레드 구성), 우편함(screen.c), 실험 1·2 | `docs/guide-A.md` |
| B | 최한음 | bb_encoder | 물리 엔진(sim.c), 게임 규칙(game.c), AI(ai.c), 인코더 실험 모드 | `docs/guide-B.md` |
| C | 강현찬 | bb_led, bb_lcd | LED·LCD 출력, 3D 중계 화면(stadium/), 실험 3·4 | `docs/guide-C.md` |


## 구현 원칙

- GPIO는 BCM2711 레지스터(GPFSEL·GPSET·GPCLR·GPLEV)를 ioremap으로 직접 제어한다. gpiod·WiringPi, 커널 기존 GPIO/SPI/I2C 드라이버는 쓰지 않는다.
- 장치는 한 번에 한 프로그램만 연다 (실습 7주차 방식: `atomic_cmpxchg`로 단독 열기, 이미 열려 있으면 `-EBUSY`).
- 판정 시각 t0(부저)·t1(인코더)은 둘 다 커널에서 `ktime_get_ns()`로 찍는다.
- 드라이버 타이머는 **init에서 한 번만** `HRTIMER_MODE_REL_PINNED`로 시작한다. read/write/ioctl에서 다시 걸지 않는다 (호출한 코어로 옮겨 가므로).
- 물리 계산은 `app/sim.c` 한 곳에서만. 렌더러는 받은 궤적을 재생만 한다.
- 화면은 선택이다. 렌더 스레드가 없으면(`-n`, `SCREEN=0`) 게임은 LED·LCD로 똑같이 돈다.
- AI는 반칙하지 않는다. 사람이 고른 구종을 모르고, 사람과 같은 입력을 만들어 같은 `judge()`를 거친다.

## 협업 규칙

- `main`에 직접 push하지 않는다. 브랜치(`feat/bb-button`, `fix/lcd-init` …) → PR → **다른 팀원 1명 리뷰** 후 merge.
- PR 리뷰 = 3차 면담 대비. 리뷰어는 "이 코드를 면담에서 설명할 수 있는가"를 기준으로 본다.
- 막힌 문제는 Issue(작업 일지 템플릿)로 남긴다 → 제출용 `docs/worklog.md`로 옮긴다.
- `include/bb_ioctl.h`, `include/bb_pins.h`는 3명, `app/screen.h`는 A·C가 같이 확인한다.

## 일정

| 날짜 | 목표 |
| --- | --- |
| 12/2 (수) ~ 12/5 (토) | 각자 드라이버. B는 노트북에서 sim.c, C는 노트북에서 3D 구장 |
| 12/6 (일) 팀 작업일 1 | 회로 합치기, 드라이버 동시 로드, 파이에서 raylib DRM 확인, 발열 측정 |
| 12/8 (화) 2차 면담 | 드라이버 단독 동작 + 물리 엔진 결과 표 + 3D 구장 화면 |
| 12/9 (수) | 2차 면담 결정: 2인 대전·소켓 → **1인 AI 대전 + 한 프로그램(스레드)** 으로 변경 |
| 12/9 (수) ~ 12/11 (금) | AI 밸런스(B), 스레드 통합 파이 확인(A), 공 추적 카메라·기대 타율(C), 실험 도구 |
| 12/12 (토) 팀 작업일 2 | 전체 통합, 1이닝 완주, 실험 1~4 측정 |
| 12/13 (일) | 코드 리뷰 데이, README·작업 일지에 실험 그래프 |
| 12/14 (월) | 제출 |
| 12/15 (화) 3차 면담 | 시연: AI 대전 + 중계 화면 + 부하 속 판정 정확도 그래프 |
