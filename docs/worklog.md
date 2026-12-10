# 작업 일지

제출물 요구사항: 날짜별로 한 일, 막혔던 문제와 해결 방법. 3차 면담 질문에 활용된다.
Issue로 남긴 문제는 해결되면 여기에 한 줄로 옮긴다.

| 날짜 | 이름 | 한 일 | 막힌 문제 → 해결 | 관련 Issue/PR |
| --- | --- | --- | --- | --- |
| 2026-12-01 | 강현찬 | 1차 면담, 저장소 기본 구조 세팅 | | |
| 2026-12-01 | 강현찬 | 확장판 뼈대: 물리 엔진(sim), 렌더러(stadium), 소켓 계약, 타이머 PINNED 구조, 실험 도구, 담당별 가이드 | | |
| 2026-12-02 | 강현찬 | LED(74HC595) 드라이버 `shift_out` 구현, LCD1602(HD44780 4비트) 드라이버 니블 전송·초기화 구현, 결과 효과음·종료 LED 깜빡임, 3D 구장(`field.c`). PC에서 크로스 컴파일(`ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu-`) 후 파이로 복사해 `test_lcd`·`test_led` 통과 | ① 처음 빌드가 x86 헤더(`/usr/src/linux-headers-…`)로 잡혀 `-mrecord-mcount` 에러 → `KDIR`에 파이 커널 소스 경로를 넣어 해결 | branch `C` |
| 2026-12-02 | 강현찬 | | ② `test_lcd`에서 1줄이 16자를 넘으면 2줄이 `line 2 is cut`까지만 나옴. 원인: `write()` 입력 버퍼가 34바이트라 줄로 나누기 전에 전체가 잘림 → 버퍼 128바이트로 늘리고 줄마다 16자로 자르게 수정 | `2cfa090` |
| 2026-12-02 | 강현찬 | | ③ LED가 Q0만 켜지고 Q1~Q7이 안 켜짐. 칩·코드를 의심했으나, Q1 선을 3V3에 직접 대도 안 켜져 LED 쪽으로 좁힘. 원인: 긴 브레드보드 전원줄이 가운데서 끊겨 있어 아래쪽 절반 − 줄에 GND가 안 들어감 → 위아래 − 줄을 점퍼로 이어 해결 | |
| 2026-12-02 | 강현찬 | | ④ 부팅 직후 `Undervoltage detected` 2초간 발생 후 정상화. 부팅 피크 전류 때문으로 판단, 드라이버와 무관. 실험 때 `vcgencmd get_throttled`로 계속 확인 | |
| 2026-12-02 | 강현찬 | 파이에서 raylib 6.2를 DRM 모드로 빌드하고 `stadium --demo` 실행. 캡처보드 → OBS로 확인, **60fps 고정, 가장 느린 프레임 16.8ms** (실험 3 첫 데이터) | ⑤ 파이가 인터넷에 안 붙어 apt·git 불가 → `rfkill unblock wifi` 후 와이파이 연결. ⑥ DRM 모드에서 Ctrl+C로 안 꺼짐(raylib이 터미널 키 입력을 직접 읽음) → ESC로 종료, 또는 `--frames N`으로 시간 지정 | |
| 2026-12-08 | 강현찬 | 2차 면담. 실습 자료(4~12주차)와 우리 드라이버·빌드 비교 | ⑦ `source envsetup` 후 `make`만 했더니 `Invalid module format`. 원인: `driver/Makefile`의 `KDIR` 기본값이 PC의 x86 헤더 → 실습 Makefile처럼 `KDIR`을 커널 소스(`~/linux`)로, `ARCH`·`CROSS_COMPILE` 기본값 지정. ⑧ 테스트 프로그램이 파이에서 `Syntax error` → x86 바이너리였음. `test/Makefile`을 실습처럼 `CC := $(CROSS_COMPILE)gcc`, `-static`으로 | |
| 2026-12-09 | 강현찬 | 면담 결정 반영: 2인 대전·소켓(`link.c`↔`net.c`) 제거 → **1인 AI 대전(공수 교대)** + 게임·렌더러를 한 프로그램의 스레드 둘로. `app/screen.c`(mutex + condvar 우편함), `app/ai.c`(AI 투수·타자, 난이도 2단계), `test/test_ai.c`, 렌더러 `render_run()` 분리, `stadium --fake` | 노트북에서 raylib·드라이버 대신 가짜 함수를 붙여 확인: 우편함 재생 대기(anim_len → done), Ctrl+C·ESC 종료, 공수 교대·게임 종료까지 동작 | `feat/ai-mode` |
| 2026-12-09 | 강현찬 | 실습 맞추기: 드라이버 5개에 단독 열기 `open`/`release` 추가 (실습 7주차 `led.c`와 같은 `atomic_cmpxchg` + `try_module_get`) | 12/2에 LED·LCD 테스트를 게임과 같이 돌리다 화면이 깨진 것처럼 두 프로그램이 한 장치를 동시에 쓰는 문제를 막음. 이제 두 번째로 여는 쪽은 `Device or resource busy` | `feat/ai-mode` |
| 2026-12-09 | 강현찬 | `camera.c`: 공 추적(지수 평활, 보는 곳 k=0.15 / 눈 위치 k=0.06, fps에 맞춰 k 환산) + 착지 후 수비수가 잡은 곳을 위에서 보는 시점. 파이 `./stadium --fake` + 캡처보드로 확인 ([캡처](img/cam-overview.jpg)) | ① 빌드 에러: `home_target()`을 정의보다 먼저 `camera_init()`에서 호출 → 암시적 선언(int 반환)으로 가정돼 `Vector3`와 타입 충돌. 함수를 위로 옮겨 해결 ② 공이 홈 근처일 때 홈→공 방향 벡터 길이가 0 → 나누면 NaN이라 화면이 사라짐. 1m 미만이면 중견수 방향 사용 ③ 착지점 바로 위에서 내려다보면 up 벡터와 겹쳐 화면이 깨짐 → 홈 쪽으로 12m 비켜 둠 | `feat/stadium` |
| 2026-12-10 | 강현찬 | `montecarlo.c`: 기대 타율 스레드(코어 3, 같은 스윙을 seed만 바꿔 10,000번, cond_wait로 대기·락 밖에서 계산·새 요청 오면 중단) + `--bench`(실험 4). 파이 결과: 1스레드 17,752 / 2스레드 36,338(2.05배) / 3스레드 54,360회/초(**3.06배**). `--fake` 중 기대 타율이 계속 계산돼도 fps=60 유지 | 3배를 살짝 넘은 건 1스레드 측정 때 CPU 클럭(ondemand)이 덜 올라온 탓으로 추정 → 정식 측정은 두 번 연달아 돌려 두 번째 값 사용. 이번 측정은 온도·throttled 미기록 → 12/12 재측정 | `feat/montecarlo` |
| 2026-12-10 | 강현찬 | 그리는 시간 로그(`draw_avg`/`draw_max`) 추가 후 파이 기준값: 대기 1.6ms, 타구 재생 중 최대 3.7ms (16.7ms 중 22%). 구장 디테일 추가: 잔디 줄무늬, 워닝 트랙, 파울 폴, 외야 관중석 3단, 수비수 사람 모양(팀 색: 수비 팀 = 치지 않는 쪽), 타석의 타자, 궤적 꼬리 + 착지 고리, 결과 문구 가운데 정렬·색(홈런 금색, 안타 하늘색, 아웃 회색). 홈런 리플레이는 범위에서 제외 ([대기 화면](img/field-detail-wait.jpg), [결과 화면](img/field-detail-result.jpg)) | 기존 `worst_frame`은 vsync 대기 포함이라 늘 16.7ms → 여유를 못 봄. 모니터 대기를 뺀 시간을 따로 잼. 디테일 추가 후 값은 파이에서 재측정 | `feat/field-detail` |
