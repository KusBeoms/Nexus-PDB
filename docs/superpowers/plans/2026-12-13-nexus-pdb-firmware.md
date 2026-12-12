# Nexus PDB 펌웨어 Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** 12V 출력을 자동으로 안전하게 제어하고, 전압과 충전 상태를 LED, USB, I2C 슬레이브로 알려 주는 STM32F411CEU6 펌웨어를 만든다.

**Architecture:** RTOS 없이 HAL 메인 루프로 동작한다. 판단 로직은 HAL에 의존하지 않는 C 모듈로 만들어 PC에서 테스트하고, `app.c`가 하드웨어와 연결한다. 12V_EN을 High로 만드는 코드는 `app.c` 한 곳뿐이다.

**Tech Stack:** C11, STM32Cube FW_F4 V1.28.3, STM32CubeMX 6.18.1, STM32CubeIDE 2.3.0(GCC 14.3), PC 테스트는 macOS `cc`

**Spec:** `docs/superpowers/specs/2026-12-13-nexus-pdb-firmware-design.md`

## Global Constraints

- I2C는 항상 슬레이브, 7비트 주소 `0x67`, 읽기 전용.
- LED(PB0, PB1)는 Low일 때 켜진다. 12V_EN(PB10)은 High일 때 켜진다.
- 판단 모듈(`adc_convert`, `charger`, `power_manager`, `led`, `usb_cli`, `status_regs`)은 HAL 헤더를 포함하지 않는다.
- 시간 비교는 항상 `(uint32_t)(now - since) >= 기간` 형태로 한다.
- 메인 루프에서 `HAL_Delay`나 완료 대기 루프를 쓰지 않는다.
- 보드의 "USB" 커넥터는 이 Mac에 C-C 케이블로 연결되어 있다. 굽기, `status`, `stream` 확인은 Mac에서 직접 실행하고, 버튼, 배선, 멀티미터 작업만 사용자에게 요청한다.
- CubeMX가 만든 파일은 `USER CODE` 구역만 수정한다.
- Task 8 전까지 `PDB_ENABLE_12V_OUTPUT`은 `0`이다.

## Review Focus

1. 12V가 켜진 상태에서 PD를 뽑거나 꽂는다 → 배터리가 13.2V 이상이면 12V가 끊기지 않는다. (Task 3)
2. 전원을 49.7일 이상 켜 두어 ms 카운터가 0으로 돌아간다 → 보호 시간이 그대로 지켜진다. (Task 3)
3. 터미널이 CRLF를 보내거나 지나치게 긴 줄을 보낸다 → 명령은 한 번만 실행되고, 긴 줄은 `ERR`로 끝나며 다음 명령은 정상이다. (Task 4)
4. I2C 마스터가 끝을 넘어 읽거나 중간에 읽기를 멈춘다 → `0xFF`를 보내고, 다음 통신은 정상이다. (Task 5, 7)
5. PC가 포트를 연 채 데이터를 읽지 않는다 → 출력만 버려지고 전원 판단은 계속된다. (Task 6)

## 파일 구조

| 파일 (`Core/Inc/*.h`, `Core/Src/*.c`) | 책임 | Task |
|---|---|---|
| `fault_guard` | 폴트 시 12V 차단, 워치독 리셋 횟수 | 1 |
| `board_config.h`, `pdb_types.h` | 상수, 공용 타입 | 2 |
| `adc_convert`, `charger` | mV 변환, 충전 상태 판별 | 2 |
| `power_manager` | 상태 머신과 12V 판단 | 3 |
| `led`, `usb_cli` | 점멸 패턴, 명령 해석과 출력 | 4 |
| `status_regs` | I2C 레지스터 배열과 읽기 위치 | 5 |
| `adc_monitor`, `usb_port`, `app` | ADC/DMA, USB 버퍼, 전체 연결 | 6 |
| `i2c_slave` | I2C1 인터럽트와 버스 복구 | 7 |

그 외: `Core/Startup/startup_stm32f411xe.s`, `Core/Src/syscalls.c`, `Tools/*.sh`, `Tests/`.
`Core`는 이미 빌드 대상이고 `Tests`와 `Tools`는 빌드 대상이 아니다.

---

### Task 1: 부팅 가능한 기반과 안전 정지

현재 프로젝트는 시작 파일이 없어 빌드 결과가 96바이트뿐이고 부팅할 수 없다. 아래 절차는 프로젝트 복사본에서 재생성과 빌드까지 확인했다(오류 0, 경고 0, 코드 약 39KB).

**Files:**
- Create: `.gitignore`, `Tools/generate.sh`, `Tools/build.sh`, `Tools/flash.sh`, `Core/Startup/startup_stm32f411xe.s`, `Core/Src/syscalls.c`, `Core/Inc/fault_guard.h`, `Core/Src/fault_guard.c`
- Modify: `NexusPDB.ioc`, `Core/Src/main.c`, `Core/Src/stm32f4xx_it.c` (CubeMX 재생성 + `USER CODE`)

**Interfaces:**
- Produces:
  - `void fault_halt(void) __attribute__((noreturn));`
  - `uint8_t fault_guard_boot(void);` 연속 워치독 리셋 횟수
  - `void fault_guard_clear(void);` 횟수를 0으로
  - `Tools/build.sh` 성공 시 종료 코드 0, 결과는 `Debug/NexusPDB.elf`

- [ ] **Step 1: git 저장소를 만들고 현재 상태를 커밋**

`.gitignore` 내용: `Debug/`, `Release/`, `.metadata/`, `.omc/`, `.DS_Store`

```bash
git init && git add -A && git commit -m "chore: import CubeMX project, design and plan"
```

- [ ] **Step 2: 도구 스크립트 작성** (모두 `set -euo pipefail`, 프로젝트 루트 기준 절대 경로 사용)

