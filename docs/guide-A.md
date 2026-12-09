# 구현 가이드: A (버튼·부저·통합·스레드 구성·실험 1·2)

> 한 줄 역할: **판정의 기준 시각 t0를 만들고, 모든 부품과 화면을 한 프로그램으로 엮는다.**

## 맡는 파일

| 파일 | 할 일 |
| --- | --- |
| `driver/bb_button.c` | 디바운스 (TODO(A)) |
| `driver/bb_buzzer.c` | 패턴 재생, t0 기록 (TODO(A)) - **확장판 구조로 바뀜, 아래 참고** |
| `app/screen.c` | 게임 스레드 ↔ 렌더 스레드 우편함 (구현됨, 12/9 소켓 대체) |
| `app/main.c`, `app/hw.c` | 통합: AI 대전 상태머신, 스레드 생성·코어 고정·종료 (구현됨, 실제 장치로 검증) |
| `test/test_latency.c` | 실험 1·2 측정 도구 (TODO(A)) |
| `scripts/load.sh`, `run.sh` | 파이에서 실제로 돌려 보고 고치기 |

## 일정

- [ ] **12/2~12/5** 버튼·부저 드라이버 단독 동작 (`test_button`, `test_buzzer`), `link.c` 완성
- [x] **12/6 팀 작업일 1** 드라이버 5개 동시 로드, `baseball` 1타석
- [ ] **12/8 2차 면담** 버튼·부저 단독 시연, "t0를 왜 드라이버에서 찍는지" 설명
- [ ] **12/9~12/11** 파이에서 `baseball` 한 프로그램(게임 + 렌더 스레드)으로 1이닝 완주, `test_latency` 완성, 실험 1 조건 ①② 측정
- [ ] **12/12 팀 작업일 2** 1이닝 완주, 실험 1 조건 ③④ + 실험 2
- [ ] **12/13** 그래프를 README·작업 일지에

## 1. 버튼 (`bb_button.c`)

- 1ms 타이머가 GPLEV를 읽는다. 누르면 0(외부 풀업)이라 `raw = !bb_lev(...)`.
- **디바운스**: 새 값이 5번(5ms) 연속 같을 때만 상태를 바꾼다. 접점이 튀는 1~3ms 동안의 가짜 눌림을 거른다.
- 0→1(눌림)일 때만 kfifo에 넣고 `wake_up_interruptible`. 뗄 때는 이벤트 없음.
- 확인: `sudo ./test/test_button` → 한 번 누르면 정확히 한 줄.

## 2. 부저 (`bb_buzzer.c`) - 확장판에서 바뀐 점

**타이머는 init에서 한 번만 시작하고 계속 돈다. `write()`는 타이머를 건드리지 않는다.**

이유: `HRTIMER_MODE_REL_PINNED`는 `hrtimer_start()`를 **부른 코어**에 고정된다. `write()`는 `baseball`(코어 1)이 부르므로, 거기서 타이머를 시작하면 콜백이 코어 1로 옮겨 가 판정 코어 분리가 깨진다.

- `write()`: `spin_lock_irqsave` 안에서 `bb_set(부저)` → **바로 다음 줄** `t0_ns = ktime_get_ns()` (투구 신호일 때), `cur_pat/cur_step/remain` 설정.
  - 인터럽트를 막은 채 켜고 찍으므로 두 줄 사이에 끼어드는 것이 없다. 이것이 "t0 = 실제로 소리가 난 순간"의 근거.
- 콜백(1ms): `remain--`, 0이 되면 다음 칸(짝수 칸 켜기, 홀수 칸 끄기), 0이 나오면 끝.
- 확인: `sudo ./test/test_buzzer` → 6개 패턴이 귀로 구분되고 투구 신호의 t0가 매번 바뀜.

## 3. 한 프로그램, 스레드 둘 (`main.c`, `screen.c`) - 12/9 변경

2차 면담 뒤 결정: 네트워크(소켓) 기능을 빼고 1인 AI 대전으로. 예전 `link.c`(클라이언트)·`net.c`(서버)·`bb_stadium.h`는 삭제했다.

| | 예전 | 지금 |
| --- | --- | --- |
| 게임 | `baseball` 프로세스 (taskset 코어 1) | `baseball`의 메인 스레드 (`pin_self(1)`) |
| 화면 | `stadium` 프로세스 (taskset 코어 2) | `baseball`의 렌더 스레드 (`render_thread` → `render_run`) |
| 둘 사이 | 유닉스 소켓, 메시지 직렬화, 재접속 | `screen.c` 전역 구조체 + mutex + condvar |

