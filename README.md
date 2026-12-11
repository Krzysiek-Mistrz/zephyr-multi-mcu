# projects

3 Zephyr apps 4 3 diff MCUs, all using my own [embedkit](https://github.com/Krzysiek-Mistrz/embedkit) lib. I wrote it 2 practice Zephyr again so its not perfect, but it builds & tested :)

```
STM32 nucleo_l476rg  <--USART1/UART2-->  ESP32 DevKitC  <--WiFi-->  MQTT broker
i.MX8M Plus M7 core  <--rpmsg-->  Linux (A53)  <--/dev/ttyRPMSG0-->  node_tool
```

| App | Board | What it does | What it shows |
|---|---|---|---|
| `stm32/sensors_node` | `nucleo_l476rg` | reads temp, button changes mode, led toggles, frames go over USART1 | devicetree overlay, threads, zbus, msgq, workqueue, PWM, sensor, NVS settings, shell, task watchdog |
| `esp32/gateway_node` | `esp32_devkitc/esp32/procpu` | frames from UART -> JSON -> MQTT & cmds from MQTT -> UART | WiFi, sockets, MQTT, events, reconnect |
| `imx8/rpmsg_node` | `imx8mp_evk/mimx8ml8/m7` | M7 talks 2 Linux over rpmsg using the same frames | OpenAMP, shared mem, mailbox, cache |

Architecture diagrams live in [docs/](docs): `architecture.puml`, `stm32_threads.puml`, `protocol.puml`.

## Layout

```
projects/                 <- west manifest repo & Zephyr module in 1
├── west.yml              which Zephyr (v4.4.2), hal modules & embedkit
├── zephyr/module.yml     tells Zephyr "this folder is a module"
├── Kconfig  CMakeLists.txt   module options (CONFIG_PRACTICE_*) & what 2 compile
├── include/projects/     proto.h link.h transport_uart.h
├── common/               proto.c link.c transport_uart.c  (shared by all apps)
├── drivers/ek_button/    out of tree driver, debounced w/ embedkit
├── dts/bindings/         binding of "embedkit,button" + vendor prefix
├── stm32/sensors_node/   app: src/ boards/ prj.conf Kconfig CMakeLists.txt
├── esp32/gateway_node/   app (secrets.conf = wifi, gitignored)
├── imx8/rpmsg_node/      app
├── tests/                ztest on native_sim (proto, button)
├── tools/                node_tool, PC/Linux side of the frames
└── docs/
```

embedkit is its own repo, `west update` clones it next 2 `projects/` -> listed in `west.yml`, so no submodule needed. If u wanna use ur local copy -> pass `-DEMBEDKIT_DIR=...`.

## Setup

```bash
uv venv --python 3.12 .venv && source .venv/bin/activate   # fish: activate.fish
uv pip install west
west init -m https://github.com/Krzysiek-Mistrz/zephyr-multi-mcu.git
west update --narrow -o=--depth=1                          # ~3 GB
uv pip install -r zephyr/scripts/requirements-base.txt -r zephyr/scripts/requirements-run-test.txt \
               -r zephyr/scripts/requirements-build-test.txt -r modules/hal/espressif/zephyr/requirements.txt
west sdk install --version 1.0.1 -t arm-zephyr-eabi xtensa-espressif_esp32_zephyr-elf
west blobs fetch hal_espressif
```

## Build, flash, test

```bash
west twister -T projects/tests -p native_sim/native/64
west build -p -b nucleo_l476rg projects/stm32/sensors_node -d build-stm32
west flash -d build-stm32 -r openocd && tio /dev/ttyACM0

cp projects/esp32/gateway_node/secrets.conf.example projects/esp32/gateway_node/secrets.conf   # TODO -> fill it 1st
west build -p -b esp32_devkitc/esp32/procpu projects/esp32/gateway_node -d build-esp
west flash -d build-esp

west build -p -b imx8mp_evk/mimx8ml8/m7 projects/imx8/rpmsg_node -d build-imx
```

Wiring STM32 <-> ESP32: PA9 -> GPIO26, PA10 <- GPIO25, GND-GND. STM32 alone: D8 <-> D2 (talks 2 itself).
STM32 shell: `node status | ping | remote 500 | period 1000 | hang` (hang = watchdog test).
i.MX8: load `zephyr.elf` via remoteproc, then `./node_tool /dev/ttyRPMSG0 500` (build `tools/` w/ cmake).
MQTT: telemetry goes 2 `projects/gateway_node/telemetry`, send `{"period_ms": 500}` 2 `projects/gateway_node/cmd`.

## How 2 start ur own app :)

Zephyr has no generator, u copy sth. The minimum is 3 files:

```
my_app/
├── CMakeLists.txt   find_package(Zephyr ...) + project(...) + target_sources(app PRIVATE src/main.c)
├── prj.conf         CONFIG_GPIO=y ...
└── src/main.c
```

1. copy a sample: `cp -r zephyr/samples/basic/blinky projects/stm32/my_app`
2. peek at what ur board already has: `zephyr/boards/<vendor>/<board>/<board>.dts`. **dont copy it**, `-b` finds it
3. hw changes go 2 `boards/<board>.overlay` (name = board name, `/` -> `_` when board has qualifiers, e.g. `imx8mp_evk_mimx8ml8_m7.overlay`). Only the *differences*, e.g. `&usart1 { status = "okay"; };`
4. board specific Kconfig 4 free: `boards/<board>.conf`
5. need embedkit stuff-> `CONFIG_PRACTICE_PROTO=y` / `CONFIG_PRACTICE_TRANSPORT_UART=y` in `prj.conf`
6. add `Kconfig` w/ `source "Kconfig.zephyr"` at the end
7. if stuck -> `west build -t menuconfig`, look at `build/zephyr/.config` & `build/zephyr/zephyr.dts`

## Notes

- `lib/` of embedkit has no Zephyr includes, all hw stuff (uart, rpmsg, gpio) is in this repo & only *fills* `transport_t`.
- ESP32 `uart2` default pins (16/17) r used by psram on wrover modules, thats why GPIO25/26.
- i.MX8 overlay has 2 match `reserved-memory` in the Linux dtb (0x55000000).

Built with ❤️ using C & MODIFIED MIT License @ Krzychu 2026