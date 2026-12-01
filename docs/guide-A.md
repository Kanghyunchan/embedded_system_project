# 구현 가이드: A (버튼·부저·통합·렌더러 연결·실험 1·2)

> 한 줄 역할: **판정의 기준 시각 t0를 만들고, 모든 부품과 화면을 한 프로그램으로 엮는다.**

## 맡는 파일

| 파일 | 할 일 |
| --- | --- |
| `driver/bb_button.c` | 디바운스 (TODO(A)) |
| `driver/bb_buzzer.c` | 패턴 재생, t0 기록 (TODO(A)) - **확장판 구조로 바뀜, 아래 참고** |
| `app/link.c` | 렌더러 소켓 클라이언트 (TODO(A)) |
| `app/main.c`, `app/hw.c` | 통합: 상태머신 확인, 렌더러 연결 흐름 (뼈대 완료, 실제 장치로 검증) |
| `test/test_latency.c` | 실험 1·2 측정 도구 (TODO(A)) |
| `scripts/load.sh`, `run.sh` | 파이에서 실제로 돌려 보고 고치기 |

## 일정

- [ ] **12/2~12/5** 버튼·부저 드라이버 단독 동작 (`test_button`, `test_buzzer`), `link.c` 완성
- [ ] **12/6 팀 작업일 1** 드라이버 5개 동시 로드, `baseball` 1타석, C와 `fake_game` ↔ `stadium` 연결 확인
- [ ] **12/8 2차 면담** 버튼·부저 단독 시연, "t0를 왜 드라이버에서 찍는지" 설명
- [ ] **12/9~12/11** `test_latency` 완성, 실험 1 조건 ①② 측정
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

## 3. 렌더러 연결 (`link.c`)

원칙: **렌더러는 선택이다. 어떤 실패도 게임을 멈추거나 죽이지 않는다.**

- `link_init()`에서 SIGPIPE 무시(구현됨). 렌더러가 죽은 뒤 `send()`해도 baseball이 안 죽는다.
- `link_try_connect()`: 논블로킹 소켓으로 `connect()`, 실패하면 조용히 닫기. 투구마다 불리므로 렌더러를 나중에 켜도 붙는다.
- `send_msg()`: `send(..., MSG_NOSIGNAL)` 실패 = 렌더러 사라짐 → 닫기.
- `link_wait_anim()`: ANIM_LEN을 받으면 그 시간 + 2초까지 ANIM_DONE을 기다린다. **seq가 다른 메시지는 버린다** (지난 타석의 늦은 응답).
- 확인 (노트북에서 가능):
  1. `./stadium/stadium` (C의 net.c가 끝난 뒤) + `make -C stadium fake && ./stadium/fake_game` → 타구가 화면에 나옴
  2. 재생 중에 stadium을 Ctrl+C → fake_game이 죽지 않고 "stadium 없음" 출력
  3. stadium을 다시 켜기 → 다음 타구부터 다시 나옴

## 4. 통합 (`main.c`)

- 흐름: 투구 대기 → `link_ready` → 버튼 → ENC_FLUSH → 랜덤 지연 → 부저 → poll → `judge()`(B의 물리 엔진) → LCD·LED 즉시 → `link_hit` + `link_wait_anim` 또는 `link_miss`.
- `-v` 로그로 매 투구 t0, t1, 오차, 클릭 수, 타구 값을 본다. B의 밸런스 조정 자료가 된다.
- 렌더러 없이 `./scripts/run.sh --no-screen`으로 1이닝이 끝까지 가는 것이 먼저다.

## 5. 실험 1·2 (`test_latency.c`)

절차와 조건은 `docs/experiments.md`. 핵심만:
- 깨어나자마자 `clock_gettime(CLOCK_MONOTONIC)` (다른 일보다 먼저). 커널의 `ktime_get_ns()`와 같은 시계라서 바로 뺄 수 있다.
- **부하 코어를 지정한다**: 격리를 켠 채 `stress-ng`를 그냥 돌리면 코어 0에만 부하가 걸린다.
- 200ms 간격 1,000회 ≈ 3~4분. 조건 사이에 식힌다.

## 면담 설명 포인트

- 디바운스를 하드웨어(RC)가 아니라 소프트웨어(5ms 유지)로 한 이유
- t0를 응용이 아니라 드라이버에서, 그것도 `bb_set` 바로 다음 줄에서 찍는 이유 (실험 1 그래프로)
- spinlock + `irqsave`를 쓴 이유 (콜백이 인터럽트 문맥이라 mutex 불가)
- 타이머를 init에서만 시작하는 이유 (PINNED는 호출한 코어에 붙음)
- 렌더러가 죽어도 게임이 계속되는 구조 (SIGPIPE, 재연결, seq)