- **왜 스레드를 둘로 나누나**: 게임 스레드는 버튼·엔코더 `read()`에서 잠든다. 같은 스레드에서 그리면 기다리는 동안 화면이 멈춘다. raylib은 `InitWindow`를 부른 스레드에서만 그릴 수 있어서 렌더 스레드가 창을 처음부터 끝까지 맡는다.
- **우편함 (`screen.c`)**: 게임 → 렌더는 `screen_ready/hit/miss`가 구조체에 덮어쓰고 `ev_new = 1`. 렌더는 매 프레임 `screen_poll`로 잠그고 복사만 하고 바로 놓는다. 렌더 → 게임은 `screen_anim_len`, `screen_anim_done`이 값을 쓰고 `pthread_cond_broadcast`.
- **`screen_wait_anim`**: 500ms 안에 재생 시간이 오면 그 시간 + 2초까지 `pthread_cond_timedwait`. condvar 시계를 `CLOCK_MONOTONIC`으로 바꿔 둔다(시스템 시각이 바뀌어도 대기 시간이 안 틀어짐).
- **종료**: Ctrl+C → 핸들러는 플래그만 세운다(시그널 핸들러에서 mutex 금지). `SA_RESTART`를 안 줘서 잠든 `read()`가 EINTR로 돌아온다. ESC → 렌더 스레드가 `screen_request_quit()` 후 `pthread_kill(게임 스레드, SIGUSR1)`로 깨운다. 렌더 스레드는 시그널을 막은 채 만들어서 시그널은 항상 게임 스레드로 간다.
- 확인 (노트북): `make -C stadium && ./stadium/stadium --fake` → `fake.c`가 게임 스레드처럼 우편함에 타구를 넣는다. 화면에 재생되고, 재생이 끝난 뒤에 다음 타석이 오면 양쪽이 맞는 것.

## 4. 통합 (`main.c`) - AI 대전 흐름

- IDLE: 버튼1 = EASY, 버튼2 = HARD → `ai_init`.
- 초(`half 0`, YOU 타격): `ai_choose_pitch` → 랜덤 지연 → 부저(t0) → 엔코더 → `judge()`.
- 말(`half 1`, YOU 투구): 버튼으로 구종 → 랜덤 지연 → 부저 → `ai_swing`이 만든 오차만큼 실제로 기다렸다가 `judge()`. AI가 안 치거나 1.2초보다 늦으면 루킹.
- 결과 뒤: LCD·LED 즉시 → `screen_hit` + `screen_wait_anim` 또는 `screen_miss`.
- `-v` 로그: `YOU bat` / `AI bat`, 구종, 오차, 클릭 수, 타구 값. B의 밸런스 자료.
- `./scripts/run.sh -n`(화면 없이)으로 1이닝이 끝까지 가는 것이 먼저다.

## 5. 실험 1·2 (`test_latency.c`)

절차와 조건은 `docs/experiments.md`. 핵심만:
- 깨어나자마자 `clock_gettime(CLOCK_MONOTONIC)` (다른 일보다 먼저). 커널의 `ktime_get_ns()`와 같은 시계라서 바로 뺄 수 있다.
- **부하 코어를 지정한다**: 격리를 켠 채 `stress-ng`를 그냥 돌리면 코어 0에만 부하가 걸린다.
- 200ms 간격 1,000회 ≈ 3~4분. 조건 사이에 식힌다.

## 단독 열기 (open/release) - 12/9 추가, 5개 드라이버 공통

실습 7주차 `led.c`와 같은 코드. `already_open`을 `atomic_cmpxchg(&already_open, CDEV_NOT_USED, CDEV_EXCLUSIVE_OPEN)`로 바꿔 보고, 이미 열려 있으면 `-EBUSY`. `release`에서 `atomic_set`으로 되돌린다.
- 왜 atomic: "읽고 → 비교하고 → 쓰기"가 쪼개지면 두 프로그램이 동시에 열 때 둘 다 통과한다. cmpxchg는 한 명령으로 한다.
- `try_module_get`/`module_put`: 열려 있는 동안 rmmod 방지. `fops.owner = THIS_MODULE`도 같은 일을 하므로 실습처럼 명시만 한 것.
- 확인: 게임 실행 중 `sudo ./test/test_led` → `Device or resource busy`.

## 면담 설명 포인트

- 디바운스를 하드웨어(RC)가 아니라 소프트웨어(5ms 유지)로 한 이유
- t0를 응용이 아니라 드라이버에서, 그것도 `bb_set` 바로 다음 줄에서 찍는 이유 (실험 1 그래프로)
- spinlock + `irqsave`를 쓴 이유 (콜백이 인터럽트 문맥이라 mutex 불가)
- 타이머를 init에서만 시작하는 이유 (PINNED는 호출한 코어에 붙음)
- 소켓 두 프로세스 → 스레드 둘로 바꾼 이유와 대가 (직렬화·재접속이 사라진 대신 공유 데이터 경쟁 → mutex)
- 드라이버는 spinlock, 응용은 mutex + condvar인 이유 (hrtimer 콜백은 잠들 수 없음, 게임 스레드는 잠들어야 함)
- Ctrl+C·ESC로 잠든 `read()`를 깨워 끝내는 방법 (SA_RESTART 없음, pthread_kill, 시그널 마스크)