`Tools/generate.sh`: 임시 파일에 아래 세 줄을 쓰고 CubeMX에 넘긴다. CubeMX는 30초~2분 걸린다.

```text
config load <루트>/NexusPDB.ioc
project generate
exit
```

```bash
/Applications/STMicroelectronics/STM32CubeMX.app/Contents/MacOs/STM32CubeMX -q "$script"
```

`Tools/build.sh`: 매번 `mktemp -d`로 새 작업 공간을 쓴다.

```bash
/Applications/STM32CubeIDE.app/Contents/MacOS/STM32CubeIDE --launcher.suppressErrors -nosplash \
  -application org.eclipse.cdt.managedbuilder.core.headlessbuild \
  -data "$ws" -import "$root" -cleanBuild NexusPDB/Debug
```

`Tools/flash.sh [usb|swd]`(기본 `usb`): CubeIDE 플러그인 폴더에서 `STM32_Programmer_CLI`를 `find`로 찾아 실행한다. `usb`에서 DFU 장치가 없으면 아래 진입 방법을 출력하고 종료 코드 1로 끝난다.

```bash
"$cli" -c port=USB1 -w Debug/NexusPDB.elf -v              # usb
"$cli" -c port=SWD mode=UR -w Debug/NexusPDB.elf -v -rst  # swd, J1에 ST-LINK
```

**USB로 굽기:** BOOT0 버튼을 누른 채 RESET을 눌렀다 떼고, BOOT0를 뗀다. 굽기가 끝나면 RESET을 한 번 누른다. 부트로더에서 앱으로 바로 건너뛰면 인터럽트 벡터가 어긋날 수 있으므로 `-s` 옵션은 쓰지 않는다.

- [ ] **Step 3: 현재 빌드가 실패하는지 확인**

Run: `Tools/build.sh; echo $?`
Expected: `cannot find entry symbol Reset_Handler`가 나오고 종료 코드는 0이 아님

- [ ] **Step 4: 검증된 설정을 적용하고 재생성**

```bash
cp docs/superpowers/plans/2026-12-13-nexus-pdb-target.ioc NexusPDB.ioc
mkdir -p Core/Startup
cp ~/STM32Cube/Repository/STM32Cube_FW_F4_V1.28.3/Drivers/CMSIS/Device/ST/STM32F4xx/Source/Templates/gcc/startup_stm32f411xe.s Core/Startup/
Tools/generate.sh
grep -nE 'PLLN = 168|PLLQ = 7|FLASH_LATENCY_2|OwnAddress1 = 206|NbrOfConversion = 4' Core/Src/main.c
```

Expected: 5줄 모두 출력 (206 = 0x67 << 1). `USB_DEVICE/`와 `Middlewares/`가 생김

- [ ] **Step 5: `Core/Src/syscalls.c` 작성**

`_close`는 -1, `_lseek`와 `_read`는 0, `_write`는 받은 길이를 돌려주는 스텁. 이 파일이 없으면 CubeIDE가 링커 경고를 오류로 세어 빌드가 실패로 끝난다.

- [ ] **Step 6: `fault_guard.c` 작성**

- `fault_halt`: `__disable_irq()` → `RCC->AHB1ENR`의 GPIOB 클럭 켜기 → `GPIOB->BSRR`로 PB10 Low → `IWDG->KR = 0xCCCC`(아직 안 켜졌을 때 대비) → 무한 루프. HAL 함수는 부르지 않는다.
- `fault_guard_boot`: PWR 클럭과 백업 도메인 쓰기를 켠다. `RCC->CSR`에 IWDGRSTF가 있으면 `RTC->BKP0R`을 1 늘리고(최대 255), 없으면 0으로 쓴 뒤 RMVF로 플래그를 지운다. 모든 리셋에서 PINRSTF도 함께 서므로 IWDGRSTF를 먼저 본다.

- [ ] **Step 7: 연결**

- `stm32f4xx_it.c`: NMI, HardFault, MemManage, BusFault, UsageFault의 첫 `USER CODE` 구역에서 `fault_halt()` 호출
- `main.c`: `Error_Handler`의 `USER CODE` 구역에서 `fault_halt()` 호출. `USER CODE 2`에서 `__HAL_DBGMCU_FREEZE_IWDG()`. 루프(`USER CODE 3`)에서 `HAL_IWDG_Refresh(&hiwdg)`. 이 갱신은 Task 6에서 `app.c`로 옮긴다.

- [ ] **Step 8: 빌드 확인**

Run: `Tools/build.sh; echo $?`
Expected: `Build Finished. 0 errors, 0 warnings.`와 `0`

- [ ] **Step 9: 처음 굽기 전에 칩의 기존 내용을 백업**

BT와 USBPD를 분리하고 "USB" 커넥터만 연결한다. 사용자가 DFU로 진입한 뒤 실행한다. 읽기 보호 때문에 실패하면 멈추고 사용자에게 묻는다. 보호를 풀면 칩 내용이 모두 지워진다.

```bash
"$cli" -c port=USB1 -r 0x08000000 0x80000 ~/nexus-pdb-original.bin
```

- [ ] **Step 10: 보드 확인** — `Tools/flash.sh` 후 사용자가 RESET을 누른다. 기대: `ls /dev/cu.usbmodem*`에 포트 1개, LED 둘 다 꺼짐(사용자 확인), PB10 0V(사용자 측정)

- [ ] **Step 11: Commit** `git add -A && git commit -m "feat: bootable base with 12V fail-safe"`

---

### Task 2: 공용 타입, 전압 변환, 충전 상태

**Files:**
- Create: `Core/Inc/board_config.h`, `Core/Inc/pdb_types.h`, `Core/Inc/adc_convert.h`, `Core/Src/adc_convert.c`, `Core/Inc/charger.h`, `Core/Src/charger.c`
- Test: `Tests/ut.h`, `Tests/run.sh`, `Tests/test_adc_convert.c`, `Tests/test_charger.c`

