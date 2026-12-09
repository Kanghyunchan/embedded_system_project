# 라즈베리파이 준비 (확장판)

12/6 팀 작업일에 한 번 해 두면 된다. 순서대로 하고, 막히면 Issue로 남긴다.

## 1. 기본 패키지와 커널 헤더

```sh
sudo apt update
sudo apt install build-essential git linux-headers-rpi-v8   # 64비트 Raspberry Pi OS
# 헤더 패키지 이름이 다르면: sudo apt install raspberrypi-kernel-headers
ls /lib/modules/$(uname -r)/build     # 있어야 driver/를 빌드할 수 있다
```

## 2. 코어 분리 부팅 옵션

`/boot/firmware/cmdline.txt` (한 줄짜리 파일) **맨 끝에 같은 줄로** 붙인다. 줄을 바꾸면 부팅이 안 된다.

```
isolcpus=1-3 irqaffinity=0
```

- `isolcpus=1-3`: 코어 1~3은 우리가 `taskset`으로 지정한 프로세스만 쓴다. 지정 안 한 프로세스는 전부 코어 0으로 간다.
- `irqaffinity=0`: USB·이더넷 같은 **장치** 인터럽트를 코어 0으로 모은다. 코어마다 있는 로컬 타이머 인터럽트는 못 옮긴다.
- 확인: 재부팅 후 `cat /sys/devices/system/cpu/isolated` → `1-3`
- 실험 1 조건 ③(격리 없음)을 잴 때는 이 옵션을 빼고 재부팅한다.

## 3. 콘솔 부팅 (raylib DRM 모드용)

데스크톱(Wayland)이 켜져 있으면 화면 권한이 충돌해서 렌더 스레드(`baseball`, `stadium`)의 화면이 안 뜬다.

```sh
sudo systemctl set-default multi-user.target   # 되돌릴 때: graphical.target
sudo usermod -aG video,render,input $USER       # 다시 로그인해야 적용
sudo reboot
```

모니터는 **부팅 전에** 꽂는다. 파이 4B의 화면 단자는 USB-C 전원 옆 **micro-HDMI 2개**이고, 전원 쪽(HDMI0)에 꽂는다. micro-HDMI → HDMI 케이블이나 젠더가 필요하다.

## 4. raylib (DRM 모드) 빌드

```sh
sudo apt install libdrm-dev libegl1-mesa-dev libgles2-mesa-dev libgbm-dev
git clone --depth 1 --branch 6.2 https://github.com/raysan5/raylib.git ~/raylib
make -C ~/raylib/src PLATFORM=PLATFORM_DRM -j4
```

## 5. 전체 빌드와 실행

```sh
# 드라이버·테스트는 PC에서 크로스 컴파일해서 scp (README "빌드와 실행")
./scripts/load.sh                    # 코어 0에서 하나씩 insmod
make -C app RAYLIB_DIR=~/raylib/src  # 게임 + 렌더러가 한 프로그램 (PLATFORM 기본값 DRM)
./scripts/run.sh -v                  # 게임 스레드 코어 1, 렌더 스레드 코어 2 (코드 안에서 고정)
make -C stadium PLATFORM=DRM RAYLIB_DIR=~/raylib/src   # 렌더러 단독: 실험 1 조건 ②의 부하, 실험 4 --bench
```

코어 확인 (게임 실행 중 다른 터미널):
```sh
ps -L -o tid,psr,comm -p $(pgrep baseball)   # psr: 스레드가 지금 도는 코어 (1, 2, 3)
```

화면 없이: `./scripts/run.sh -n` (또는 raylib 없이 `make -C app SCREEN=0`)
종료: ESC 또는 Ctrl+C. 로그(fps 등 stderr)는 `/tmp/baseball.log`.

## 6. 발열 확인 (방열판이 없으므로 먼저 잰다)

```sh
watch -n 2 'vcgencmd measure_temp; vcgencmd get_throttled'
```

- 게임 + 화면을 10분 돌려서 `throttled=0x0`이 유지되면 그대로 쓴다.
- 0이 아니면 보드를 케이스에서 꺼내 세우고 선풍기 바람을 쐰다. 실험은 조건 사이에 2~3분 식힌다.
- 그래도 걸리면 방열판(몇천 원)을 산다.
