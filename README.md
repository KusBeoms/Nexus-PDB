# Nexus PDB 회로

EasyEDA Standard로 설계했으며 안정성을 우선시하여 설계하였다.

![USB](USB.png)
차동 쌍 라우팅


![SPACE](image.png)
빈공간의 GND VIA 및 GND PAD를 통한 EMS 설계

![CRYSTAL](image-1.png)
크리스탈과 MCU는 최대한 가깝게


# Nexus PDB 펌웨어

STM32F411CEU6로 12V 출력을 자동 제어하고, 전압과 충전 상태를 LED, USB, I2C로 알려 준다. PC가 없어도 동작한다.

자세한 설계: [설계 문서](docs/superpowers/specs/2026-12-13-nexus-pdb-firmware-design.md)

## 사용 전 확인

- **배터리를 먼저 연결하고 PD를 꽂는다.** CN3704는 충전 중에 배터리를 연결하면 안 된다.
- 보호회로가 있는 4셀 배터리를 쓴다. 12V가 꺼져도 5V 출력은 계속 배터리를 쓴다.
- 배터리 과열을 감지하지 못한다(TEMP가 고정 저항이다).

## 12V 출력 조건

| | 조건 |
|---|---|
| 켜짐 | PD가 정상이거나 배터리가 13.2V 이상인 상태가 1초 유지 |
| 꺼짐 (배터리만 사용 중) | 13.2V 미만 2초 또는 12.0V 미만 100ms. 14.0V 이상이 2초 유지되면 다시 허용 |
| 꺼짐 (12V 출력 이상) | 10.8V 미만 50ms이면 재시도, 연속 3회면 `FAULT`. 13.2V 초과 20ms이면 바로 `FAULT` |

`FAULT`는 `fault clear` 명령, RESET 버튼, 전원 재투입으로만 풀린다.
기준값은 모두 [board_config.h](Core/Inc/board_config.h)에 있다. `PDB_ENABLE_12V_OUTPUT`이 `0`이면 12V가 켜지지 않는다.

## 보드 확인 상태 (2026-12-13)

- 확인함: PD 20V 입력, 12V와 5V 전압(멀티미터와 비교), 12V 자동 켜짐과 끄기/켜기(무부하), USB 명령, Mac 잠자기(31초) 뒤 USB 복귀
- **아직 확인하지 않음:** BT 전압 정확도, 배터리 저전압 차단, 충전, 12V 부하, I2C
- 배터리를 처음 쓰기 전에 BT 단자를 멀티미터로 재서 `status`의 `bt`와 비교한다. 2% 넘게 다르면 `GAIN_BT`를 고친다.

## LED

| LED | 표시 | 의미 |
|---|---|---|
| PB0 (12V) | 켜짐 / 꺼짐 | 12V 켜짐 / 꺼짐 |
| | 1Hz 점멸 | `12v off`로 차단됨 |
| | 5Hz 점멸 | `FAULT` |
| PB1 (전원) | 켜짐 | PD 사용 중 |
| | 1Hz 점멸 | PD 사용, 충전 중 |
| | 3초마다 1번 / 2번 | 배터리 사용 / 배터리 저전압 |

## USB 명령

"USB" 커넥터를 PC에 연결하면 시리얼 포트(macOS는 `/dev/cu.usbmodem*`)가 생긴다. 한 줄에 명령 하나를 보낸다.

| 명령 | 동작 |
|---|---|
| `status` | 현재 상태 한 줄 |
| `12v on` / `12v off` | 차단 해제 / 차단. `12v on`도 위의 켜짐 조건을 따른다. 차단은 RESET 버튼이나 전원 재투입으로도 풀리고, 워치독 리셋에서는 유지된다 |
| `fault clear` | `FAULT` 해제 |
| `stream <100-10000>` / `stream off` | 주기 출력(ms) / 중지 |
| `version`, `help` | 버전, 명령 목록 |

```text
state=BATTERY 12v=on bt=15210 v12=12030 v5=5012 vdda=3298 pg=0 chg=IDLE inhibit=0 fault=none
```

전압은 mV이고, 측정할 수 없으면 `-`로 나온다. `chg=NO_BATTERY`일 때의 `bt`는 충전기가 만든 전압이다.

## I2C

7비트 주소 `0x67`, 슬레이브 전용, 읽기 전용, 100kHz와 400kHz. 마스터는 clock stretching을 지원해야 한다.
자체 전원이 있는 3.3V 마스터는 J2의 GND, SCL, SDA만 연결한다.

레지스터 번호 1바이트를 쓰고 원하는 길이만큼 읽는다. 2바이트 이상은 하위 바이트가 먼저다.

```text
배터리 전압만: S 0x67+W 0x06 Sr 0x67+R [2바이트] P
전체:          S 0x67+W 0x00 Sr 0x67+R [20바이트] P
```

| 번호 | 크기 | 내용 |
|---|---|---|
| 0x00 | 1 | 장치 ID, 항상 `0x50` |
| 0x01 | 1 | 레지스터 맵 버전, `1` |
| 0x02 | 1 | 상태: 0 INIT, 1 USB_ONLY, 2 PD, 3 BATTERY, 4 LOW_BATT, 5 FAULT |
| 0x03 | 1 | 오류: 0 없음, 1 12V 저전압, 2 12V 과전압, 3 워치독 반복 |
| 0x04 | 1 | 충전: 0 UNKNOWN, 1 NO_BATTERY, 2 CHARGING, 3 DONE, 4 IDLE |
| 0x05 | 1 | bit0 12V 켜짐, bit1 PD 정상, bit2 사용자 차단, bit3 전압 유효 |
| 0x06 | 2 | 배터리 전압(mV) |
| 0x08 | 2 | 12V 출력(mV) |
| 0x0A | 2 | 5V 출력(mV) |
| 0x0C | 2 | MCU 전원(mV) |
| 0x0E | 1 | 12V 연속 실패 횟수 |
| 0x0F | 1 | 예약, 0 |
| 0x10 | 4 | 부팅 후 시간(초) |

전압이 유효하지 않으면 네 값이 모두 `0xFFFF`이고, 범위를 넘어 읽으면 `0xFF`가 나온다.

## 핀

| 핀 | 용도 |
|---|---|
| PA0, PA1, PA2 | 배터리, 12V, 5V 전압 측정 |
| PB0, PB1 | LED (Low = 켜짐) |
| PB6, PB7 | I2C SCL, SDA |
| PB8, PB9 | 충전 중, 충전 완료 (Low = 해당) |
| PB10 | 12V_EN (High = 켜짐) |
| PB14 | PD 정상 (Low = 정상) |
| PA11, PA12 | USB |
| PA13, PA14 | SWD |

## 빌드와 굽기

STM32CubeIDE 2.3.0이 필요하다(macOS).

```bash
Tests/run.sh       # 판단 로직 테스트 (보드 불필요)
Tools/build.sh     # Debug/NexusPDB.elf 생성
Tools/flash.sh     # USB로 굽기. SWD는 Tools/flash.sh swd
```

USB로 구울 때는 BOOT0를 누른 채 RESET을 눌렀다 떼고 BOOT0를 놓는다. 다 구우면 RESET을 한 번 누른다.

핀이나 클럭은 `NexusPDB.ioc`에서 바꾸고 `Tools/generate.sh`를 실행한다(STM32CubeMX 6.18.1). 생성된 파일은 `USER CODE` 구역만 수정한다.