**Interfaces:**
- Produces: 아래 상수와 타입, 그리고
  - `uint16_t adc_vdda_mv(uint16_t vref_raw, uint16_t vref_cal);` `vref_raw`가 0이면 0
  - `uint16_t adc_channel_mv(uint16_t raw, uint16_t vdda_mv, uint16_t ratio, uint16_t gain_permille);` 반올림
  - `bool adc_vdda_ok(uint16_t vdda_mv);`
  - `typedef struct {...} charger_t; void charger_init(charger_t *c, uint32_t now);`
  - `charge_state_t charger_update(charger_t *c, bool chrg_low, bool done_low, uint8_t chrg_falls, bool any_edge, uint32_t now);`
    `chrg_falls`는 직전 호출 이후 CHRG 하강 횟수, `any_edge`는 두 핀 중 하나라도 바뀌었는지

```c
/* board_config.h */
#define PDB_ENABLE_12V_OUTPUT 0
#define PDB_FW_VERSION        "1.0.0"
#define PDB_I2C_ADDRESS       0x67u
#define RATIO_BT 8u
#define RATIO_12V 8u
#define RATIO_5V 2u
#define GAIN_BT 1000u            /* 채널별 보정, 1000 = 1.000 */
#define GAIN_12V 1000u
#define GAIN_5V 1000u
#define VDDA_MIN_MV 3000u
#define VDDA_MAX_MV 3600u
#define ADC_STALE_MS 100u
#define PG_DEBOUNCE_MS 200u
#define BT_PRESENT_MV 5000u
#define BT_LOW_MV 13200u
#define BT_LOW_MS 2000u
#define BT_CRITICAL_MV 12000u
#define BT_CRITICAL_MS 100u
#define BT_RECOVER_MV 14000u
#define BT_RECOVER_MS 2000u
#define ON_STABLE_MS 1000u
#define V12_SETTLE_MS 100u
#define V12_MIN_MV 10800u
#define V12_UV_MS 50u
#define V12_MAX_MV 13200u
#define V12_OV_MS 20u
#define V12_MAX_RETRY 3u
#define V12_GOOD_MS 10000u
#define WDT_MAX_RESETS 3u
#define WDT_GOOD_MS 60000u
#define CHG_PULSE_WINDOW_MS 2000u
#define CHG_PULSE_COUNT 3u
#define CHG_STABLE_MS 200u
#define I2C_TIMEOUT_MS 100u

/* pdb_types.h — 숫자는 I2C 레지스터 값이므로 바꾸지 않는다 */
typedef enum { ST_INIT = 0, ST_USB_ONLY, ST_PD, ST_BATTERY, ST_LOW_BATT, ST_FAULT } pdb_state_t;
typedef enum { FLT_NONE = 0, FLT_12V_UV, FLT_12V_OV, FLT_WATCHDOG } pdb_fault_t;
typedef enum { CHG_UNKNOWN = 0, CHG_NO_BATTERY, CHG_CHARGING, CHG_DONE, CHG_IDLE } charge_state_t;
typedef struct {
  pdb_state_t state; pdb_fault_t fault; charge_state_t charge;
  bool en_12v, pd_good, inhibit, adc_valid;
  uint16_t bt_mv, v12_mv, v5_mv, vdda_mv;
  uint8_t retry; uint32_t uptime_s;
} pdb_status_t;
```

- [ ] **Step 1: 테스트 실행 환경 작성**

`Tests/ut.h`: `CHECK(cond)`는 실패하면 파일, 줄, 식을 출력하고 `exit(1)`. `Tests/run.sh`: 각 `Tests/test_*.c`를 모든 판단 모듈 중 존재하는 `.c`와 함께 `cc -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -ICore/Inc -ITests`로 임시 폴더에 빌드해 실행하고, 하나라도 실패하면 종료 코드 1.

- [ ] **Step 2: 실패하는 테스트 작성**

```c
/* test_adc_convert.c */
CHECK(adc_vdda_mv(1500, 1500) == 3300);
CHECK(adc_vdda_mv(0, 1500) == 0);
CHECK(adc_channel_mv(4095, 3300, 8, 1000) == 26400);
CHECK(adc_channel_mv(0, 3300, 8, 1000) == 0);
CHECK(adc_channel_mv(4095, 3300, 8, 990) == 26136);
CHECK(!adc_vdda_ok(2999) && adc_vdda_ok(3000) && adc_vdda_ok(3600) && !adc_vdda_ok(3601));

/* test_charger.c — step(chrg_low, done_low, falls, edge, ms): 10ms 간격으로 ms 동안 호출하되
   falls와 edge는 첫 호출에만 넘기고 마지막 결과를 반환 */
CHECK(step(1, 0, 0, 0, 190) == CHG_UNKNOWN);
CHECK(step(1, 0, 0, 0, 20)  == CHG_CHARGING);
CHECK(step(0, 1, 0, 1, 190) == CHG_CHARGING);      /* 확정 전에는 이전 상태 유지 */
CHECK(step(0, 1, 0, 0, 20)  == CHG_DONE);
CHECK(step(0, 0, 0, 1, 220) == CHG_IDLE);
/* 새 charger_t: 100ms마다 하강 1회씩 3회 → 배터리 없음, 멈추고 2초 뒤 해제 */
step(0, 1, 1, 1, 100); step(0, 1, 1, 1, 100);
CHECK(step(0, 1, 1, 1, 10) == CHG_NO_BATTERY);
CHECK(step(0, 1, 0, 0, 2100) == CHG_DONE);
/* 새 charger_t: 레벨은 같아 보여도 그 사이 에지가 있었으면 200ms를 다시 잰다 */
step(1, 0, 0, 0, 150); step(1, 0, 0, 1, 10);
CHECK(step(1, 0, 0, 0, 150) == CHG_UNKNOWN);
```

