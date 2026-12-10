# 구현 가이드: C (LED·LCD·화면 출력·3D 중계 화면·실험 3·4)

> 한 줄 역할: **경기 상태는 LED·LCD로 즉시, 타구는 3D 중계 화면으로 보여준다.**

## 맡는 파일

| 파일 | 할 일 |
| --- | --- |
| `driver/bb_led.c` | 74HC595 시프트 출력 (구현됨, 파이에서 확인) |
| `driver/bb_lcd.c` | HD44780 4비트 초기화·출력 (구현됨, 파이에서 확인) |
| `app/display.c` | 결과별 효과음, 종료 LED 깜빡임 (구현됨) |
| `stadium/render.c` | 렌더 루프: 우편함 → 장면 → 그리기 (구현됨, baseball의 렌더 스레드에서 돈다) |
| `stadium/camera.c` | 공 추적 + 착지 후 위에서 보기 (12/9 구현됨, `docs/img/cam-overview.jpg`) |
| `stadium/montecarlo.c` | 기대 타율 스레드(코어 3) + `--bench` 실험 4 (12/10 구현됨, 1→3스레드 3.06배) |
| `stadium/field.c`, `scene.c` | 3D 구장, 홈런 리플레이 (리플레이는 TODO(C), 선택) |
| `stadium/montecarlo.c` | 기대 타율 스레드(코어 3), `--bench` (TODO(C)) |

## 일정

- [ ] **12/2~12/5** LED·LCD 드라이버 단독 동작, **노트북에서 `./stadium --demo`로 3D 구장**(펜스·파울 라인·내야·베이스)
- [ ] **12/6 팀 작업일 1** 파이에서 raylib DRM 빌드·실행 확인 (`docs/rpi-setup.md`), 발열 측정
- [ ] **12/8 2차 면담** LED·LCD 단독 시연 + 3D 구장 화면 시연
- [ ] **12/9~12/11** `./stadium --fake`로 진짜 타구 재생 확인, 공 추적 카메라, 기대 타율 스레드 (소켓 `net.c`는 12/9 결정으로 삭제)
- [ ] **12/12 팀 작업일 2** 게임과 연결, 실험 3·4 측정
- [ ] 남으면: 위에서 보는 시점 → 홈런 리플레이

**포기 순서**: 기대 타율 → 리플레이·카메라 연출. **고정 카메라 3D 화면은 끝까지 지킨다** (2D는 ESP32-P4로도 되므로 차별점이 3D다).

## 1. LED (`bb_led.c`)

- 74HC595: DS에 비트를 놓고 SH_CP를 올렸다 내리면 한 칸 밀려 들어간다. 8번 반복 후 ST_CP를 올렸다 내리면 8개 출력이 한꺼번에 바뀐다(래치).
- 확인: `sudo ./test/test_led` → 비트 하나씩 차례로 켜짐.

## 2. LCD (`bb_lcd.c`)

- 4비트 모드: 한 바이트를 상위 니블 → 하위 니블로 두 번 보낸다. E를 올렸다 내리는 순간 LCD가 읽는다.
- 초기화 순서(0x3 세 번 → 0x2 → 기능 설정…)는 데이터시트 그대로. 클리어·홈 명령 뒤에는 2ms 기다린다.
- 확인: `sudo ./test/test_lcd` → 두 줄 표시, 16자 넘으면 잘림.

## 3. 3D 중계 화면 (`stadium/`)

### 지금 바로 돌아가는 것
- `make && ./stadium --demo` (노트북): 가짜 포물선 타구가 3초마다 재생된다. **B의 sim.c 없이** 화면을 만들 수 있다.
- 잔디·홈플레이트·수비수 캡슐·공·그림자, 고정 카메라, 결과 문구, 1초마다 fps 로그.
- `--frames N --shot a.png`: N프레임 뒤 화면 저장 (문서·작업 일지용 스크린샷).

### 원칙
- **물리를 다시 계산하지 않는다.** 받은 `path`(10ms 간격)를 `ball_at()`으로 보간해 재생만 한다. 수비수도 `fielder_at()`이 물리 모델과 같은 속도로 움직인다.
- 좌표 변환은 `sim_to_rl()` 하나로만: sim (x, y, z) → raylib (x, z, −y).
- 점수·카운트·주자는 그리지 않는다 (LCD·LED의 몫, 면담 답변과 연결).
- 화면은 절대 멈추지 않는다: 우편함은 잠그고 복사만(`screen_poll`), 기대 타율은 다른 스레드.
- HUD 오른쪽 위에 `YOU AT BAT` / `AI AT BAT` (누가 치는지만, 점수는 LCD).

### 순서
1. `field.c`: 펜스·파울 라인·내야·마운드·베이스 (완료, 화면: `docs/stadium-field.png`)
2. `render.c`의 `scene_apply()`: 타구를 꺼내면 **바로** `screen_anim_len()` (구현됨. 안 하면 게임 스레드가 500ms 뒤 포기)
3. `camera.c`: 공 추적(목표점을 공 쪽으로 매 프레임 15%씩) → 착지 후 위에서 보기 (12/9 완료)
4. `scene.c`: 홈런 리플레이. **늘린 만큼 `scene_anim_len()`도 늘린다** (짧게 알리면 리플레이가 잘림)
5. `montecarlo.c`: 작업 스레드를 코어 3에 고정, 타구마다 같은 스윙 10,000번 → "안타 확률 63%"

### 확인
- `./stadium --fake`: `fake.c`가 게임 스레드처럼 sim.c 타구를 우편함에 넣는다. 화면에 나오고 재생이 끝난 뒤 다음 타석이 오면 우편함 양쪽이 맞는 것.
- `./baseball -n`(화면 없이)도 똑같이 돌아야 한다.

## 4. 실험 3·4

`docs/experiments.md`. 실험 3은 stderr의 `fps`, `worst_frame`. 실험 4는 `--bench` (B와 sim 스레드 안전화 뒤에).

## 단독 열기 (open/release) - 12/9 추가, 5개 드라이버 공통

실습 7주차 `led.c`와 같은 코드. `already_open`을 `atomic_cmpxchg(&already_open, CDEV_NOT_USED, CDEV_EXCLUSIVE_OPEN)`로 바꿔 보고, 이미 열려 있으면 `-EBUSY`. `release`에서 `atomic_set`으로 되돌린다.
- 왜 atomic: "읽고 → 비교하고 → 쓰기"가 쪼개지면 두 프로그램이 동시에 열 때 둘 다 통과한다. cmpxchg는 한 명령으로 한다.
- `try_module_get`/`module_put`: 열려 있는 동안 rmmod 방지. `fops.owner = THIS_MODULE`도 같은 일을 하므로 실습처럼 명시만 한 것.
- 확인: 게임 실행 중 `sudo ./test/test_led` → `Device or resource busy`.

## 면담 설명 포인트

- 595 래치(ST_CP)가 있어서 시프트 중간 상태가 LED에 안 보이는 이유
- LCD 4비트 모드 초기화 순서와 각 대기 시간의 이유
- 렌더러를 별도 스레드(코어 2)로 둔 이유: 게임 스레드는 read()에서 잠들고, raylib은 창을 만든 스레드에서만 그린다. 예전 소켓 방식보다 단순하지만 공유 데이터는 mutex로 지킨다
- 화면에 점수를 띄우지 않는 이유 (지연, 고장 격리, 보는 사람)
- 3D가 차별점인 이유 (ESP32-P4는 2D 가속만 있음)
