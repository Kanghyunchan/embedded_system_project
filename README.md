# embedded_system_project

커널 디바이스 드라이버로 만든 Raspberry Pi 4B 야구 게임기 (임베디드시스템 기말 프로젝트)

투수가 직구·변화구 버튼으로 공을 던지면 랜덤 지연 뒤 부저가 울리고, 타자가 로터리 인코더를 돌려 친다.
부저 대비 스윙 오차와 돌린 양(컨택/풀스윙)으로 홈런·장타·안타·아웃을 판정하는 2인 대전 게임기다.

- 설계 문서: <https://claude.ai/artifact/7g3yRF8oZQQA4rAJQMnE7x>
- 배선도: <https://claude.ai/artifact/LMJ9s8gLz1fkDdQsUscXH3>

## 구성

```
include/   bb_gpio.h    GPIO 레지스터 헬퍼 (커널 전용)
           bb_pins.h    핀 배치 (BCM)
           bb_ioctl.h   커널·응용 공용 인터페이스 (팀 계약, 바꿀 때 3명 합의)
           bb_compat.h  커널 버전 호환 매크로
driver/    bb_button.c  bb_buzzer.c  bb_encoder.c  bb_led.c  bb_lcd.c
app/       main.c (상태머신)  game.c (판정·진루·점수)  hw.c (장치 래퍼)  display.c (화면)
test/      드라이버별 단독 테스트, test_game.c (노트북에서도 실행)
scripts/   load.sh / unload.sh
docs/      pinmap.md, worklog.md (작업 일지)
```

## 빌드와 실행 (라즈베리파이)

```sh
sudo apt install raspberrypi-kernel-headers build-essential   # 처음 한 번

make -C driver          # 커널 모듈 5개
./scripts/load.sh       # 하나씩 insmod, /dev/bb_* 권한 설정
make -C test            # 단독 테스트 프로그램
make -C app             # 응용 프로그램

./app/baseball -v       # -i 3 : 3이닝, -v : 투구마다 t0·t1·오차 로그
./scripts/unload.sh
```

게임 규칙만 테스트할 때는 노트북에서 `make -C app test`.

## 핀 배치 (BCM)

| 부품 | 신호 | GPIO | 비고 |
| --- | --- | --- | --- |
| 버튼 | 직구 / 변화구 | 19 / 26 | 외부 10kΩ 풀업(3V3), 누르면 LOW |
| 액티브 부저 | + | 12 | − → GND |
| 로터리 인코더 | CLK / DT | 20 / 21 | + → 3V3 (5V 금지), SW 비움 |
| 74HC595 → LED 8개 | DS / SH_CP / ST_CP | 17 / 5 / 6 | VCC·MR → 3V3, GND·OE → GND, 각 LED 220Ω |
| LCD1602 (4비트) | RS / E | 27 / 22 | VDD 5V, RW → GND, V0 → 가변저항 |
| LCD1602 (4비트) | D4 / D5 / D6 / D7 | 25 / 24 / 23 / 18 | D0~D3 비움 |

LED 비트: Q0·Q1 스트라이크, Q2·Q3 아웃, Q4·Q5·Q6 1·2·3루, Q7 구종 공개.

## 담당

| 담당 | 이름 | 드라이버 | 추가로 맡는 것 |
| --- | --- | --- | --- |
| A | | bb_button, bb_buzzer | 부저 패턴, t0 기록 |
| B | | bb_encoder | game.c (판정표·진루·점수) |
| C | 강현찬 | bb_led, bb_lcd | 응용 상태머신·화면·통합 |

코드 안의 `TODO(A)`, `TODO(B)`, `TODO(C)`가 각자 구현할 부분이다.

## 구현 원칙

- GPIO는 BCM2711 레지스터(GPFSEL·GPSET·GPCLR·GPLEV)를 ioremap으로 직접 제어한다. gpiod·WiringPi, 커널 기존 GPIO/SPI/I2C 드라이버는 쓰지 않는다.
- 판정 시각 t0(부저)·t1(인코더)은 둘 다 커널에서 `ktime_get_ns()`로 찍는다.
- 입력은 hrtimer 폴링(버튼 1ms, 인코더 0.5ms), 스윙 타임아웃은 인코더 드라이버의 `poll()`.

## 협업 규칙

- `main`에 직접 push하지 않는다. 브랜치(`feat/bb-button`, `fix/lcd-init` …) → PR → **다른 팀원 1명 리뷰** 후 merge.
- PR 리뷰 = 3차 면담 대비. 리뷰어는 "이 코드를 면담에서 설명할 수 있는가"를 기준으로 본다.
- 막힌 문제는 Issue(작업 일지 템플릿)로 남긴다 → 제출용 `docs/worklog.md`로 옮긴다.
- `include/bb_ioctl.h`, `include/bb_pins.h`를 바꾸는 PR은 3명 모두 확인한다.

## 일정

| 주차 | 목표 |
| --- | --- |
| 13주차 | 설계 확정, 저장소 세팅, 각자 드라이버 착수 (1차 면담) |
| 14주차 | 드라이버 단독 동작 + 설명 (2차 면담) |
| 15주차 | 통합·1이닝 완주, README·작업 일지 제출, 시연 (3차 면담) |