- [ ] **Step 3: 실패 확인** — Run: `Tests/run.sh` / Expected: 헤더가 없어 컴파일 실패
- [ ] **Step 4: 구현**

중간 계산은 `uint64_t`로 한다(4095 × 3600 × 8 × 1000은 32비트를 넘는다). `charger_t`에는 최근 하강 3회의 시각과 유효 개수, 현재 레벨 조합과 시작 시각, 확정된 상태를 둔다.

- [ ] **Step 5: 통과 확인** — Run: `Tests/run.sh` / Expected: 모두 PASS, 종료 코드 0
- [ ] **Step 6: Commit** `git add -A && git commit -m "feat: add voltage conversion and charger state"`

---

### Task 3: 전원 상태 머신

**Files:**
- Create: `Core/Inc/power_manager.h`, `Core/Src/power_manager.c`
- Test: `Tests/test_power_manager.c`

**Interfaces:**
- Consumes: `board_config.h`, `pdb_types.h`
- Produces:

```c
typedef struct { uint32_t now_ms; bool adc_valid; uint16_t bt_mv, v12_mv; bool pg_low;
                 bool cmd_on, cmd_off, cmd_clear; } pm_input_t;
typedef struct { pdb_state_t state; pdb_fault_t fault; bool en_12v, pd_good, inhibit;
                 uint8_t retry; bool clear_wdt; } pm_output_t;
typedef struct {...} pm_t;
void pm_init(pm_t *pm, uint8_t wdt_resets, bool inhibit, uint32_t now_ms);
void pm_step(pm_t *pm, const pm_input_t *in, pm_output_t *out);
```

`clear_wdt`는 한 번의 호출에서만 true다. `cmd_clear`를 받았을 때, 또는 부팅 후 60초 동안 정상이었을 때 나온다.

**모호함을 없애는 규칙:**
- 처음 PG가 200ms 안정될 때까지는 `INIT`이다.
- 끌 때마다 켜기용 1초 타이머를 다시 시작한다. 이것이 곧 "1초 뒤 재시도"다.
- 12V 저전압 검사는 켠 뒤 100ms부터, 과전압 검사는 켜는 즉시 시작한다. 꺼져 있을 때는 둘 다 하지 않는다.
- 배터리 저전압 타이머는 `BATTERY` 상태에서만 센다.
- `FAULT` 중에도 `cmd_on`과 `cmd_off`는 차단 여부를 바꾸지만 12V는 켜지 않는다.
- `cmd_clear`는 `fault`, `retry`, 저전압 출력 횟수를 지운다.

- [ ] **Step 1: 실패하는 테스트 작성**

`boot(bt, pg_low)`는 `now = 1000`에서 `pm_init(&pm, 0, false, now)` 후 입력을 채운다. `run(ms)`는 10ms씩 시간을 늘려 `pm_step`을 부르고 명령은 첫 호출 뒤 지운다. `in.v12_mv`는 직전 출력이 켜짐이면 `v12_on`(기본 12000), 아니면 0이다. `run_to_on()`은 `run(1300)` 후 `out.en_12v`를 확인한다. 각 블록은 별도 테스트 함수다.

```c
/* auto_on_pd */        boot(0, true);  run(1100); CHECK(!out.en_12v); run(200); CHECK(out.en_12v && out.state == ST_PD);
/* auto_on_battery */   boot(13200, false); run_to_on(); CHECK(out.state == ST_BATTERY);
/* no_on_below_13v2 */  boot(13190, false); run(1900); CHECK(!out.en_12v); run(2000); CHECK(out.state == ST_LOW_BATT);
/* usb_only */          boot(0, false); run(5000); CHECK(out.state == ST_USB_ONLY && out.fault == FLT_NONE && !out.en_12v);

/* low_batt_2s */       boot(15000, false); run_to_on(); in.bt_mv = 13190; run(1980); CHECK(out.en_12v);
                        run(40); CHECK(!out.en_12v && out.state == ST_LOW_BATT);
                        in.bt_mv = 13990; run(5000); CHECK(out.state == ST_LOW_BATT);
                        in.bt_mv = 14000; run(1900); CHECK(!out.en_12v); run(1300); CHECK(out.en_12v);
/* sag_ignored */       boot(15000, false); run_to_on(); in.bt_mv = 12500; run(1500); in.bt_mv = 14500; run(3000); CHECK(out.en_12v);
/* critical_100ms */    boot(15000, false); run_to_on(); in.bt_mv = 11990; run(80); CHECK(out.en_12v); run(40); CHECK(!out.en_12v);
/* pd_clears_low */     boot(12500, false); run(3000); CHECK(out.state == ST_LOW_BATT); in.pg_low = true; run(1400);
                        CHECK(out.en_12v && out.state == ST_PD);

/* handover */          boot(15000, true); run_to_on(); in.pg_low = false;
                        for (int i = 0; i < 100; i++) { run(10); CHECK(out.en_12v); } CHECK(out.state == ST_BATTERY);
                        in.pg_low = true;
                        for (int i = 0; i < 100; i++) { run(10); CHECK(out.en_12v); } CHECK(out.state == ST_PD);
/* handover_low */      boot(12500, true); run_to_on(); in.pg_low = false; run(2100); CHECK(out.en_12v); run(150); CHECK(!out.en_12v);
/* pg_glitch */         boot(0, true); run_to_on(); in.pg_low = false; run(150); in.pg_low = true; run(500); CHECK(out.en_12v && out.state == ST_PD);

/* uv_retry_fault */    v12_on = 5000; boot(15000, true); run(1300); CHECK(out.en_12v); run(160); CHECK(!out.en_12v && out.retry == 1);
                        run(6000); CHECK(out.state == ST_FAULT && out.fault == FLT_12V_UV && out.retry == 3 && !out.en_12v);
                        v12_on = 12000; in.cmd_clear = true; run(1100); CHECK(out.en_12v && out.retry == 0);
/* retry_resets */      boot(15000, true); run_to_on(); v12_on = 5000; run(100); CHECK(out.retry == 1);
                        v12_on = 12000; run(1100); CHECK(out.en_12v && out.retry == 1); run(10000); CHECK(out.retry == 0);
/* ov_latches */        boot(15000, true); run_to_on(); v12_on = 13210; run(50); CHECK(out.fault == FLT_12V_OV && !out.en_12v);
                        v12_on = 12000; run(5000); CHECK(!out.en_12v);

/* adc_invalid */       boot(15000, true); run_to_on(); in.adc_valid = false; run(10); CHECK(!out.en_12v && out.state == ST_INIT);
                        in.adc_valid = true; run(900); CHECK(!out.en_12v); run(200); CHECK(out.en_12v);
/* fault_survives_init*/ v12_on = 13500; boot(15000, true); run(1400); in.adc_valid = false; run(50); in.adc_valid = true; run(50);
                        CHECK(out.state == ST_FAULT && out.fault == FLT_12V_OV);

/* user_inhibit */      boot(15000, true); run_to_on(); in.cmd_off = true; run(10); CHECK(!out.en_12v && out.inhibit);
                        run(5000); CHECK(!out.en_12v); in.cmd_on = true; run(1100); CHECK(out.en_12v);
/* on_cannot_bypass */  boot(12500, false); run(3000); in.cmd_on = true; run(3000); CHECK(!out.en_12v);

/* wdt_fault */         pm_init(&pm, 3, false, now) → run(2000); CHECK(out.fault == FLT_WATCHDOG && !out.en_12v);
                        in.cmd_clear = true; 첫 pm_step에서 CHECK(out.clear_wdt); run(1100); CHECK(out.en_12v);
/* wdt_good_60s */      pm_init(&pm, 2, false, now) → 70초 동안 out.clear_wdt가 true인 호출이 정확히 1번, 59초 이전에는 0번
/* wraparound */        now = 0xFFFFFE00u 에서 시작해 auto_on_battery, low_batt_2s, uv_retry_fault를 다시 실행
```

- [ ] **Step 2: 실패 확인** — Run: `Tests/run.sh` / Expected: `power_manager.h`가 없어 컴파일 실패
- [ ] **Step 3: `power_manager.c` 구현**

한 호출의 순서: PG 안정화 → 명령 반영 → 상태 결정(`INIT` > `FAULT` > `PD` > `USB_ONLY` > `LOW_BATT` > `BATTERY`) → 끄기 조건 → 켜기 조건 → 60초 정상 판단 → 출력. 끄기를 항상 켜기보다 먼저 검사한다.

- [ ] **Step 4: 통과 확인** — Run: `Tests/run.sh` / Expected: 모두 PASS
- [ ] **Step 5: Commit** `git add -A && git commit -m "feat: add power state machine"`

---

### Task 4: LED 패턴과 USB 명령

**Files:**
- Create: `Core/Inc/led.h`, `Core/Src/led.c`, `Core/Inc/usb_cli.h`, `Core/Src/usb_cli.c`
- Test: `Tests/test_led.c`, `Tests/test_usb_cli.c`

**Interfaces:**
- Consumes: `pdb_types.h`
- Produces:

```c
typedef struct { bool led_12v, led_power; } led_out_t;           /* true = 켜짐 */
led_out_t led_pattern(const pdb_status_t *s, uint32_t now_ms);

typedef enum { CLI_NONE, CLI_STATUS, CLI_12V_ON, CLI_12V_OFF, CLI_FAULT_CLEAR, CLI_STREAM_ON,
               CLI_STREAM_OFF, CLI_VERSION, CLI_HELP, CLI_ERR_UNKNOWN, CLI_ERR_RANGE, CLI_ERR_TOO_LONG } cli_cmd_t;
typedef struct { char line[64]; uint8_t len; bool overflow; } cli_t;
cli_cmd_t cli_feed(cli_t *c, char ch, uint32_t *arg);            /* 줄이 끝났을 때만 CLI_NONE 이외 */
int cli_format_status(char *buf, size_t n, const pdb_status_t *s); /* "\r\n" 포함 길이 */
```

- [ ] **Step 1: 실패하는 테스트 작성**

LED는 `now % 주기`로 계산한다. 1Hz는 0~499ms, 5Hz는 200ms 중 0~99ms에 켠다. 3초 주기의 짧은 점멸은 0~99ms, 두 번째는 300~399ms다. `fault != FLT_NONE`은 사용자 차단보다 우선한다.

```c
/* led_12v */   en_12v=1 → t=0,700 켜짐;  모두 0 → 꺼짐;  inhibit=1 → t=499 켜짐, 500 꺼짐;  fault=UV → t=99 켜짐, 100 꺼짐, 200 켜짐
/* led_power */ PD+CHARGING → 499 켜짐, 500 꺼짐;  PD+DONE → 항상 켜짐;  BATTERY → 99 켜짐, 100·350 꺼짐, 3000 켜짐
                LOW_BATT → 99·350 켜짐, 200·400 꺼짐;  USB_ONLY·INIT → 꺼짐;  FAULT → pd_good과 같음

/* feed(str): 한 글자씩 넣어 CLI_NONE이 아닌 결과를 순서대로 모은다 */
"status\r\n"      → {CLI_STATUS} 하나만
"12v on\n12v off\n" → {CLI_12V_ON, CLI_12V_OFF}
"fault clear\r"   → {CLI_FAULT_CLEAR}
"stream 100\n"    → {CLI_STREAM_ON}, arg 100;   "stream 10000\n" → arg 10000;   "stream off\n" → {CLI_STREAM_OFF}
"stream 99\n", "stream 10001\n", "stream abc\n", "stream 99999999999\n" → {CLI_ERR_RANGE}
"hello\n"         → {CLI_ERR_UNKNOWN};   "\r\n\r\n" → 없음
64자 이상 + "\nstatus\n" → {CLI_ERR_TOO_LONG, CLI_STATUS}
"statux\bs\n"     → {CLI_STATUS}   (0x08과 0x7F는 한 글자 삭제)

/* cli_format_status: 설계 8장의 예시 값 */
CHECK(strcmp(buf, "state=BATTERY 12v=on bt=15210 v12=12030 v5=5012 vdda=3298 pg=0 chg=IDLE inhibit=0 fault=none\r\n") == 0);
```

`fault` 이름은 `none`, `12v_uv`, `12v_ov`, `watchdog`이다. `chg`는 `UNKNOWN`, `NO_BATTERY`, `CHARGING`, `DONE`, `IDLE`이다. ADC 무효일 때는 네 전압을 `-`로 쓴다(테스트 추가).

- [ ] **Step 2: 실패 확인** — Run: `Tests/run.sh` / Expected: 헤더가 없어 컴파일 실패
- [ ] **Step 3: 구현** — 명령은 소문자로 정확히 일치해야 한다
- [ ] **Step 4: 통과 확인** — Run: `Tests/run.sh` / Expected: 모두 PASS
- [ ] **Step 5: Commit** `git add -A && git commit -m "feat: add LED patterns and USB commands"`

---

### Task 5: I2C 레지스터 맵

**Files:**
- Create: `Core/Inc/status_regs.h`, `Core/Src/status_regs.c`
- Test: `Tests/test_status_regs.c`

**Interfaces:**
- Consumes: `pdb_types.h`
- Produces:

```c
#define STATUS_REGS_SIZE 20u
void status_regs_build(uint8_t out[STATUS_REGS_SIZE], const pdb_status_t *s);

typedef struct { uint8_t live[STATUS_REGS_SIZE], snap[STATUS_REGS_SIZE];
                 uint8_t reg; uint8_t pos; bool got_reg; } reg_port_t;
void    reg_port_init(reg_port_t *p);
void    reg_port_publish(reg_port_t *p, const uint8_t regs[STATUS_REGS_SIZE]); /* 인터럽트를 막고 호출 */
void    reg_port_begin_write(reg_port_t *p);
void    reg_port_write(reg_port_t *p, uint8_t byte);   /* 첫 바이트만 번호로 쓴다 */
void    reg_port_begin_read(reg_port_t *p);            /* live → snap 복사, pos = reg */
uint8_t reg_port_read(reg_port_t *p);                  /* 범위 밖은 0xFF, pos는 255에서 멈춤 */
```

- [ ] **Step 1: 실패하는 테스트 작성**

```c
/* build: state=BATTERY fault=12V_OV charge=DONE en_12v=1 pd_good=0 inhibit=1 adc_valid=1
   bt=15210 v12=12030 v5=5012 vdda=3298 retry=2 uptime=0x01020304 */
const uint8_t want[20] = { 0x50,0x01,0x03,0x02,0x03,0x0D, 0x6A,0x3B, 0xFE,0x2E, 0x94,0x13, 0xE2,0x0C,
                           0x02,0x00, 0x04,0x03,0x02,0x01 };
CHECK(memcmp(regs, want, 20) == 0);
/* adc_valid=0 → 0x06~0x0D가 모두 0xFF, FLAGS bit3 = 0 */

/* partial */    begin_write; write(0x06); begin_read; CHECK(read() == 0x6A && read() == 0x3B);
/* full */       begin_write; write(0x00); begin_read; 20번 읽어 want와 일치, 그 뒤 300번은 모두 0xFF
/* default */    init 직후 begin_read → 0x50
/* repeat */     0x02를 쓰고 3바이트 읽은 뒤, 쓰기 없이 begin_read → 다시 0x02의 값
/* extra_write */begin_write; write(0x02); write(0x99); begin_read → 0x02의 값
/* out_of_range*/write(0xF0); begin_read; → 0xFF
/* snapshot */   begin_read; 1바이트 읽기; publish(모두 0xAA); 나머지 19바이트는 이전 값
/* read_only */  어떤 쓰기를 해도 live 배열이 바뀌지 않음
```

- [ ] **Step 2: 실패 확인** — Run: `Tests/run.sh` / Expected: 헤더가 없어 컴파일 실패
- [ ] **Step 3: 구현** — 다중 바이트는 시프트로 하위 바이트부터 쓴다
- [ ] **Step 4: 통과 확인** — Run: `Tests/run.sh` / Expected: 모두 PASS
- [ ] **Step 5: Commit** `git add -A && git commit -m "feat: add I2C status register map"`

---

### Task 6: ADC, USB, 앱 연결

**Files:**
- Create: `Core/Inc/adc_monitor.h`, `Core/Src/adc_monitor.c`, `Core/Inc/usb_port.h`, `Core/Src/usb_port.c`, `Core/Inc/app.h`, `Core/Src/app.c`
- Modify: `Core/Src/main.c`, `USB_DEVICE/App/usbd_cdc_if.c` (`USER CODE` 구역)
- Test: `Tests/test_usb_port.c`

**Interfaces:**
- Consumes: Task 1~5의 모든 함수, `hadc1`, `hiwdg`, `CDC_Transmit_FS`, `hUsbDeviceFS`
- Produces:

```c
typedef struct { bool valid; uint16_t bt_mv, v12_mv, v5_mv, vdda_mv; } adc_reading_t;
void adc_monitor_task(uint32_t now);                     /* 5ms마다 변환 시작 */
void adc_monitor_get(uint32_t now, adc_reading_t *out);

typedef uint8_t (*usb_send_fn)(uint8_t *buf, uint16_t len); /* 0 = 전송 시작됨 */
void   usb_port_init(usb_send_fn send);
void   usb_port_rx_isr(const uint8_t *data, uint32_t len); /* 256바이트 링, 넘치면 버림 */
bool   usb_port_getc(char *ch);
bool   usb_port_write(const char *s, size_t n);            /* 1024바이트 링, 전부 안 들어가면 false로 버림 */
void   usb_port_task(void);                                /* send가 0을 주면 보낸 만큼 비움 */

void app_init(void);
void app_task(void);
```

- [ ] **Step 1: 실패하는 `usb_port` 테스트 작성** (HAL 없이 가짜 `send` 사용, `Tests/run.sh`의 모듈 목록에 `usb_port.c` 추가)

```c
/* blocked_host */ send가 항상 1(BUSY): 90바이트 write를 1000번 → 일부 true 뒤 계속 false, 매번 즉시 반환
                   이후 send가 0을 주면 task를 반복해 남은 데이터가 순서대로, 줄 중간이 잘리지 않고 나옴
/* stable_buf */   send에 넘긴 버퍼는 다음 send가 0을 줄 때까지 내용이 바뀌지 않음
/* rx_overflow */  300바이트 수신 → 앞의 255바이트 이상은 순서대로 읽히고 메모리 오류 없음
/* rx_wrap */      10바이트씩 100번 넣고 빼기 → 모두 일치
```

- [ ] **Step 2: 실패 확인 후 `usb_port.c` 구현** — Run: `Tests/run.sh` / Expected: 실패 → 구현 후 모두 PASS. 전송은 64바이트 전용 버퍼로 복사해 보낸다
- [ ] **Step 3: `adc_monitor.c` 구현**

- 5ms마다 `HAL_ADC_Stop_DMA` 후 `HAL_ADC_Start_DMA(&hadc1, buf, 4)`. `DMAContinuousRequests`가 꺼져 있어 매번 다시 시작해야 한다.
- `HAL_ADC_ConvCpltCallback`에서 4회 이동 평균용 버퍼에 넣고 시각을 기록한다.
- `valid`: 표본 4개 이상, 마지막 완료 후 100ms 미만, `adc_vdda_ok`. 교정값은 `*VREFINT_CAL_ADDR`(`stm32f4xx_ll_adc.h`).

- [ ] **Step 4: `app.c` 구현**

- `app_init`: `fault_guard_boot()` 결과와 `inhibit = !PDB_ENABLE_12V_OUTPUT`으로 `pm_init`. `usb_port_init(send)`의 `send`는 `hUsbDeviceFS.dev_state == USBD_STATE_CONFIGURED`이고 `pClassData != NULL`일 때만 `CDC_Transmit_FS`를 부르고, 아니면 1을 돌려준다.
- `HAL_GPIO_EXTI_Callback`: PB8·PB9 에지를 센다. PB8은 현재 Low일 때, 또는 직전 에지 이후 레벨이 같을 때(짧은 펄스를 놓친 경우) 하강 1회로 센다. 메인 루프는 인터럽트를 막고 값을 꺼낸 뒤 0으로 만든다.
- `app_task`: 10ms마다 ADC → `charger_update` → `pm_step` → PB10 출력 → `clear_wdt` 처리 → 상태 갱신 → `HAL_IWDG_Refresh`. **워치독 갱신은 이 경로에만 둔다.** 20ms마다 LED(켜짐 = `GPIO_PIN_RESET`). 매 루프 USB 수신, 명령 처리, `usb_port_task`.
- `PDB_ENABLE_12V_OUTPUT`이 0이면 `12v on`을 무시하고 `ERR 12v locked`로 답한다. 정상 명령은 `OK`, 오류는 `ERR unknown command`, `ERR range 100-10000`, `ERR line too long`.
- `uptime_s`는 1000ms마다 1씩 더해 ms 카운터가 돌아가도 이어지게 한다.

- [ ] **Step 5: 연결** — `main.c`의 `USER CODE 2`에 `app_init()`, `USER CODE 3`에 `app_task()`를 넣고 Task 1의 워치독 갱신을 지운다. `CDC_Receive_FS`에서 `USBD_CDC_ReceivePacket` 전에 `usb_port_rx_isr(Buf, *Len)`를 부른다
- [ ] **Step 6: 빌드와 테스트** — Run: `Tests/run.sh && Tools/build.sh` / Expected: 모두 PASS, 오류 0, 경고 0
- [ ] **Step 7: 12V 출력 경로가 하나인지 확인** — Run: `grep -rn 'EN_12V_Pin' Core/Src | grep -v MX_GPIO` / Expected: CubeMX 초기화를 빼면 쓰기는 `app.c` 한 곳
- [ ] **Step 8: 보드 확인** (사용자)

| 확인 | 기대 |
|---|---|
| USB만 연결, `status` | `state=USB_ONLY ... fault=none` |
| 배터리 대신 15V 전원 공급기(전류 제한 0.5A)를 BT에 연결 | `bt`, `v5`가 멀티미터와 2% 이내. 벗어나면 `GAIN_*` 조정 |
| PD만 / 배터리만 / 둘 다 / 둘 다 없음 | `pg`와 `chg`가 조합마다 맞게 바뀜. PD만일 때 `NO_BATTERY` |
| `stream 100` 후 터미널에서 출력을 읽지 않고 5분 | 다시 읽으면 `status` 응답, 그동안 리셋 없음 |

- [ ] **Step 9: Commit** `git add -A && git commit -m "feat: wire ADC, USB and application loop"`

---

### Task 7: I2C 슬레이브 드라이버

**Files:**
- Create: `Core/Inc/i2c_slave.h`, `Core/Src/i2c_slave.c`
- Modify: `Core/Src/stm32f4xx_it.c`, `Core/Src/app.c`

**Interfaces:**
- Consumes: `reg_port_*`, `status_regs_build`, `hi2c1`
- Produces: `void i2c_slave_init(void);` `void i2c_slave_publish(const pdb_status_t *s);` `void i2c_slave_task(uint32_t now);` `void i2c_slave_ev_irq(void);` `void i2c_slave_er_irq(void);`

HAL의 슬레이브 함수는 길이를 미리 정해야 하므로, 마스터가 읽을 길이를 정하는 이 방식에는 레지스터를 직접 다룬다. 초기화만 CubeMX 코드를 쓴다.

- [ ] **Step 1: 드라이버 구현**

- 초기화: `CR1`의 ACK, `CR2`의 ITEVTEN, ITBUFEN, ITERREN을 켠다.
- 이벤트: `SR1`을 한 번 읽고 다음 순서로 처리한다.
  1. `RXNE` → `reg_port_write(DR)`
  2. `STOPF` → `CR1`에 PE를 다시 써서 지우고 통신 종료로 표시
  3. `ADDR` → `SR2`를 읽어 지운다. TRA면 `begin_read`, 아니면 `begin_write`. 통신 시작 시각 기록
  4. `TXE`이고 송신 중 → `DR = reg_port_read()`
- `SR2`는 `ADDR`이 섰을 때만 읽는다. 그 외에 읽으면 주소 이벤트를 놓칠 수 있다.
- 오류: `AF`는 정상 종료로 보고 지운다. `BERR`, `ARLO`, `OVR`은 지우고 통신 종료로 표시한다.
- `i2c_slave_task`: 통신이 100ms 넘게 끝나지 않으면 인터럽트를 막고 `SWRST`를 켰다 끈 뒤 `HAL_I2C_Init`과 초기화를 다시 한다. 다시 초기화하기 전에 `hi2c1.State`를 `HAL_I2C_STATE_READY`로 둔다. 실패해도 `Error_Handler`를 부르지 않고 다음 주기에 다시 시도한다.
- `i2c_slave_publish`: 배열을 먼저 만들고, 복사하는 동안만 I2C 인터럽트를 막는다.

- [ ] **Step 2: 연결** — `I2C1_EV_IRQHandler`와 `I2C1_ER_IRQHandler`의 첫 `USER CODE` 구역에서 드라이버 함수를 부르고 `return`해 HAL 처리를 건너뛴다. `app_task`의 10ms 경로에서 `publish`, 매 루프 `task` 호출
- [ ] **Step 3: 빌드와 테스트** — Run: `Tests/run.sh && Tools/build.sh` / Expected: 모두 PASS, 오류 0, 경고 0
- [ ] **Step 4: 보드 확인** (사용자, 3.3V I2C 마스터를 J2의 GND, SCL, SDA에만 연결. 100kHz와 400kHz에서 각각)

| 확인 | 기대 |
|---|---|
| 주소 검색 | `0x67` 하나만 응답 |
| `0x00`부터 1바이트 | `0x50` |
| `0x06`부터 2바이트 | USB `status`의 `bt`와 같은 값 |
| `0x00`부터 20바이트를 10,000회 | 실패 0회, 첫 바이트는 항상 `0x50` |
| 32바이트 읽기 | 마지막 12바이트 `0xFF` |
| 읽는 중 마스터 전원을 끊고 다시 연결 | PDB 리셋 없이 다시 읽힘 |
| SDA를 GND에 5초 연결 | `status` 응답이 계속되고, 떼면 I2C 복구 |

- [ ] **Step 5: Commit** `git add -A && git commit -m "feat: add I2C slave status interface"`

---

### Task 8: 12V 활성화와 최종 시험

**Files:**
- Modify: `Core/Inc/board_config.h`
- Create: `README.md` (핀맵, 명령, I2C 레지스터 맵, 빌드와 굽기, 배터리를 먼저 연결하는 순서)

**Interfaces:** Consumes: 전체

- [ ] **Step 1: `PDB_ENABLE_12V_OUTPUT`을 `1`로 바꾸고 빌드** — Run: `Tests/run.sh && Tools/build.sh` / Expected: 모두 PASS, 오류 0, 경고 0
- [ ] **Step 2: 보드 확인** (사용자, 배터리 대신 전류 제한 전원 공급기, 12V 단자는 무부하로 시작)

| 확인 | 기대 |
|---|---|
| BT에 15V 인가 | 약 1.2초 뒤 12V 켜짐, 100ms 안에 10.8V 이상 (오실로스코프) |
| 15V → 13.0V | 약 2초 뒤 꺼짐, `LOW_BATT` |
| 13.0V → 14.1V | 약 3초 뒤 다시 켜짐 |
| 12V 켜진 채 PD를 꽂고 뽑기 | 12V가 끊기지 않음 |
| 12V 단자에 약 1A 부하 | 12V 유지, 전압 오차 2% 이내 |
| `12v off` → `12v on` | 바로 꺼짐 → 약 1초 뒤 켜짐 |
| 디버거로 PC를 잘못된 주소로 옮겨 HardFault 유발 | 12V 즉시 꺼짐, 약 1초 뒤 리셋 후 정상 시작 |
| 위 동작을 60초 안에 3회 반복 | `fault=watchdog`, 12V 꺼짐 유지, `fault clear`로 복구 |

HardFault 시험은 디버거를 멈추지 않은 상태로 진행한다. 멈추면 워치독도 멈추도록 설정되어 있다.

- [ ] **Step 3: 실제 배터리로 24시간 동작** — 사용자가 배터리를 연결하고, Mac에서 `stream 10000` 출력을 파일로 기록. 기대: 리셋 0회, `fault=none`
- [ ] **Step 4: Commit** `git add -A && git commit -m "feat: enable 12V output and document board"`
