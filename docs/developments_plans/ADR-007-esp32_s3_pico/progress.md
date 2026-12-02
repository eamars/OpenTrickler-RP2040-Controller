# ADR-007: progress

## Gate 1: the board, before any code of ours

Approved 2026-11-29 with the ADR ("Approve."). Built and run the same day on the branch `adr007_gate1`. **Passed:** every pin of the controller's map works on the ESP32-S3-Pico in the V2.1 controller's socket, GPIO33 to 37 among them, and nothing on the module or the controller stands in the way of the firmware.

The bench, by the owner's word that day: the module in the full set-up ("On the full OpenTrickler setup. It should have access to everything right now."), no logic analyser ("use the chip's own"), Waveshare's schematic downloaded.

### On paper

**The V2.1 controller** (`RaspberryPi-Pico-Motor-Expansion-Board/archive/motor_expansion_board_v2/pcb`, its netlist exported by KiCad 10's `kicad-cli` and read by a script):
- The Pico's pins 35 (ADC_VREF), 37 (3V3_EN) and 40 (VBUS) are not connected. So GPIO10, at pin 35 on this module, is free.
- VSYS (pin 39) takes the board's own 5 V. The board takes 3V3 (pin 36) from the module for the two drivers' VIO, the CAT24C256, the MAX3232, three LEDs and the EEPROM's two pull-ups: some 15 mA, reckoned from the parts, not measured.
- RUN (pin 30) goes to the board's reset button.
- STEP, DIR and EN go straight to the StepStick sockets: no pull on the board.
- The EEPROM's SDA and SCL have 10k to 3V3 (R5, R6); its WP and address pins are grounded.
- The servos, PWM3's strip and the NeoPixels go through 74LVC1G125 buffers, each input held to ground by 4.7k (R13 to R16).
- The TMC line: TX through 1k (R1) to RX and both sockets' PDN_UART.
- The scale's lines go through the MAX3232, each with an LED to 3V3 through 1k.

**The module** (Waveshare's `ESP32-S3-Pico-Schematics.pdf`, downloaded at the owner's word):
- **USB's VBUS reaches VSYS through a Schottky diode** (D1, MBR230LSFT1G): the controller's 5 V on VSYS cannot reach the PC, as with a Pico. The header's VBUS pin is USB's own VBUS, which V2.1 leaves unconnected.
- 3V3 comes from an MP28164 buck-boost on VSYS, rated 2 A, switched by 3V3_EN (100k to VSYS).
- RUN is the S3's CHIP_PU, so the controller's reset button resets the S3.
- **GPIO33 to 37 go to the header only.** The PSRAM is inside the chip. Waveshare's page says they are "used for the Octal PSRAM"; the schematic and the chip (an S3R2, quad) say otherwise, and the board shows it (below).
- The CH343 is on UART0 (GPIO43 and 44, not on the header), with the usual two-transistor reset on EN and GPIO0 from its DTR and RTS. GPIO19 and 20 go to the CH334 hub's second port.
- GPIO3 reads USB's VBUS through a divider (not on the header). GPIO21 feeds the WS2812 through R19 (10k).

**A driver module:** Mellow's Fly-2209 (its schematic in the V3 repository, `references/vendor`) pulls ENN up by 20k, so a driver like it is off until a firmware enables it. The bench's modules are not identified; the board shows they do the same (below).

### On the board

**The chip, read only** (esptool 5.6.0 `flash-id`, `espefuse summary`, before approval at the owner's word): ESP32-S3 (QFN56) v0.2; 2 MB of PSRAM, AP Memory's 3.3 V part, in the package; a W25Q128 of 16 MB on quad lines at 3.3 V; MAC `d0:cf:13:51:18:a4`; no secure boot, no flash encryption, JTAG to the USB.

**The pin test**, `tools/esp32s3_pin_check` (an ESP-IDF v6.1 project of its own, outside `src/`), written over Waveshare's demo through COM10 and read on COM9. For each of the 27 pins of the map:
- the state the start left it in, read before the test touches it;
- 50 reads under the chip's pull-up and 50 under its pull-down, 1 ms apart after 20 ms to settle, counting those that go against the pull;
- on a pin the firmware drives, a 10 µs drive high and low, read back.

The motors' EN pins are driven high (the drivers off) and their STEP pins low before anything else, and an EN pin is never pulled or driven low.

Then GPIO33 to 37 are taken as plain pins, SDA is toggled with SCL held low (no I2C start can form), and the PSRAM, set up as quad, is written and read back whole, four times. The verdict judges each pin against what the netlist says it should read where the module sits (the socket is told by the EEPROM's pull-ups).

**Five runs in a row, the chip restarted before each: `@verdict PASS place=socket pins_ok=27/27 psram=whole`.** The PSRAM: 2,048 KB found, 8,064 KB written and read back, 0 errors, while SDA toggled 243,976 times. The last run's pins:

| GPIO | Signal | At start | Under pull-up, low | Under pull-down, high | Driven high, low | Found | Expected |
|---|---|---|---|---|---|---|---|
| 11 | scale_tx | input, 1 | 0/50 | 0/50 | 1, 0 | free | free |
| 12 | scale_rx | input, 1 | 8/50 | 44/50 | - | driven | driven (the MAX3232) |
| 13 | coarse_dir | input, 0 | 0/50 | 0/50 | 1, 0 | free | free |
| 14 | coarse_step | input, 0 | 0/50 | 0/50 | 1, 0 | free | free |
| 17 | coarse_en | input, 1 | - | - | 1, - | any | not pull-tested |
| 15 | tmc_tx | input off | 50/50 | 0/50 | 1, 0 | low | low (PDN_UART pulls) |
| 16 | tmc_rx | input off | 50/50 | 0/50 | - | low | low (PDN_UART pulls) |
| 18 | fine_dir | input, 0 | 0/50 | 0/50 | 1, 0 | free | free |
| 33 | fine_step | input, 0 | 0/50 | 0/50 | 1, 0 | free | free |
| 34 | fine_en | input, 1 | - | - | 1, - | any | not pull-tested |
| 35 | eeprom_sda | input, 1 | 0/50 | 50/50 | 1, 0 | high | high (R5 10k) |
| 36 | eeprom_scl | input, 1 | 0/50 | 50/50 | 1, 0 | high | high (R6 10k) |
| 37 | button_rst | input, 1 | 0/50 | 0/50 | - | free | free |
| 38 | neopixel | input, 0 | 50/50 | 0/50 | 1, 0 | low | low (R16 4.7k) |
| 40 | encoder_a | input, 0 | 0/50 | 0/50 | - | free | free |
| 39 | encoder_b | input, 1 | 0/50 | 0/50 | - | free | free |
| 41 | display_cs | input, 0 | 0/50 | 0/50 | 1, 0 | free | free |
| 1 | display_sck | input, 0 | 0/50 | 0/50 | 1, 0 | free | free |
| 2 | display_mosi | input, 0 | 0/50 | 0/50 | 1, 0 | free | free |
| 4 | display_a0 | input off | 0/50 | 0/50 | 1, 0 | free | free |
| 5 | display_reset | input off | 0/50 | 0/50 | 1, 0 | free | free |
| 6 | encoder_button | input off | 0/50 | 0/50 | - | free | free |
| 7 | servo0 | input off | 50/50 | 0/50 | 1, 0 | low | low (R14 4.7k) |
| 8 | servo1 | input off | 50/50 | 0/50 | 1, 0 | low | low (R13 4.7k) |
| 9 | led_pwm3 | input, 0 | 50/50 | 0/50 | 1, 0 | low | low (R15 4.7k) |
| 10 | pico_adc_vref | input, 0 | 0/50 | 0/50 | - | free | free |
| 21 | module_led | input off | 0/50 | 28/50 | 1, 0 | driven | not judged (R19, weak) |

"At start": every pin of the map was a plain GPIO (IO_MUX function 0), with no pull and its output off, as the ROM, the bootloader and ESP-IDF's start left it.

### What it found

1. **GPIO33 to 37 are free on this module.** Taken as plain pins, driven and pulled, with the quad PSRAM whole through it all. The fine motor's STEP and EN, the EEPROM and the reset button can stay where the Pico socket puts them. ADR-007's first question is answered: the port goes on with this module and this controller.
2. **From power-on until a firmware takes them, the S3's STEP and DIR pins float.** Nothing on the chip, the controller or the driver modules holds them: they follow both of the chip's pulls. EN reads high from the start, held there by the driver modules, so the drivers are off while STEP floats, and no motor can move. On the Pico the chip's own pull-downs hold STEP low, so a driver module without an EN pull-up would matter only on the S3. **For gate 4: the platform takes the motor pins first at the start, EN high and STEP low, as early as ESP-IDF allows.** How long the window lasts was not measured: there is no instrument, and the chip's own timer starts after the bootloader.
3. **The 12864's reset button (GPIO37) and its display's reset (GPIO5) each carry a capacitor and no pull.** The chip's pull takes some milliseconds to move them: after 1 ms a read gave the old level, after 20 ms the new. This is why the first runs, settled 1 ms, disagreed with each other. The firmware pulls the button up, as on the Pico.
4. **The scale's RX is driven by the MAX3232:** the A&D's frames read against both pulls. Judged as driven, not by a level.
5. **GPIO21, the module's LED, has only a weak pull-up** through R19: under the chip's pull-down it reads either way. Its drive test passes, which is what an output needs.
6. **The ports.**
   - **COM9** is the S3's own USB. Its USB serial number is the chip's MAC, `D0:CF:13:51:18:A4`, so a tool finds the unit by it (T3). It goes away while the chip restarts and is back within 0.3 s; a reader must wait for it and open it again (T2).
   - **COM10** is the CH343, serial number `5AF6112916`. esptool restarts the chip through its RTS.
   - **Opening either with DTR and RTS low does not restart the chip:** its uptime ran on across each opening (15.5 s over a 16.1 s gap for COM9, 10.3 s over 7.2 s for COM10).
   - The other ESP32-S3 on this PC is COM14 (`D0:CF:13:51:23:1C`) and COM15 (`5AF6113037`), not touched.
7. **Memory at a bare ESP-IDF program's start:** internal RAM free 394,292 bytes, the largest piece 327,680; PSRAM free 2,095,000.
8. **The flash's size as ESP-IDF tells it:** the chip's 16,384 KB, the program header's 2,048 KB. ESP-IDF works to the header's, so the firmware asks the chip for its real size (M1: `esp_flash_get_physical_size`).
9. **ESP-IDF v6.1 on this PC:** its `export.ps1` looks for a Python 3.12 environment, and this installation has 3.11's (`C:/workspace/esp/tools/python_env/idf6.1_py3.11_env`). Set `IDF_TOOLS_PATH=C:\workspace\esp\tools` and `IDF_PYTHON_ENV_PATH` to that folder before it. Gate 2 puts the version and the paths in `toolchain.env` and the set-up scripts.

### Requirements shown

- **F7, in part:** the motor pins' state from the start, read by the chip at its program's start (no instrument, the owner's word); the drivers off throughout, by their modules. Gate 4 shows it with the firmware.
- **M2's kind:** the PSRAM set up as quad at build time, found and whole on this module.
- **T3:** the unit's console found by the chip's MAC, its USB serial number.

The module is left running the pin test: the drivers' EN held high, STEP low, every other pin an input with no pull.

## Gate 2: the tree built by ESP-IDF, to the console

Approved 2026-11-29 ("Approve gate 2"). Built the same day on the branch `adr007_gate2`, from `adr007_gate1`.

### The owner's words, on the way

**No Pico, and the Pico's images binary identical** (asked for the Pico run P4 planned): "No. For ADR-017, no Pico until the final sign off of the plan. Before that, you shall make sure the Pico W/2W builds are binary identical, with exception of any bug you noticed, or update of dependencies. For dependency update, you shall provide your justification stating why and how. I'm leaning towards no update unless absolutely necessary." ("ADR-017" read as ADR-007.)

**The ESP32 first, compliance last:** "you shall prioritize on ESP32 port, no worry about Pico builds (in fact, don't build for Pico until the end of the ADR-017). Bottleline: You will not spend any time or token on polishing the software, until you have the full functional ESP32 build. Code cleanup and other compliance work shall be left until the end of the ADR." So from here: no Pico build until the ADR's end, where the Pico images are compared byte for byte with main's (`tools/image_compare.py`) and the Pico runs come with the final sign-off. The release's five builds from main's tree were made (`build_adr007/rel_base`) before this word came; the gate's were not.

**ESP-IDF v6.1 kept, with mbedTLS 4.1** (asked before any code, as it changed the approved version's cost): v6.1 carries mbedTLS 4.1, the Pico SDK 3.6.6, and mbedTLS 4 made private the calls our three users make (SHA-256, CTR-DRBG, entropy). v5.5.2, also installed, carries 3.6.5. The owner: "v6.1, as approved". So each of the three keeps its 3.6 lines as they were and has a 4.x branch through PSA (`#if MBEDTLS_VERSION_MAJOR < 4`), to go when the Pico SDK's mbedTLS is 4 too: the update's download check (`update.c`), the unit's id (`unit_id.c`) and the TLS client's random numbers (`https_client.c`).

### What was built

**One tree, two builds** (B1):
- The root `CMakeLists.txt` hands an `idf.py` run (`ESP_PLATFORM`) to `cmake/ot_idf_project.cmake`, then calls `project()` itself: ESP-IDF takes the project's folder from the file that calls it.
- **ESP-IDF reads a component's build file twice**, the first time in a script of its own (`tools/cmake/scripts/component_get_requirements.cmake`), where only its own calls exist. So each module of the board's list is a component through a wrapper the project writes into the build folder: it defines `ot_module` (`cmake/ot_module_idf.cmake`) and includes the module's own build file. `ot_module` is a macro there, so the first pass's `idf_component_register` returns from the module's file as it would from a component's own.
- The macro passes the five arguments on, the module's paths made absolute; it takes our own names out of the requirements (`version`, `features`, `board`) and links them as targets; every module is linked whole (`WHOLE_ARCHIVE`); FreeRTOS's headers are given by their bare names to a module that requires `freertos` (ESP-IDF gives them as `freertos/<name>.h`; the Pico's 98 includes stay as they are); our code is at `-O0`, as on the Pico, its warnings not made errors.
- **The modules' build files are as they were**, but for three that name their own target after the call (`target_sources`, `target_include_directories`): they say `${OT_MODULE_TARGET}`, which each branch of `ot_module` sets.
- LVGL is ours, as `base.cmake` builds it for the Pico (its sources, the view's `lv_conf.h`, `-Os`), through a wrapper too.
- The test builds' switches moved from the root `CMakeLists.txt` into `cmake/ot_test_builds.cmake`, and the base build's module list from `base.cmake` into `boards/common/base_modules.cmake`: both builds read them. `ot_board_resolve` hands back the features' definitions, which ESP-IDF gives every component.

**`src/boards/esp32s3_pico`:**
- the base build with `platform/esp32s3` in place of `platform/rp2`;
- its pin map, the Pico's names on the S3's pins (ADR-007's table, checked in gate 1);
- its `sdkconfig.defaults`: quad PSRAM, its size found at start; the console on the S3's own USB; 240 MHz, the flash on QIO; FreeRTOS at 1000 Hz with the stack canary and the tasks' table, as the Pico's `FreeRTOSConfig.h` has them; lwIP's counts on; no Bluetooth;
- its partition table: two slots of 4 MB at 0x20000 and 0x420000 (M4), `nvs`, `otadata` and `phy_init` before them; the image's header says 16 MB, the table's need.

**`src/platform/esp32s3`:**
- the system (`chip.h`): ESP-IDF's timer and restart; random numbers; the console on the S3's own USB through ESP-IDF's driver;
- **the chip's id is the flash's 64-bit unique id**, as the RP chips' is, not the MAC: the S3 sends its MAC on the air as its hotspot's address, and the hotspot's key is made from this id (`unit_id.c`);
- the RTOS's port: a task's stack in bytes as given, one `portMUX` for every critical section; and the start-up's own start of the scheduler, which ESP-IDF has started before `app_main`: the linker wraps `vTaskStartScheduler`, ESP-IDF's own call going through and the start-up's ending its task, so `app.c` is as it was;
- every other interface answers as a part that is not there, said once at the start with the gate that brings it (`absent_esp32s3.c`);
- `components/esp_driver_usb_serial_jtag`: ESP-IDF v6.1's own component with the one change the Open Weapon Mount Computer found (its README).

**Shared code, the least ESP-IDF needs** (P5), each a file the Pico builds, each giving the Pico the same instructions as before (no `__LINE__` reaches these files' code):
- `system_board_name()` returns the board's folder's name, given by its build (`OT_BOARD_NAME`, the same string literal on a Pico); it read the Pico SDK's chip before (ADR-006's review);
- `net` and `GET /api/v1/debug` read lwIP's counts as before where lwIP keeps them (`MEM_STATS`, `MEMP_STATS`: the Pico's), and say "uncounted" (`null` in the API) where it keeps none, never a zero: ESP-IDF's lwIP takes its memory from the system heap;
- `motors.h`'s three `uint` (a name the Pico SDK's headers give) are `unsigned int`, the same type;
- the HTTP server's guard on `errno` holds only for a lwIP with an `errno` of its own (`LWIP_PROVIDE_ERRNO`, the Pico's, seen on its compile line): ESP-IDF's sockets set newlib's;
- the three mbedTLS users (above).

**`tools/remote_control`:** `rc_run.py --board esp32s3_pico --mac <MAC>` (`esp_link.py`):
- the console on the S3's own USB, found by its USB serial number, opened again when the chip restarts;
- `flash` as a full install by esptool on the same port (the whole flash erased, the four images of the build's `flash_args` each verified, then the unit's version checked);
- `reset` through its RTS. **Windows' `usbser.sys` sends the lines only when DTR is written too:** an RTS alone did not reset the chip (`up=12` after it), and with DTR written again, as esptool does it, it does (`up=0`);
- ESP-IDF's panic, abort, assert, stack and watchdog lines are failures;
- a command that needs the probe (`pulses`, `slot_trial`, a power cut, the STEP pins sampled) says so on it.

**`tools/module_graph.py`:** a chip's side of the platform may require its own SDK's components; no file outside `platform/` and `boards/` includes ESP-IDF's own headers (`esp_*.h`, `driver/`, `hal/`, `soc/`, `rom/`, `freertos/`, `sdkconfig.h`).

**The toolchain** (B2): `ESP_IDF=v6.1` in `toolchain.env`; `configure_idf.ps1` finds that version where Espressif's installer put it (`-ToolsPath`, `IDF_TOOLS_PATH`, ESP-IDF's and its installer's default folders), with its own Python environment, and stops saying where it looked when it finds none; `build_esp32s3_pico.ps1` configures afresh and builds; CI's job `esp32s3_pico` builds in Espressif's container of that tag and checks the stored records against the Pico W's image.

### The proofs on the PC

- **The image links:** `app.bin` 937,456 bytes, 22% of its 4 MB slot (the Pico W's is some 940 KB). With the network, TLS and mDNS still to come in gates 5 and 6, the slot keeps its room: the size held (M4). ESP-IDF's `-Wextra` prints 51 warnings on our code that the Pico's `-Wall` does not; warnings, not errors.
- **E2: every stored record laid out byte for byte as the Pico's compiler lays it.** `tests/release_records.py --elf <Pico W> --elf <Pico 2 W> --elf <ESP32-S3>`: `VERDICT PASS`. All 26 records read from each image's DWARF, each field where it lay at v1.21 and v2.0.0, nothing in a floor's tail padding, and the three layouts the same.
- **F2:** `tools/module_graph.py` `VERDICT PASS` with its rules for ESP-IDF.
- **P4: the Pico images binary identical to main's** (the owner's rule, below). Main's tree built from a local branch of empty commits (`adr007_cmp_base`), so both versions read `2.0.0-11`, and the gate's head, each board in `build_adr007/`, compared by `tools/image_compare.py`: `VERDICT PASS` on both. The Pico 2 W's `app.bin` (957,484 bytes) differs in 39 bytes, the Pico W's (971,964) in 40: the commit's 8 characters and the 32-byte SHA-256 seal, nothing else; the Pico W's bootloader and the Pico 2 W's partition table the same byte for byte. The gate's first build had changed both images (the scheduler's start through a new call, the net counts behind a new one): taken back for the wrap and the preprocessor branches above.
- `tests/host_test.py`, `tests/features_check.py --final`: `VERDICT PASS`.

### On the board

In the controller's socket, the owner's full set-up: this image drives no pin, every part but the system, the console and the RTOS answering as not there.

- **The start runs through.** ESP-IDF's start (240 MHz, the PSRAM's 2,048 KB tested and added to the heap, the flash a Winbond), then ours: "Chip: ESP32-S3, flash 16384 KB, PSRAM 2048 KB, internal RAM free 326004 bytes" (M1); each part not there said once with its gate; and the firmware's own fail-early paths, as on a Pico missing the part: the EEPROM not answering (every module on its defaults, the chip left as it is), "the radio did not start: the unit goes on without the network", the step pulses and the drivers refused, the servo gate refused; then `@hello remote control ready`.
- **The console answers.** `state`: `board=esp32s3_pico`, `id=894B406D` (from the flash's unique id), `weight=nan` (where the Pico W's float code gives `inf`), `drivers=absent,absent`. `stats`: 311,216 bytes of heap free, `eeprom_kb=0`. `net`: every count `uncounted`.
- **`rc_run.py --board esp32s3_pico --mac D0:CF:13:51:18:A4`:** `flash` `VERDICT PASS` (51.9 s, most of it the whole flash's erase), `send "state" "stats tasks" "net"` `VERDICT PASS`, `reset` `VERDICT PASS` (`up=0` after it).
- **The S3 takes more stack than the Pico for the same code** (Xtensa's register windows, at `-O0`). `stats tasks` with no part running: the motors' task 288 bytes left of 1,024, the servo gate's 208 of 1,024, the menu's 724 of 5,120 before it draws anything (the Pico's menu used 3,784 through `reach`). Nothing overflowed (the canary is on), but the stacks are the Pico's sizes, and gates 3 and 4 run the parts that use them. **For gate 3: each stack measured with its part running, and the S3's port given what that shows** (a measure, not a guess).

## Gate 3: the unit at rest: storage, the screen, the controls, the LEDs

The owner, 2026-11-29: "Continue to gate 3". Built the same day on `adr007_gate2`, in the V2.1 controller's socket.

### What was built

`src/platform/esp32s3`, four interfaces moved out of `absent_esp32s3.c` into their own files, on ESP-IDF's drivers:
- **the pins** (`chip_gpio_esp32s3.c`): an output's level set before its output is turned on, its input kept on so a read gives its level; the edges by ESP-IDF's per-pin interrupt service, installed once (installed again it logs an error);
- **the I2C** (`chip_i2c_esp32s3.c`): the I2C master driver, a device handle made for an address the first time it is spoken to; each call given its bytes times the header's limit for one, as the header says ESP-IDF's calls take it;
- **the SPI** (`chip_spi_esp32s3.c`): SPI2 with no DMA, a write sent in pieces of the bus's own 64 bytes, each waited for, so the call returns with its last bit out and its bytes may lie in flash;
- **the LED strips** (`chip_leds_esp32s3.c`): an RMT channel a strip, the bits timed as `ws2812.pio`'s. The interface puts one LED at a time, as the PIO's queue takes them; an RMT transmission is a whole frame, and a gap of a few microseconds between two latches the strip mid-frame. So a strip's LEDs are gathered and sent as one frame, its latch after it, once no LED has been put for 1 ms (a timer): the puts of one update come back to back.
- **Each task's stack is the Pico's size times two** on the S3 (`rtos_port_esp32s3.c`), to measure each with its part running; each is set from what that shows at the ADR's end.

**The board's LED moves to gate 5:** its one caller is the network's task (`chip_net_led`), which does not run until the radio does.

`rc_run.py settings --console`: the stored settings copied through the console's `setting`, for a unit with no network, kept and compared as the web's copy is (`saved` not compared: the console does not give it).

The image: 1,011,744 bytes, 24% of its slot.

### On the board

- **E3, its first part: the ESP32 reads what the Pico 2 W left.** Every record read at the start ("read"), none written. `settings --console --compare` against the Pico 2 W's last copy (`logs/rc/settings/20261129_014233_settings`, 2.0.0-1): `VERDICT PASS`, 205 fields of 25 resources the same. Against the Pico W's copy 67 differ, so the check tells boards apart: this is the Pico 2 W's controller, and `eeprom_kb=32` (its 256 kbit chip). The update's note at 12 KB was left as it was (E6 is gate 6's).
- **F4, the screens: drawn as the Pico 2 W's, pixel for pixel, but for what later gates bring.** `menu_tour --compare tests/menu_baseline/pico2_w` fails on 16 pages; each was looked at:
  - every title lacks the Wi-Fi mark (640 pixels a page): no network until gate 5. Twelve pages differ in nothing else;
  - the main page and `start_faults`: "No coarse driver" and "Faults at the start", the motor drivers, gate 4;
  - Charge and Calibration › Powder: the data the controller holds now. The Pico 2 W's Load 1 became 30 with the eighth powder after its baseline was saved (2026-11-28), as its own copy of this morning says. Its next tour differs there too: those two pictures are saved again with the Pico at the ADR's end, once that is seen to be all;
  - Wi-Fi, Firmware and Scale are not judged (an address, the version, a reading).
- **`reach`: every element of every page and choice reached by turning.** Its two failures are the charge's screens: the charge is refused ("a motor driver is not OK: No coarse driver"), gate 4. Run with `--no-cup-check`: no step pulses and no serial port on this image, so no motor can turn and no scale reads.
- **ADR-017's storage faults, as on the Pico:**
  - `RC_TEST_EEPROM_ABSENT`: every record "the EEPROM does not answer: its defaults run, the chip left as it is"; the main menu opening on "Faults at the start", its notes "Settings memory: It does not answer..."; a save refused ("the EEPROM did not take it"). The charge's and the calibration's `no_storage` refusal is not seen yet: the missing drivers refuse them first (gate 4);
  - `RC_TEST_RECORD_DAMAGED`: "0x1400 damaged: no record at any size, the same on two reads: its defaults run, the chip left as it is"; the notice "Settings not read: Charge: damaged"; the charge's settings `saved=false`;
  - `RC_TEST_SAVE_CUT`: the first powder renamed and stored, the save cut after three pages by a restart; the next start finished it from the spare slot and the new name was read. **The test's hook cut that start's own save too**, and the start after read the record whole: the hook tells the start's save from a person's by the scheduler not yet running, which holds on the RP chips and not on ESP-IDF, where the start runs in a task. The product did as it should; the hook is fixed at the ADR's end (a test build's code in a shared file). The name put back and stored from the ESP32, and the settings compared again with the Pico 2 W's copy: `VERDICT PASS`, 205 of 205. A save on the ESP32 so went through the spare slot whole.
- **The stacks, every page drawn** (`stats tasks` after a tour): the menu's task used 4,488 bytes of its 10,240 (the Pico's 5,120 would leave 632; the Pico's menu used 3,784 through `reach`); the motors' task 800 of 2,048 with no motor; the jobs' 750 of 8,192. ESP-IDF's own `ipc0` has 372 bytes left of its own size. LVGL's heap at most 12,256 bytes of its 14 KB; a frame drawn in 11 ms and sent in 3.1 ms.
- **The owner's check, at the unit:** the panel and the knob "seem fine" (the panel showing the menu, the knob turning and pressing through it). The knob's two LEDs looked wrong at their stored colour, #0f0f0f: "one orange ish, and one blue"; the backlight white, as stored.
  - **The pin's signal is the Pico's, bit for bit.** A build with an RMT receiver on the strip's own pin (not kept) read the start's frame back: 72 bits, the data as sent (#0f0f0f, #0f0f0f, #ffffff), every 0 high 250 ns and low 1,000 ns, every 1 high 875 ns and low 375 ns, as `ws2812.pio` times them.
  - **No bit is misread on the way:** set live to red and green, the two LEDs showed "Pure red and green" (the owner). A 0 read as 1 would have mixed colours into both.
  - So at 15 of 255 a colour each LED shows its own tint. The Pico sends the same bits: whether the two look so on the Pico is seen when it runs at the ADR's end.
- **The S3's USB dropped once mid-flash** ("A device attached to the system is not functioning", after the erase and the bootloader's write): the chip left with a bootloader and no image, written whole by the next `flash`. Once in some twelve full installs today.

### For later

- Gate 4: the charge's `no_storage` refusal, `reach`'s charge screens, the main page and `start_faults` in the tour. Gate 5: the title's Wi-Fi mark, so `menu_tour --compare` passes whole; the board's LED.
- At the ADR's end: E3's second part (a setting changed on the ESP32 read back by the Pico 2 W); the knob's two LEDs at #0f0f0f looked at on the Pico 2 W; `RC_TEST_SAVE_CUT`'s hook; `RC_TEST_I2C_HELD_LOW` on the ESP32 (the data line held low under the I2C's own drive, B4); each stack sized from what the gates measured.

## Gate 4: the motors and the scale

The owner, 2026-11-29: "Start gate 4". Built the same day on `adr007_gate2`, in the V2.1 controller's socket (the Pico 2 W's, with the A&D on it).

### The owner's words, on the way

- **The servo gate last:** "Servo gates are not calibrated on this unit, so please only do tiny moves", then "Or, skip the servo gate to the last." The servos stayed absent on the S3 until the motors and the scale were proven; a width on a servo of the controller is the owner's word first, a tiny move from where it sits.
- **No cup, no powder:** "There is no cup and no powder in the hopper, so you are free to test the motor functionality." Runs that turn the motors take `--most-pour 1` (the scale still read before and after). `--no-cup-check` lets a run go only when the scale gives no reading; with a reading the 600 gr limit holds.
- **A real profile for a simulated charge:** "Please don't use profile with 0 gain. It won't work. I need you to switch to a real profile for simualted charge test." The chosen load, Load 1, runs NewProfile7, its gains all 0; the first `charge_cycle` was stopped there (below). Load 1 was pointed live at AR2209,gr (gains set, 10.84 a coarse turn and 0.8333 a fine one), never stored; `charge_cycle` puts Load 1 back as stored at its end.

### What was built

`src/platform/esp32s3`, the rest of the motors' and the scale's interfaces, on ESP-IDF's drivers:
- **the motor pins first** (`src/boards/esp32s3_pico/bootloader/ot_motor_pins`): a component of ESP-IDF's bootloader (`BOOTLOADER_EXTRA_COMPONENT_DIRS`, named by the board's `board.cmake`) whose first hook, before the bootloader's own start, drives both drivers' EN high and their STEP and DIR low, by registers and the ROM's calls. The app's first line says the pins as it finds them, before anything of it touches them;
- **the serial ports** (`chip_serial_esp32s3.c`): UART1 (the scale) and UART2 (the TMC line), the driver's interrupt taking each byte as it comes (a threshold of one byte), so a reader asleep in `uart_read_bytes()` wakes at each byte;
- **the step pulses** (`step_pulses_esp32s3.c`): an RMT channel a motor at 80 MHz (12.5 ns), a PCNT unit counting each STEP pin's rising edges. Only the steps fed are made, as on the RP chips: a segment of 2 ms at least a feed, one made and one waiting. A rate whose half period a symbol's half holds (from some 1,221 steps a second) is one transaction, the step's symbol repeated by the RMT's own loop count, so a late interrupt cannot make steps that were not fed; a slower one is its steps' pieces, each ending low. **A stop drops what waits:** ESP-IDF's `rmt_disable()` keeps a waiting transaction and starts it at the enable, so each waiting one's symbol is made a blink of low first (the encoder copies a symbol only when its transaction starts). The motors turn DIR only after a stop;
- **the fault's stop** (`fault_handler_esp32s3.c`): ESP-IDF's `esp_panic_handler()` wrapped by the linker, as Espressif's own panic test does, so every panic (an exception, an assert, an abort, the interrupt watchdog) runs the motors' stop first: each STEP pin taken from its RMT channel and driven low, then the drivers' EN high. ESP-IDF has stalled the other core by then;
- **the servos** (`chip_servo_esp32s3.c`): LEDC at 50 Hz on one timer, a channel a pin, 14 bits; each opens at width 0, no pulse. Its two widths are written one after the other, so when a period starts between the two writes the second comes 20 ms after the first: chip_servo.h's "at the same moment" is not held (F8, the owner's word).

`rc_run.py pulses` has its ESP32 form (`pulses_esp`): no probe watches the pins, so the fault test builds (`RC_TEST_FAULT=1` and `2`, built for the S3 as `build_esp32s3_fault1` and `2`) read the step counters from inside the panic, on either side of the stop, and print them (`@pulses`).

### On the board

The controller is the Pico 2 W's, with its stored settings (256 microsteps, 5 rev/s at most, the coarse gear 1.25, the fine 1.818) and the A&D on its scale port.

- **F7, the motor pins:** "Motor pins at the start: coarse EN high STEP low, fine EN high STEP low", at every start: outputs before the app touches them, which only the bootloader's hook makes them. From power-on to that hook (the ROM's time) the S3 holds none: the driver modules' pull-ups keep EN high through it (gate 1). Not timed: no instrument.
- **The drivers on the S3's UART:** both set up at the start (`drivers=ok,ok`, 245 and 490 mA given); `tmc coarse|fine setup 20` each: 189 writes, no retry, no failure, each driver's own count of writes agreeing (IFCNT 198).
- **The scale's frames on the S3's UART** (`scale_frames`): every frame a number. Idle 1,256 of 1,256; through 5 hand-overs from the simulated scale 418 of 418; through 2 restarts 235 of 235; with both motors at a throw's speeds for 60 s 1,265 of 1,265. A frame every 48 ms, 50 ms at most.
- **The step counts:** at 1 rev/s, 88,354 steps counted on the coarse pin of 88,362 fed, 60,761 of 60,770 on the fine one: each stop cut the 8 or 9 steps of its last slow segment, as the RP chips' stop drops its FIFO. No late feed (`underruns=0`) through every run, a charge's among them.
- **`charge_cycle` on AR2209,gr: `VERDICT PASS`**, 30.000 of 30.000 in 14.58 s, the fine tube's part 7.90 s, and its next start. On NewProfile7 (all gains 0) the first run stuck in the charge controller's forecast fit (`fit`, `parcel_at_s`, `charge_controller.c:95`), the job task holding a core for seconds, ESP-IDF's task watchdog saying so every 5 s, until a reset: the profile the owner says will not work. How long the Pico takes there was not tried.
- **F6, `pulses` in its ESP32 form: `VERDICT PASS`.** (a) A reset through RTS: the start after it found the motor pins as the bootloader took them. (b) The assert build: 41 coarse steps in the 1 ms as the fault came (1 rev/s is 41 a millisecond), none in the 50 ms after the stop. (c) The hard fault (a call through address 0, `InstrFetchProhibited`): 37, then none. The `@pulses` line comes before ESP-IDF's own panic print: the stop runs first. The watchdog's case was not run on its own: the interrupt watchdog's panic takes the same path; the task watchdog only prints, and a firmware that stops feeding is a motor that stops within two segments.
- **F5, the rates, by the chip's own counter** (no logic analyser, the owner's word in gate 1): the steps counted on the pin over a timed span at a steady speed. The lowest the stored settings ask (the fine motor at 0.01 rev/s): 2,805 steps in 10.062 s, 278.8 a second, against 281.60 fed (1.0% slow). The highest (the coarse at its 5 rev/s cap): 1,033,498 in 5.082 s, 203,365 a second, against 204,603.58 fed (0.6% slow). The rates fed are the clock's rounding of those asked (40,962.62 for 40,960 at 1 rev/s). **The shortfall is some 12 us of low between two RMT transactions**, while ESP-IDF's interrupt starts the next: one a 2 ms segment at speed, three a step at the slowest. The RP chips' PIO loses 5 cycles (33 ns) a segment. The RMT's interrupt is in IRAM already (ESP-IDF's default). Left as it is: the charge's loop closes on the weight; weighed at the close against the Pico 2 W with the owner's real throw. Fewer transactions for a slow segment is the change ready if it matters there.
- **The servos' widths, measured with no servo moved:** a throwaway build put a third LEDC channel on the servos' 50 Hz timer onto GPIO10 (the Pico socket's ADC_VREF, not connected on V2.1) and read it with an RMT receiver at 100 ns. Each of servo_gate's widths, three reads each, the same each time:

  | Duty (servo_gate) | Width | ESP32-S3, measured | Pico 2 W, from its PWM's counts |
  |---|---|---|---|
  | 0.02, the setting's least | 1310 | 400.4 us | 400.1 us |
  | 0.05, shutter 0 open, stored | 3276 | 999.8 us | 1,000.5 us |
  | 0.09, shutter 0 closed, stored | 5898 | 1,800.6 us | 1,801.4 us |
  | 0.12 | 7864 | 2,399.9 us | 2,401.8 us |

  Within 2 us, under 0.1% (E3: the nearest the S3 gives). The Pico's period is 65,484 counts of 305.42 ns, not the interface's 65,535, so its widths are that much the longer. The servos on the controller were not moved: the gate is off (`enable=false`) and, with it off, nothing sets a width.
- **The stacks with the parts running:** the motors' task used 1,040 bytes and the scale's reader 1,588: each more than the Pico's whole size for it (1,024 and 1,536). The doubled stacks are needed until the close sizes each.
- **The charge controller's cost:** after one throw, `charge_reading_us=4531/2437` (most and mean), `charge_tick_us=278/21`. The Pico units' logs show a mean of some 220 to 240 us a reading, over many throws and the quiet between: not like for like. Weighed at the close, the Pico 2 W on the same profile beside it.
- **What gate 3 left for the drivers:**
  - `menu_tour --compare`: the main page's title "OpenTrickler" again, its first row and the start's notes naming "No radio" alone (gate 5); the Scale page now the same as the Pico 2 W's. The other differences as in gate 3: the title's Wi-Fi mark, and the data stored since the baseline;
  - **`reach`: `VERDICT PASS`**, every element of every page, the charge's screens and the page its Change opens among them (Load 1 on AR2209,gr, live);
  - `RC_TEST_EEPROM_ABSENT`: `charge 30` refused "no_storage: the settings' EEPROM does not answer", `calibrate scale` "no_storage", as on the Pico.
- **The console's replies came 0.1 s late, on the PC's side:** `esp_link` read up to 4,096 bytes with a 0.1 s timeout, and pySerial on Windows waits out the whole timeout for them. `reach`'s first run missed the Change page so: the simulated cup is lifted 3 s after a throw and put back 3 s later, and its turning took longer. Now a byte, then what else has come: a `press` answered in some 65 ms, as the Pico 2 W's (66 ms through RTT).
- **One console reply lost** (T2): in `reach`'s second run (on NewProfile7, by my error: `reach` puts Load 1 back as stored at its end, and it was not set again), a `press cw 1` was done (the next screen showed its focus moved) and its `@ok press` never reached the PC, nor ran into the next line. One in some 6,600 commands to the ESP32 that day; 400 of 400 in a row after it. Open: watched for in gate 5's longer runs, ESP-IDF's console driver's dropping of bytes when its host is slow the first place to look.

### For later

- Gate 5: `charge_fault` (it reads the charge's settings and asks its purge over the web API); a lost console reply looked for in the long runs.
- The servos turned on the controller: the owner's word first, the gate not being calibrated ("only do tiny moves"); and whether the two widths may come a period apart (F8).
- At the close: the rates against the Pico 2 W (F5); the charge controller's cost against it; the motor pins through the ROM's time, on V3's board, where pulls can hold them (handed on).

## Gate 5: the network

The owner, 2026-11-29: "Start gate 5". Built the same day on `adr007_gate2`, in the V2.1 controller's socket, on the owner's Wi-Fi (the network the Pico 2 W's settings store).

### The owner's words, on the way

- **The mDNS clash fixed as a bug, the Pico's images with it:** asked whether to fix every unit's same service names now (below), "Fix it now (Recommended)". So `wireless.c` changes, and with it both Pico images: a bug's fix, which the owner's rule of gate 2 lets the Pico's images take.
- **The module's LED as the Pico's:** "I'd like you to mimic the colour on the pico w/2w, that use the same colour (green) and same LED blink pattern to indicate the wifi status". The S3 turns its LED on and off where the Pico turns its radio's LED (`chip_net_led`), so the pattern is the Wi-Fi code's own, the same on both. Then "ESP32 LED was blinking red. not green.": the module's WS2812 takes red first, as the 12864's LEDs do; green moved to the second byte.
- **The owner's mesh:** "I have four APs in the same property forming the mesh-ish network. It is not an issue on Pico W/2W so that needed to be fixed on the ESP32. The sister project had the similar issue before but resolved, so I need you to see how my previous projects implemented the fix." Four access points share the name CMCC and the password (below).

### What was built

`src/platform/esp32s3/chip_net_esp32s3.c`, the network's interface (`chip_net.h`) on ESP-IDF:
- **the Wi-Fi** by ESP-IDF's driver, its netif and its events: the station and the hotspot side by side when both are up (AP+STA), the station's join waited for until it has its address (as the RP chips' link is up), its end told by the radio's reason (a wrong key, not found, failed); a scan's records handed over one by one from the event loop's task; the station's side brought up beside the hotspot for a scan, unjoined. **Its settings in RAM** (`WIFI_STORAGE_RAM`, and ESP-IDF's own store of them off, `CONFIG_ESP_WIFI_NVS_ENABLED=n`: E5); NVS keeps only the radio's calibration. **No power save:** ESP-IDF's default wakes the station at each beacon (100 ms), and a web reply would wait for it;
- **the hotspot:** ESP-IDF's DHCP server, its leases about the hotspot's address and the hotspot offered as the DNS server; **a DNS server of ours on a socket**, every question answered with the hotspot's own address, 60 s, as the RP chips' answers. Its task stays once started and answers only while the hotspot is up: lwIP cannot shut a UDP socket down to wake its reader;
- **mDNS by lwIP's own responder,** the RP chips' too, compiled into the platform module from ESP-IDF's copy of lwIP (ESP-IDF does not build it), with the Pico's options; ESP-IDF's lwIP gives it a client's data on each interface (`CONFIG_LWIP_NUM_NETIF_CLIENT_DATA=1`). No component fetched: Espressif's mDNS is a download from its registry;
- **the module's own LED** (GPIO21, a WS2812) in the Pico W's radio LED's place, sent by SPI3, a WS2812's bit as three of SPI's at 2.5 MHz; a dim green when on. The RMT's four channels are the steppers' and the strips'.

**ESP-IDF's lwIP as the Pico's lwipopts.h has it** (`sdkconfig.defaults`; B3): segments of 1,460 bytes, a window of eight, a send buffer of two (2,920, the web's measured size), twelve TCP connections, sixteen sockets, SO_LINGER (the server sets it); and **IPv4 alone**, as the Pico's lwIP: with IPv6 on and no IPv6 address on the station, lwIP's responder counts a probe only once its IPv6 copy is sent too, and probed for ever.

**`build_esp32s3_pico.ps1` makes ESP-IDF's settings afresh** each time: ESP-IDF gives the board's `sdkconfig.defaults` only to options the build's `sdkconfig` does not hold yet, so a changed default never reached a build made before it (met with this gate's lwIP sizes).

**The SPI's numbers:** the pin map names the S3's own SPI2 and SPI3, ESP-IDF numbers its hosts one lower (`SPI2_HOST` is 1). The display ran on SPI3 since gate 3, the map saying SPI2; `chip_spi_esp32s3.c` maps them now, the display on SPI2 as its map says.

**The bug both chips had, fixed** (`wireless.c`): every unit announced its two services by the same instance names, `rest_httpd` and `app_httpd`. lwIP's responder stops at a lost probe and does nothing more (its own `TODO: rename and call restart if no mdns_name_result_cb was set?`), its host name not answered either: the second unit on a network had no mDNS at all. Here the ESP32 lost to the bench's Pico W (192.168.2.100, `opentrickler-4A82`, 2.0.0). Each service's instance is now the unit's own name, unique by its id (`opentrickler-894B._http._tcp.local`). Nothing looked the old names up.

**Every task of ours on core 1** (`rtos_port_esp32s3.c`), ESP-IDF's radio, lwIP and timer tasks on core 0 (lwIP's pinned there, `CONFIG_LWIP_TCPIP_TASK_AFFINITY_CPU0`; the others are there by default). ESP-IDF's run above every priority of ours (Wi-Fi 23, lwIP 18), where the Pico's lwIP runs below the motors': free to take either core, they held the motors' 1 ms feed off (below). On core 1 the motors' task comes before everything else of ours, as on the Pico.

**A join tries each access point of the name** (`failure_retry_cnt = 1`, ESP-IDF's own: retries before it moves to the next AP of the name, the scan of every channel sorted by signal): one node that refuses passes the join to the next. The radio's own reason for a failed join is said on the console: the interface's three kinds of failure lose it.

**rc_run.py:** `stream_check` reads the system's heap where `net` says lwIP's is uncounted (ESP-IDF's lwIP takes its memory from the system's); `soak` on an ESP32 board reads the heap again for up to 150 s before judging it, past lwIP's TIME_WAIT (2 minutes), whose closed connections hold the system's heap there.

### On the board

The ESP32 on the owner's Wi-Fi, CMCC, by the stored settings the Pico 2 W left: joined at the start, the address 192.168.2.104 by DHCP, its name `opentrickler-894B.local`.

- **mDNS:** the name answers (a ping by it, the API by it), and a browse for `_opentrickler._tcp` finds both units on the network, the bench's Pico W (192.168.2.100) and the ESP32. Before the fix of the services' names the ESP32's responder lost its first probe to the Pico W (lwIP's debug, turned on for a run: "Probe response matches service domain!") and answered nothing.
- **`api_check --host`: every action the schema lists called (47 of 47), the settings unchanged across its restart; its only failures the update's** (no image slots before gate 6: `update/start` "the image slots are not known", so no update started, and a charge not refused as busy). Run with the local OTA server up (`tools/ota_server.py --no-announce`, on an empty folder: a poll finds no release, and no unit is offered one). Its first run also failed on the settings, by my live change of Load 1: `api_check` wants nothing changed live, as AGENTS.md says. So for the gate's checks Load 1 was **stored** on AR2209,gr, and put back at the gate's end (below).
- **`settings_roundtrip`: `VERDICT PASS`**, 25 resources, 205 fields written back unchanged, 206 values outside their limits refused, the charge's and the motors' settings refused during a throw.
- **`web_robust`: `VERDICT PASS`**, every awkward request answered or closed, seven clients at once, the parked and the stalled.
- **`stream_check`: `VERDICT PASS`**, the cap (a fourth stream refused 503), a client that stopped reading closed by the stall limit after 12.7 s, the system's heap given back (to within 516 bytes), the Wi-Fi's leave and the restart.
- **`tuning_check`: `VERDICT PASS`. `pin_check`: `VERDICT PASS`.**
- **F6, `charge_fault`, ADR-013's runs** (`--expect not-seen`: "seen" is the fault of the code before ADR-013's fix): a bad frame, no pause and no end (`VERDICT PASS`); a gap of 500 ms, "paused, no reading for 300 ms", "resumed from a settled 29.198" (`VERDICT PASS`); a gap of 3 s, paused and "ended, Scale: no reading" (as it should; the run failed on a lost console reply, below); the purge's speed sent during a charge, not applied (`VERDICT PASS`); a charge with no fault, no pause and no end (`VERDICT PASS`). My first runs expected "seen", misreading the test, and sent the purge at 0.5 rev/s, which the fine trickler's own speed near the target matched.
- **F3, the same answers:** `web_test.py --record` from the ESP32 and from the bench's Pico W (v2.0.0, by GETs only), compared by their shape: 46 paths in both; the index and the schema word for word the same but the firmware's version and commit; the other differences each unit's own data (the scale's lag records, calibrated on this controller; the throws since its start; the Pico W's last poll ending with an error's text). The recording kept in `tests/` (the Pico W's 2.0.3-414) left as it is.
- **The hotspot, by the owner's phone:** the hotspot test build (`RC_TEST_AP_PROBE`) up as `opentrickler-894B` at 192.168.4.1; a scan with it up (6 networks, 5.7 s: ESP-IDF's scan goes back to the hotspot's channel between the others; the console's `wifi scan` waits 5 s for its reply); the set-up's join of the stored network, the hotspot kept up (`wifi join`: "joined CMCC, stored; the hotspot stays up", the hotspot moving to the station's channel); then the owner's phone on the hotspot: the set-up page opened by itself (the captive portal: the S3's DHCP server and DNS answers), and the module's LED blinked (the owner: "Both yes"; red, then made green).
- **The set-up's own join, again by the owner's phone, on the normal image:** the owner's first set-up stored a key no node took, its console not recorded; the units' later joins failed at the 4-way handshake on every node (reason 15, on channels 1, 11 and 6). Done again with the console recorded: the phone on the hotspot (its DHCP lease 192.168.4.2), the page storing the Wi-Fi's settings and restarting the unit, the unit then joining the owner's channel-1 node (f6:09:0d:d1:37:80) with them. So the S3 joins every node of the mesh; whether the first key was mistyped or stored wrong is not known, and the same page stored the second whole.
- **The soak, `soak 600 --load --stream --throws`: `VERDICT PASS`** on the last run. 23 charges in 648 s; 0 of 4,556 web reads missed (the mirrors 60 to 80 ms median, the tuning load's 600-row replies 0.8 to 0.9 s); both event logs and both streams every one of 138 events and 23 throws; 46 throws' records; **no late feed** (`underruns=0` on both motors); the heap 119,928 bytes free before, 118,212 just after, 119,952 after lwIP's TIME_WAIT (135 s), its lowest of the run 93,524. On the way:
  - the first run, our tasks free to take either core: **the step pulses ran dry 224 times on the coarse motor and 719 on the fine**, the motors' feed held off behind ESP-IDF's radio and lwIP. Every task of ours then put on core 1 (above): none since, in two runs;
  - its heap read just after the run 1.5 to 3.5 KB under the start's, judged as memory not given back: read again over three minutes it came back whole (120,196 against 120,176), lwIP's closed connections freed at the end of their TIME_WAIT. The soak now waits for it on an ESP32 board.
- **The settings put back:** Load 1 stored on NewProfile7 again, and the controller's settings compared with the Pico 2 W's copy: `VERDICT PASS`, 205 of 205 (the Wi-Fi's key, re-entered by the owner, is in no copy).
- **A second console reply lost** (T2, open since gate 4): in `charge_fault`'s 3 s gap, `state` asked 20 times a second, one `state` got no reply and the unit sent nothing at all for 5 s, the charge going on (23.1 to 29.5 gr); the next `state` was answered at once. Gate 4's lost line was output (its press was done); this one may be the command's input never read. Two in some 10,000 commands. ESP-IDF's console driver drops output by design once a character waits 50 ms for room (`usb_serial_jtag_vfs.c`); not followed further here.
- **The set-up's QR code** is offered only to a unit with no network stored (`setup_offered`, the Pico's too): with CMCC stored the hotspot stands in while that network is away, its name and key as text on the Wi-Fi page. The owner, not seeing it: by design.

### For later

- Gate 6: `api_check`'s update actions (the image slots).
- The module's LED seen green by the owner: made green after the owner saw red; not looked at since.
- The console's lost replies (T2): two in some 10,000 commands, one of output and one perhaps of input; the next place to look is ESP-IDF's console driver, its 50 ms drop and its reading of a line.
- At the close: the Pico's two images compared with main's take the services' names' fix (`wireless.c`, a bug's fix the owner chose); the hotspot's scan 5.7 s against the Pico's.

## Gate 6: updates and recovery

The owner, 2026-11-29: "Start gate 6". Built the same day on `adr007_gate2`, **but for U4's person's way** (below, "For later"), which the owner does at the bench.

### The owner's words, on the way

- Asked at the gate's end to be at the bench for two checks by hand, a reset during a trial read as a power-on and U4 the person's way: "Later". The first was then found to need no hands (the module's CH343, below); U4's person's way waits for the owner.

### What was built

`src/platform/esp32s3/update_slots_esp32s3.c`, the image slots' interface (`update_slots.h`) on ESP-IDF:
- **two slots, ESP-IDF's `ota_0` and `ota_1`** (gate 2's partition table), the free one ESP-IDF's next update partition. An image runs from either, the MMU mapping it where it was linked, so one update image serves both (`linked_per_slot` false);
- **what an image says of itself:** a description of ours (a magic, "OTD1", the block version, the board's name) in `.rodata_custom_desc`, which ESP-IDF places right after its own app description, at byte 288 of the image: in the first 4 KB, so a wrong image is refused as it begins, as the Pico's metadata block is read. The block version is the Pico's (`gen_version.py --block-version`, given by `cmake/ot_idf_project.cmake`; a test build's `RC_TEST_BLOCK_VERSION`);
- **the trial by ESP-IDF's rollback** (`CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE`): the free slot set to boot, the restart, the image on trial until it confirms itself; a restart before that and the bootloader boots the other;
- **the image whole:** its header and segments read in the free slot (`esp_image_get_metadata`), its checksum and hash checked as the bootloader checks them (`esp_image_verify`), each where the Pico's are, so the refusals are the Pico's in the Pico's order (`wrong_board` before `hash_mismatch`). The first build checked the hash in the slot's read, and a damaged image was refused as `not_an_image`;
- **the trial's watchdog is the bootloader's RTC watchdog,** left running into the app (`CONFIG_BOOTLOADER_WDT_DISABLE_IN_USER_CODE`): on a trial it runs from the boot's first moment, so a trial that hangs before our first line is ended, as the RP chips' boot watchdog ends one; set to 8 s by the update, as the RP2040's; stopped as the slots are read on a start that is no trial;
- **the note in RTC memory,** kept by a restart, with a check word, and read as none after a power-on or a brown-out. Its words are a root of the link (`-u update_slots_note`), so they lie at the start of RTC memory in every image: the test image that hangs at its start, whose code never reaches the note, put ESP-IDF's own RTC data there, and its start wrote over the note (the hang's end read as a power cut);
- **the bootloader's second hook** (`boot_hooks.c`, the board's bootloader component, gate 4's `ot_motor_pins` renamed): its watchdog set to restart the system. ESP-IDF's bootloader sets it to reset the RTC domain too, which clears RTC memory, so a trial ended by it read as a power cut;
- `absent_esp32s3.c` is gone: the slots were its last stand-ins.

**The full install** (the root `CMakeLists.txt`'s ESP-IDF branch): each build makes `full_install.bin`, ESP-IDF's `flash_args` merged by esptool into one file written at 0 with the flash erased: the bootloader, the partition table, the slots' data and the image in slot A (1,596,768 bytes).

**lwIP's mDNS at `-Os`, lwIP's task's stack 6,144 bytes:** at our `-O0`, in lwIP's task, the responder ran past ESP-IDF's 3,072 (met in this gate's restarts). 2,692 bytes never touched at rest.

**rc_run.py and esp_link.py:**
- **the power cut on the ESP32 is its EN pin,** pulled low by the module's CH343 (its RTS, through the module's two-transistor reset), the bridge found on the same hub as the S3's own USB port from the MAC alone (`find_reset_bridge`): the S3 reads it as a power-on, as it reads a power cut. The S3's own USB's RTS, used first, resets the digital core only: RTC memory kept and no power-on read, so a trial it cut short read `not_confirmed`. `power-trial` now judges the reason too (`power_cut`), on both chips;
- `update --expect cut` waits for the bytes the PC had sent to stop arriving before it times the job: the ESP32 took them at 62 KB/s, some 10 s for half its image, and the job's 30 s count from the last;
- the block version read from an ESP32 image (its description at byte 288); `update`'s openocd steps kept off an ESP32 board; a test that expects the trial to fail does not judge ESP-IDF's task watchdog's report of the hang.

### On the board

The ESP32 in the controller's socket, on the owner's Wi-Fi, from slot A's normal image (block 2.0.0-16). The test images, by `RC_TEST_BLOCK_VERSION`: 2.0.0-200 (confirms itself), -201 (`RC_TEST_NO_CONFIRM`), -202 (`RC_TEST_HANG_AT_START`), with their releases in `logs/adr007/gate6_releases/`, each sent through the API (`update --manifest`) unless said:
- **confirmed** (-200): 1,465,568 bytes in 23.1 s (62 KB/s; the Pico W's 56), the trial on slot B confirmed 4 s after its start, back on the network 7.3 s after the install; a restart after it stays on B, not on trial. Run again after the free slot's read changed: the same;
- **back, not confirmed** (-201): the trial's minute out, back on A, `not_confirmed`;
- **back, did not start** (-202): the hang ended by the bootloader's watchdog 9 s in, back on A, `did_not_start` (`power_cut` before the note's two fixes above);
- **refused:** the same version (`not_newer`); a Pico 2 W's image (`not_an_image`: no ESP image's header); the -200 image with its board's name changed, its checksum and hash made again (`wrong_board`); the -200 image with a byte of its largest segment flipped (`hash_mismatch`);
- **cut:** half the image and the connection closed: the job still receiving, then ended by its time, nothing installed;
- **`power-upload` and `power-trial`, by the EN pin:** the unit back on its image, idle, its settings the same; the trial cut short read as `power_cut`;
- **the unit's own download from the local OTA server** (`tools/ota_server.py --no-announce`, serving only the ESP32's -200, in `logs/adr007/gate6_ota/`: no other unit offered anything). The beta channel's list, then the manifest, then the image:
  - over HTTP: 22.3 s, confirmed on B;
  - over HTTPS, by a build that trusts the test roots (`-DHTTPS_TEST_CA=ON`): 24.3 s; the handshakes 1,627 ms (ECDSA) and 462 ms (RSA), where the Pico W's took 6.8 and 2.3 s; mbedTLS's peak 37,372 bytes, the heap's low mark 55,212, the job task's stack 3,304 bytes left; confirmed on B;
  - the shipping build refused the test chain (`-0x2700`, verify 0x8: not trusted), as the Pico W's does;
- **`api_check`: `VERDICT PASS`,** 47 of the schema's 47 actions, the poll finding the release: gate 5's one failure gone;
- **U4's file:** `full_install.bin` written at 0 by esptool through the ROM's loader on UART0 (the CH343's DTR and RTS), the flash erased first: the unit started on slot A, block 2.0.0-16, not on trial, the controller's EEPROM untouched (its last update's note read);
- **the settings unchanged** through the gate: 25 resources read through the console, against gate 5's last copy (`VERDICT PASS`);
- **`slot_trial` not run:** it is the probe's, writing the free slot by openocd, and the ESP32 has no probe. Its three outcomes are `update`'s above.

### E6, settled with the Pico's record as it is

The EEPROM's note tells how the last update ended only to an image running the version it was written under (`on_version`, `update.c`), and any other lets it go. So:
- a last result passes between the chips only when both run the same release, and it then names the version the chip does run;
- a trial's note (the slot tried) is the other chip's only when the power went during a trial's minute and the module was swapped before it came back: the next start reads it as its own trial once, then lets it go.

Both are as between two Picos of one kind swapped today (E7). To tell the chips apart for good, the note would need a field naming its chip, appended to the Pico's record too, and the Pico's images would then differ from main's (P4). Not done.

### For later

- **U4, the person's way, the owner at the bench** (this gate's closing condition): BOOT held, RESET pressed, `full_install.bin` written at 0 by a person's tool (Espressif's web flasher in Chrome, on the S3's own USB), the flash erased; the unit starts on slot A. The manual's steps follow what the owner did (gate 7).
- Gate 7: U2's Pico 2 W side (the ESP32's image fits its slot, and its reader finds no image definition: `not_an_image` by its code, to run when the Pico 2 W is on the network again); `tcpip`'s stack sized with the others.

### U3: the release's ESP32 files, one release train

The owner, the same evening, on how releases are made for several targets: "I don't want to keep it complicated". Asked to write one release train into U3 (every release carries every target, at one version, from one commit): "Yes, and proceed". Written into U3 on main (`1a371c58`), merged into this branch.

**What was built:**
- **`scripts/build_release.py`** makes every target's builds, the Pico's five as before and the ESP32's `esp32s3_pico` by ESP-IDF (its image, which is its update image too: any image an update installs is tried first, by ESP-IDF's rollback; and its full install), then the release folder. **Each image is checked to be of this commit:** its block version must be the commit's, or the release fails ("every image of a release is built from one commit"). The ESP32's image must name its board in its description, as the unit reads it (`esp_board`), as each Pico's is read on a word (`board_on_a_word`).
  - `--only pico|esp32`: one family's builds alone, checked, no release folder; `--from-builds`: no build, the release from the builds already made. CI builds each family in a job of its own, with its own tools, and makes the release from both.
  - On Windows the ESP32's build runs `configure_idf.ps1` in a shell of its own (`--idf-tools` its `-ToolsPath`), so the Pico's builds never run with ESP-IDF's CMake and Ninja; elsewhere `idf.py` from the path, or `IDF_PATH`'s `export.sh`. The tag's checks (its notes, its version) run before anything is built.
- **`scripts/release_manifest.py`** reads an ESP32 image's block version from its description, and names each full install by its own file's kind (`.uf2` for a Pico's, `.bin` for the ESP32's), so the Pico's names are as they were.
- **CI** (`cmake.yml`): the build job builds the Pico's five (`--only pico`), the ESP32's job its own (`--only esp32`, its records then read from `build_release/esp32s3_pico`), each handing its images on as one archive; a new last job, `release`, makes the release from both (`--from-builds`) and drafts it on a tag, the drafting and its permission moved there from the build job. The ESP32's job finds the Pico W's ELF in its artifact wherever the artifact kept it. **Not yet run on GitHub:** it runs at this ADR's PR.

**On this PC and on the units:**
- **The release whole:** seven files and `manifest.json` and `SHA256SUMS`, every image at 2.0.0-19: the Pico's keys and names as before (`pico2_w`, `pico_w_a`, `pico_w_b`; their full installs `.uf2`), the ESP32's beside them (`esp32s3_pico`, 1,465,696 and 1,596,768 bytes). Made again from the builds alone (`--from-builds`, CI's way): the manifest and the sums byte for byte the same. With an ESP32 image of another version (gate 6's 2.0.0-200) among the builds: refused, no folder made.
- **U3, a unit on 2.0.0 offered its own:** the release served by the local OTA server (`--no-announce`, a folder with it alone, `logs/adr007/u3_ota/`), both units asked to check: the bench's Pico W, on the v2.0.0 beta, found 2.0.0-19 by its own key (`pico_w_b`), the ESP32 by its own (`esp32s3_pico`), from the same manifest. Nothing installed; both checked again with the server stopped, nothing found, as before.
- **U2, the Pico W given the ESP32's image:** refused before a byte was taken, `413 too_large` (1.47 MB, past its slot); the job stopped, the unit on 2.0.0 as it was.
- These were the ADR's first Pico builds (P4, at its end): built for the release, compared with main's at the close. No Pico image was run.

## Gate 7: the close

The owner, 2026-11-29: "Start gate 7". Under way on `adr007_gate2`.

### The owner's words, on the way

- **The ESP32 ships:** asked whether the next release gives users the ESP32-S3-Pico's files, with a manual for its install by USB, "Ship, after gate 7 (Recommended)". So the release carries them (U3), and the manual and the README's lines are written at this gate.
- **F8, the servos' one moment, changed for the ESP32:** shown that about one in three of the two widths set together reach the servos a period apart (below), "Accept one period (Recommended)". `chip_servo.h` says so: on the ESP32-S3 the two widths come within a period (20 ms) of each other.

### F8: the servos' two widths

A throwaway build put two more LEDC channels on the servos' timer, onto the free GPIO10, so no servo moved, and set them 900 times, each at one of the last 300 counts of a period, three times over; both channels' widths in effect (`duty_rd`) were read until each took its new one, and the period each took it in noted. **Set as the firmware sets them: 304 of 900 a period apart. With the set held off a period's last 100 us, so both updates fall in one period: 310 of 900.** The timing of the set changes nothing: ESP-IDF's `ledc_set_duty` takes a channel's new width through the channel's own fade engine (one step: `duty_num` 1, `duty_cycle` 1), which takes it a period or two after it is set, by its own phase. The guard was taken out again; the driver says what was measured. In the gate's ramp (its widths set every 1 ms over 200 to 330 ms, a servo reading its width each 20 ms) one shutter can trail the other by a period's travel, some 10% of its stroke at the default opening speed, and both are where they were sent within 40 ms of the last set. The other way, the MCPWM (two outputs of one operator, as the RP chips' one slice), was offered and not chosen.

### The test builds the ESP32 lacked (B4)

- **`RC_TEST_SAVE_CUT`'s hook fixed** (`common.c`, in the test build's own lines): it told the start's own save from a person's by the scheduler not yet running, which holds on the RP chips and not on ESP-IDF, whose start runs in a task. A load now marks its own saves, and the hook cuts only a save no load made: the same on both chips. On the ESP32: powder 0 renamed and stored, the store cut after three pages by a restart; the next start finished it from the spare slot ("a save the power cut short, finished from the spare slot"), that save not cut; the start after read the record whole, the new name kept. The name put back from the normal image and stored.
- **`RC_TEST_I2C_HELD_LOW` on the ESP32** (`chip_i2c_esp32s3.c`): the data line's pad taken from the I2C to a plain low by the GPIO matrix, its input left the I2C's, so the bus reads its own line held low, as the RP chips' pad override does. The start's probe of the EEPROM ended at its limit, 5.0 s (five bytes at 1 s each: ESP-IDF takes a whole transfer's limit, as `chip_i2c.h` says, where the RP chips end at the first byte's 1 s); the start went on as with no chip, every module on its defaults, the chip left as it is; "Faults at the start" the main menu's first row, its notice "Settings memory: It does not answer"; `eeprom_kb=0`.
- The settings after both, through the console, against gate 5's last copy: `VERDICT PASS`, 25 resources.

### T2: the console's two lost replies

Looked at, not fixed. ESP-IDF's console writes through its USB driver's ring of 2 KB (`usb_serial_jtag_vfs.c`): a character that finds no room waits 50 ms, then every character is dropped until one finds room again, so a reply is lost whenever the PC reads nothing from the port for 50 ms. The PC's side never stops reading for its own sake: `esp_link.py`'s reader takes no lock and its writes are outside the lock. Two lost in some 10,000 commands, a test run's failure and nothing of a user's: no user reads the console. If it is to be followed: count the drops in our copy of the console's component and show them in `stats`, so a lost reply tells itself from a lost command.

### M5: the budgets in CI

ESP-IDF's own size tool (`python -m esp_idf_size`, ESP-IDF's) reads the ESP32's map in CI's ESP32 job, into the job summary and the log: flash and RAM by the S3's memory types (flash code and data, DIRAM, IRAM, RTC), then by archive, each of our modules a component and its archive named for its folder (`libmenu.a`, `libapi.a`). **Not `size_report.py` taught ESP-IDF's map, as M5 planned:** the S3's image lies in five memory types, two of them copied from flash at the start, and the flash's data window shares its addresses with the PSRAM's; ESP-IDF's tool reads them by its own linker's memory types, which ours would have had to learn. The heap's low marks at run time are the unit's, as on the Pico (`stats`). The image (Debug): flash code 1,027,830 bytes, flash data 311,264, DIRAM 181,831 of 341,760, IRAM 16,384 of 16,384.

### P4: the Pico's images, the ADR's end

- **Byte for byte against main, with the one fix the owner chose.** A base made by plumbing, no checkout of its own: main's tree with this branch's `wireless.c` (the mDNS services' names, gate 5's bug fix), then empty commits to the head's count, so both report 2.0.0-21 (`adr007_cmp_g7`, `d28c5ace`, against `1fc7d48d`). The release's five Pico builds of each, the base by main's own `build_release.py`, compared by `tools/image_compare.py`: **`VERDICT PASS` on all five** (`pico2_w`, `pico_w`, `pico2_w_update`, `pico_w_a_update`, `pico_w_b_update`): in each `app.bin` only the commit's text (8 bytes) and the seal (31 or 32) differ, the version's text not at all; the Pico W's bootloader and the Pico 2 W's partition table the same.
- **`module_graph.py`, `host_test.py`, `release_records.py`** (both Pico images and the ESP32's, by DWARF): `VERDICT PASS` each.
- **The bench's Pico W on the probe:** its settings copied (25 resources, 2.0.0), the head's image written by the probe's full install (2.0.0-21), its settings the same after. `menu_tour --compare tests/menu_baseline/pico_w` (its inversion off for it, put back after): every page as its baseline but two, the Charge page and the powders' list, which show the load the unit chose since the baseline was saved (Load "308", 40.00, AR2208,gr, where the baseline has "6.5CM", 42.50, AR2209,gr). The firmware draws them as before; the baseline and the unit left as they are. AGENTS.md said this tour would differ by the scale's unit; no page showed one.
- **Not yet, for the owner's word:** `charge_cycle` on the Pico W. Its controller has no scale (`weight=inf`), so the tools cannot check its cup, and whether its hopper holds powder is not known.

### The ESP32's last runs, on the final code (2.0.0-21)

- **`menu_tour --compare tests/menu_baseline/pico2_w` (F4):** every page as the Pico 2 W's but two, the Charge page and the powders' list, by the controller's data stored since that baseline (Load 1 at 30.00 on NewProfile7, where it was "not set" on AR2209,gr), the settings gate 5 left. The main page and the start's notice, which differed at gate 3, are the same now. So F4 holds whole.
- **`charge_cycle`:** `VERDICT PASS`, 30.000 of 30.000, 14.4 s from the start to the cup's prompt (gate 4: 14.58 s), Load 1 pointed live at AR2209,gr and put back after.
- **`soak 600 --load --stream --throws`: `VERDICT PASS`.** 23 charges; 0 of 4,524 web reads missed (the mirrors 0.08 s median, the tuning load's replies 0.86 s); both event logs and both streams every one of 138 events and 23 throws, 46 throws' records; no late feed on either motor; the heap 112,752 bytes free before and 112,780 after lwIP's TIME_WAIT, its lowest sampled 93,560. Load 1 was stored on AR2209,gr for it and put back after (the settings then as gate 5's copy: `VERDICT PASS`).
  - **The first run failed**, Load 1 pointed at AR2209,gr live only: the soak puts the load back as stored after each charge, so its second charge ran on NewProfile7, whose gains are all 0. The charge controller's forecast fit then spun in the job task on core 1, ESP-IDF's task watchdog reported IDLE1 starved every 5 s, and the web and the console answered nothing until a restart. Powders 4 to 7 (NewProfile4 to 7) start with zero gains, and a gain of 0 is within the setting's limits: **a user can start a charge that hangs the unit.** Shared code, older than this ADR and outside it; handed on as a task of its own.
- **The stacks after the soak** (`stats tasks`, bytes never touched; ours twice the RP chips'): Motors 972, servo gate 1,240, LED interface 1,260, Scale 1,884, RC Console 2,632, Motor Status 2,632, Wireless 4,244, Menu 5,596, Jobs 6,304, HTTP Server 7,548; lwIP's `tcpip` 4,100 of its 6,144. None near its end: **the sizes are kept** (twice the Pico's, for the Xtensa's larger frames), measured, not cut. The charge's cost: `charge_tick_us` 282 most and 45 mean, `charge_reading_us` 8,489 and 2,714, `charge_heap_low` 54,520; against the Pico 2 W's at the bench session (F5).

### A charge that hangs the ESP32: found in the soak, looked into at the owner's word

The owner, of the soak's hang: "Do this task here". Investigated, nothing built.

**What hangs.** The charge's loop (`charge_mode.c`, its wait for the throw) paces itself by `vTaskDelayUntil(&wake, 1 ms)`. An iteration longer than its millisecond leaves the wake time in the past, and the task blocks no more until it has caught up: it yields only to tasks of its own priority (6, the menu's). On each reading the controller's `choose()` calls `fit()` when no weight a turn is carried (a powder never calibrated, and no throw of it yet): four rounds over every 10 ms parcel the fine tube has turned since the quiet, each placed by a binary search in doubles. Its cost grows with the throw's length, to the room's 2,048 parcels. Once a reading's work outlasts the scale's interval, the loop never blocks again, and every task below it on its core starves. **On the ESP32 every task of ours is on core 1** (gate 5's fix of the motors' late feeds), so the web, the console and the Wi-Fi task stop, IDLE1 is starved and ESP-IDF's task watchdog reports it every 5 s, until a restart. The watchdog's two backtraces, 5 s apart: `fit` (`charge_controller.c:293`, the search's comparison) from `choose`, `charge_controller_reading`, `charge_mode_wait_for_complete` (`charge_mode.c:734`), `jobs_task`; the third the menu task, taking its turns at the same priority.
- **The Picos, by reading** (not run): the same loop and fit, but FreeRTOS on both cores with no task pinned (`configNUMBER_OF_CORES 2`, no affinity set by `rtos_port_rp2.c`). One core is held by the charge, and the other carries the web, the console and the stop: slowed, not silenced. The fit's cost there is not measured.
- **Seen twice on the ESP32,** each a throw that never reaches its target: Load 1 on NewProfile7 (the soak), and on NewProfile4 as a fresh unit has it. Both powders store every gain and speed 0 and no weight a turn (the defaults of powders 4 to 7; the setting refuses a weight a turn below 0.001, the default is 0); yet the tubes turned, the coarse at 0.49 rev/s falling with the error and the fine at 0.010, so the throw was given gains and speeds by the charge's set-up with the auto-tuner on ("the tuner begins afresh from kp 0.0000"), which AGENTS.md keeps from study here. A tube at its least speed pours on, so the throw would end in tens of minutes; the fit's cost ends everything else first.
- **A sane powder never calibrated** (AR2209's gains and speeds on NewProfile4, its weight a turn unknown, live; a fresh start): its first throw ended well, 30.000 in 14.64 s, its worst reading's work **81 ms** (mean 24 ms), where a throw with a weight a turn carried takes at most 8.5 ms. The simulated scale reads each 100 ms, the A&D some 20 times a second: on the A&D such a first throw falls behind in its last seconds on the ESP32, and a longer fine phase more so.
- The settings after, through the console, against gate 5's copy: `VERDICT PASS`.

**The decision is the owner's** (the charge is ADR-009's, judged call for call against `tools/charge_sim/step2.py`; the tuner is not to be touched): the ESP32's own part, its tasks on one core, is ADR-007's; the charge's, a reading's work bounded so the loop never falls behind its scale, and a throw on zero gains, is an ADR of its own.

**The ESP32's part, fixed** (the owner, 2026-11-30, asked to fix it here and the charge's part as its own ADR: "Yes, both"). `rtos_port_esp32s3.c`: the motors' task alone on core 1, told by its priority, the highest of ours (10); every other task of ours on either core, as on the RP chips. ESP-IDF's tasks stay on core 0.
- **The zero-gain charge again** (NewProfile4, live, 170 s, well past the 100 s at which it held the unit before): the web read every 2 s throughout, 100 of 100 answered, 0.02 s median, 0.05 s at most; the charge stopped from the console, the unit on its way with no restart. The job task now spun on core 0, where ESP-IDF's watchdog reported IDLE0 starved every 5 s while core 1 sat idle; the console's replies waited until the stop (a lock its `state` shares with the charge, not followed: ADR-018 bounds the work that holds it).
- **`soak 600 --load --stream --throws`: `VERDICT PASS`**, Load 1 stored on AR2209,gr for it and put back after (the settings then as gate 5's copy). 23 charges, every throw +0.000; 0 of 4,572 web reads missed; every event and throw to every follower; **no late feed on either motor** (`underruns=0`), the motors' task kept on core 1 as gate 5 needs; the heap 112,792 bytes after lwIP's TIME_WAIT.
- **What it costs:** the charge's 1 ms tick now runs where ESP-IDF's tasks may hold it: `charge_tick_us` at most 16,376 us in the soak, where it was 282 us with every task on core 1. The controller works on the time it is given, and every throw ended on its target; the motors' own feed is untouched.
- **The charge's part** is drafted as ADR-018 (main, `b6b86231`): a reading's work bounded under the scale's interval, and a throw that cannot reach told at its start.

### Left at gate 7, 2026-11-30 (the owner away until the next day)

Items 1 to 4 were done or skipped at the bench session of 2026-12-02 (below): the module swap was replaced by the Pico 2 W on a board of its own, and what needed a Pico in the ESP32's controller was skipped at the owner's word.

Everything gate 7 can do without hands is done and committed on `adr007_gate2` (head `e4795244`, nothing pushed but the plan changes on main). The closing condition of the gate, and so of the ADR, is this list, in this order:

1. **The bench session, the owner's hands** (about an hour with the throws). With the ESP32 in the Pico 2 W's controller:
   - the module's LED seen blinking green with the Wi-Fi (made green at gate 5, not looked at since);
   - **U4, the person's way:** BOOT held, RESET pressed, BOOT let go; Espressif's web flasher (`https://espressif.github.io/esptool-js/`) in Chrome; Erase Flash; `full_install.bin` (from `build_esp32s3\`, built again from the head first) at `0x0`; RESET. Then the unit read: slot A, the head's version, the settings unchanged. The manual's ESP32 section is written from what the owner did;
   - the servo gate's first real move, as far as the owner says (it is not calibrated);
   - **F5, the owner's real throw** on the ESP32: powder in the hopper, the owner's usual profile and target, the throws' times and weights read from `GET /api/v1/charge/throws`.
2. **The module swap, the owner's hands:** the ESP32 out and the Pico 2 W in the same socket, the debug probe moved to it. Before the swap a stored setting changed on the ESP32 (E3's second part). Then, by the agent: the Pico 2 W's settings copied and compared with the ESP32's copy (E3), the changed setting read back and put back; the head's Pico 2 W image flashed by the probe; `menu_tour --compare tests/menu_baseline/pico2_w`, `charge_cycle`; the ESP32's image refused by it (U2: `not_an_image` by its code); `stats` after a charge for the charge's cost against the ESP32's (F5: the ESP32's `charge_tick_us` 282/45 with every task on core 1, `charge_reading_us` 8,489/2,714); the step rates at the lowest and highest speed against the ESP32's (F5, by `motor`). By the owner: the same real throw as on the ESP32 (F5), and the 12864's two knob LEDs at #0f0f0f looked at (gate 3).
3. **The swap back,** the ESP32 in: its settings read and compared again (E3, back).
4. **The Pico W's `charge_cycle`,** at the owner's word on its hopper: its controller has no scale, so the tools cannot check its cup.
5. **The close, by the agent:** the manual's ESP32 section (`manuals/firmware_update_via_usb.md`, from step 1's U4); the ADR marked Built in its README, this file and the index; the PR opened with CI's first run of the new release job (not yet run on GitHub), its checks seen; the release's ESP32 files shipped at the owner's word after it (given: "Ship, after gate 7").

Also open, not in the list: T2 (the console's two lost replies, looked at, not fixed); the console's replies held while a charge has fallen behind (ADR-018 bounds the work that holds them). **ADR-018** (Draft, on main) waits for the owner's approval and starts after ADR-007 closes.

### The bench session, 2026-12-02

The owner at the bench, the ESP32 in the Pico 2 W's controller with the A&D, the hopper filled; then the Pico W on its own controller (a G&G JJ223BF on its port, its jumper in doubt, so no scale read), then the Pico 2 W on a new controller board with its motor drivers alone. The ESP32 ran `2.0.0-23-dirty` (`622fd054`, a build from the investigation of 2026-11-30) at the start: its settings copied first (`logs/adr007/gate7_bench/esp32_before`, 25 resources).

**On the ESP32**
- **U4, the person's way: passed.** The head built (`2.0.0-27`, `7349d027`, a clean tree); the owner held BOOT, pressed RESET, and in Chrome's esptool-js on COM9 erased the flash and wrote `build_esp32s3\full_install.bin` (1,596,800 bytes) at `0x0`, then RESET. The unit then: slot A, `2.0.0-27`, not on trial; its 25 resources the same as before the erase.
- **The module's LED: on, steady green, as the Pico W's.** On a joined station it is lit steady, not blinking (`led_interface_task`: a fast flicker while joining, a 1 s blink as the hotspot; the list above said "blinking", wrongly). Found **off** at the start of the session, on the old image after 2.7 days up and joined. On after U4's start, and still on after `wifi leave` and the rejoin 13 s later. A resend every second was offered and refused (the owner: "I want you to perform RCA by the code analysis. I don't feel like the patchy solution"). **The cause, found in the code and shown on the unit; both chips, since ADR-004:**
  - **What breaks:** the LED task (`led_interface_task`, `wireless.c`) sent a command only when its own idea of the LED changed, into the network task's queue of 5 with no wait, and took each send as done. The network task reads none while it joins or scans. A command the full queue refused was never sent again; once joined, the LED steady on, its idea never changes, and the LED stays on the last command the queue took.
  - **The path that leaves it dark:** a start whose first join fails (the mesh does so now and then), the unit on its hotspot, the LED blinking once a second; the minute's retry holds the network task up to 15 s (`WIRELESS_REJOIN_TIMEOUT_MS`), so a retry of more than five blinks drops the rest; joined, the queue's five shown at once, the LED on the fifth, and the LED task sends "on" only if its last idea was "off". A first join at the start cannot end dark (its 20 ms flicker fills the queue with on, off, on, off, on), nor can a rejoin from a station, which changes no state. v1.21 had the same queue and sends, but its hotspot never retried: ADR-004's retry opened the path. Whether this unit took it in its 2.7 days is not known: nothing logged its console then.
  - **Shown on the ESP32,** by throwaway images (not kept) of the old and the fixed code built with `RC_TEST_WIFI_FIRST_JOIN_FAILS`, the retry held 10 s or 11 s before its join, each LED command logged (taken or dropped by the queue, shown by the network task). Old code, four runs: 5 to 7 commands dropped in each held retry, the five the queue held shown at once at the join, ending "off", then "on" sent because the LED task's last idea, a dropped blink, was "off". The runs' phase stayed the same (the retry starts as a blink wakes the network task), so the other half, its last idea "on" and the LED left dark, follows from the code and was not caught. The fixed code, the same 11 s hold: the same drops and replay, then "on" sent again until taken, the LED on. Unheld, the retry took 4.1 s on this mesh: four blinks, nothing dropped.
  - **The fix** (`e322d686`): the LED task keeps what the queue last took and sends until the queue takes what the LED should show. The set-up's end, sent into the same queue unchecked, now says the hotspot stays when the queue refuses it (the scan's and the join's sends were checked already). The Pico images change in those two functions alone (`symbols_compare.py` against the release builds of 2.0.0-19: `led_interface_task`, `wireless_setup_done`; and the portal's gzip, its 171,178 characters the same, compressed in another run). Proven on the ESP32 alone: shared code above the chip (AGENTS.md, one unit for the application layer).
- **The servo gate's first real move: passed.** At the owner's word, a small move by the API: the gate enabled live, the first command to the middle (ratio 0.5, both servos 1.4 ms: the first command after an enable goes straight to its place, `servo_gate.c`, so the middle, away from both ends), then 0.6 ramped, then 0.5; then the stored settings put back (disabled). "Both moved fine."
- **F5, the owner's real throw, the ESP32's half.** AR2209,gr at 42.50 (the owner's "6.5CM" load on the Pico W), Load 1 pointed at it live, five throws started at the unit, the auto-tuner on:

  | Throw | Weight | Time | Coarse | Fine | Fine stop at | Fall |
  |---|---|---|---|---|---|---|
  | 1 | 42.56 | 8.36 s | 5.88 s | 2.49 s | 42.48 | 0.08 |
  | 2 | 42.56 | 9.10 s | 4.61 s | 4.49 s | 42.50 | 0.06 |
  | 3 | 42.56 | 6.04 s | 4.61 s | 1.43 s | 42.48 | 0.08 |
  | 4 | 42.54 | 5.79 s | 4.69 s | 1.10 s | 42.50 | 0.04 |
  | 5 | 42.56 | 5.95 s | 4.61 s | 1.34 s | 42.50 | 0.06 |

  Within 0.02 of each other, +0.04 to +0.06; the gains as stored throughout (fine kp 0.8889). The records: `logs/adr007/gate7_bench/esp32_throws.json`. **The Pico's half was skipped** (the owner, below), so no comparison.
- **F1, the calibration: passed.** Never run on the ESP32 before. The owner ran the powder part on AR2209 and the scale part from the screen and discarded both results; nothing stored changed (read after). The cup part was not run (it fills the cup to its brim).

  | | Found on the ESP32 | Stored (an earlier calibration) |
  |---|---|---|
  | Fine, coarse weight a turn | 0.8867, 10.38 | 0.8333, 10.84 |
  | Least speeds, fine and coarse | 0.02, 0.16 | 0.02, 0.16 |
  | Scale's settle | 573 ms | 550 ms |
  | Scale's lag, slowest flow to fastest | 832, 678, 577, 567, 528 ms | 971, 784, 621, 513, 537 ms |

- **F6, the two "no scale" refusals: passed.** `RC_TEST_NO_AND_FXI` (`build_esp32s3_no_and`) with the A&D's make stored: the start "the stored make (0) is not in this build: no scale reads, and a charge and a calibration are refused"; `GET /api/v1/scale` `driver` null; the API's charge start 409 `no_scale`; the console's `charge 30` and `calibrate scale` `no_scale`. `RC_TEST_SCALE_MAKE_UNKNOWN` (`build_esp32s3_make_unknown`): make 55 stored at its start, `driver` null, `saved` true, a charge 409 `no_scale`; then the head's image, which kept it: the scale page "Make ?", "no reading". The A&D's make stored again and the unit restarted: the A&D read.
- **The 12864's LEDs, one at a time, the others off** (the owner: "the knob colour on the ESP32 seems off"): each of knob LED 1, knob LED 2 and the backlight red, green, blue, white, 6 s each. "Orders are correct", none lit out of turn; at white the two knob LEDs differ, "one is warm, one is cold". Same bits to both, and both decode red, green and blue alike, so each LED's own channels differ: the parts. At the stored #0f0f0f the same difference shows as gate 3's "orange-ish and blue". Not seen on a Pico in this controller (skipped, below).
- **PWM3's two RGBW LEDs: passed** on the ESP32 and on the Pico W, each following knob LED 1 through red, green, blue, white and off. The Pico W's are brighter because its controller stores knob LED 1 at #ffffff, where this controller stores the default #0f0f0f: the setting, not the chip. **No firmware lights an RGBW LED's white:** the chip sends its white byte as 0 on both (`chip_leds_rp2.c`: `bits << 8` into a 32-bit shift; `chip_leds_esp32s3.c`: the white dropped), as v1.21 did (`pixel_grb << 8u`).
- **U5: passed.** `espefuse summary` (read only, COM9): no secure boot, no flash encryption, download mode on, no JTAG disabled, nothing write-protected; as gate 1 read it.
- The settings at the end the same as at the start, 25 resources (Load 8 renamed "E3-ESP32" and stored for E3's way back, named "Load 8" and stored again when that was skipped).

**On the Pico W** (`2.0.0-21`, its code the head's: the commits since change only the ESP32's code and documents)
- `charge_cycle`: `VERDICT PASS`, 30.000 of 30.000, 12.9 s to the cup's prompt; the cup check off by the owner's word, its hopper empty and the G&G not read. Its settings then the same as its gate 7 copy (`logs/adr007/g7_picow_before`). So the Pico W's runs at the ADR's end are whole: flash and `menu_tour` at gate 7, `charge_cycle` now.

**On the Pico 2 W, on a new controller board with its motor drivers alone** (the owner: "You can do all test on the Pico 2W which is on the probe")
- Flashed by the probe with the head (`2.0.0-27`); every record on that board's EEPROM read as it was (the board's own, written by an earlier firmware), `eeprom_kb=32`, both drivers found. No menu tour: a new board's settings are not its baseline's.
- `charge_cycle`: `VERDICT PASS`, 30.000 of 30.000, 10.2 s; the cup check off (no scale, no hopper).
- **F5's step rates, by the pin's own counter, as gate 4 counted the ESP32's:**

  | | Pico 2 W: counted / fed a second | ESP32 (gate 4): counted / fed |
  |---|---|---|
  | The lowest: fine at 0.01 rev/s | 281.64 / 281.63: 0.0% | 278.8 / 281.60: 1.0% slow |
  | The highest: coarse at 5 rev/s | 204,914 / 204,918: 0.0% | 203,365 / 204,604: 0.6% slow |

  The PIO makes what it is fed; the ESP32's RMT runs 0.6 to 1.0% slow (some 12 us of low between two transactions, gate 4).
- **The charge's cost, the same run on both** (`charge_cycle` on AR2208,gr, whose gains are the same on both controllers, coarse kp 0.025 and fine kp 2, never calibrated; on the ESP32 Load 1 pointed at it live, put back after): a reading's work at most 468 us and 98 on average on the Pico 2 W, 56,694 us and 7,940 on the ESP32; the 1 ms tick 295/30 and 1,201/19. Both throws the same (30.000 in 10.2 s). **Not like for like** (corrected the same evening): the fit runs only with the auto-tuner or the forecast on, and the Pico 2 W's controller has both off, so its throw had no fit; the ESP32's has the auto-tuner on. With it on, the Pico W took 66,114 us at most and the ESP32 55,713 (ADR-018's "Reproduced"): the RP2040 is as slow as the ESP32. First written here as the fit's doubles in software on the ESP32, which the measurement does not bear out. The charge's reading's work is ADR-018's.
- **U2, the Pico 2 W given the ESP32's image: refused.** `slot_trial --image build_esp32s3\app.elf --expect refused`: the ESP32's `app.bin` written by the probe into slot B (1,432 KB of its 1,792), then `update try`: "not_an_image: no whole image in the free slot", before any trial; slot A still running. So each chip refuses the other's image: the Pico W by its size (`413 too_large`, gate 6), the Pico 2 W as not an image, the ESP32 a Pico's (gate 6).

**Skipped at the owner's word** ("Skip those checks", asked whether a Pico should go into the ESP32's controller for them):
- **E3's way back**, a Pico reading what the ESP32 stored. It rests on E2 (every record laid out alike by both compilers, from both images' DWARF) and on the ESP32's saves through the spare slot (gate 3), not on a Pico reading the chip;
- **F5's comparison of the real throws** with a Pico on the same controller;
- **the knob LEDs' whites seen on a Pico** in this controller;
- the swap back and its settings' read, with nothing swapped.
- The Pico 2 W's own runs on its controller (its menu tour against its baseline): its images are main's byte for byte but for the commit's text and the seal (P4), so no code of the RP2350's own has changed.

### What V3's pins must give the firmware

Handed to V3's board (an ESP32-S3R8 on the controller; its pin map can still change, the owner), from what gates 1 to 6 met on the ESP32-S3-Pico. Each is what the firmware stands on; a board that gives it needs no change of code, only its own `src/boards/<board>/` (its pin map, its `sdkconfig.defaults`, its bootloader's hooks).

- **The console on GPIO19 and 20,** the S3's own USB (its Serial/JTAG port), brought to the board's USB connector: the console, `rc_run.py`, esptool's writes and the ROM's loader all use it (T2). The unit is found by the chip's MAC, its USB serial number.
- **The recovery by hand** (U4): BOOT (GPIO0) and RESET (EN) where a person can press them, the ROM's loader then on the same USB. GPIO0 used for nothing else.
- **Every motor pin quiet from power-on.** On the S3, STEP and DIR float from power-on until the bootloader's first hook takes them (gate 1; the module's chip has no pull on them, where the RP chips' pull-downs hold STEP low), and EN is held off only by the driver modules' own pull-ups (Mellow's Fly-2209: 20k). With the TMC2209s on V3's board, the board holds them: a pull-down on each STEP and DIR, a pull-up on each EN, so no driver is enabled and no STEP moves through the ROM's time and the bootloader's, before any code of ours runs (F7). The firmware's hook (`boot_hooks.c`) then takes them as early as ESP-IDF allows.
- **No motor pin, and no pin the firmware drives at its start, on a strapping pin** (GPIO0, 3, 45, 46) or on a pin that pulses at the start: GPIO43 (UART0's TX, the ROM's log), GPIO19 and 20 (the USB). Every pin of the module's map was found a plain input with no pull as the ROM and the bootloader left it (gate 1).
- **GPIO33 to 37 are the octal PSRAM's on an S3R8:** this module's map puts the fine motor's STEP and EN, the EEPROM's SDA and SCL and the 12864's reset button on them, free only because the S3R2's PSRAM is quad (gate 1). V3's map puts them elsewhere. The flash's pins (GPIO26 to 32) are never the board's either.
- **A counter's input on each STEP pin:** the step pulses (`step_pulses_esp32s3.c`) are made by the RMT and counted back by a PCNT unit reading the STEP pin itself through the GPIO matrix, so any pin that can drive an output serves, with no second pin and no wire between two.
- **The peripherals each part takes** (all inside the S3; a pin is the matrix's choice):
  - the RMT's four transmit channels: the two steppers and the two LED strips (the 12864's NeoPixels and PWM3's). Taken whole: the module's own LED went to SPI3 for want of a fifth;
  - two PCNT units: the steps counted on each STEP pin;
  - LEDC's timer 0 and channels 0 and 1: the servos at 50 Hz, 14 bits (their two widths within a period of each other: F8);
  - SPI2: the 12864; SPI3: the module's LED (a WS2812 on GPIO21 here; V3 may have none);
  - UART1: the scale (19,200 by default); UART2: the TMC2209s' one-wire line; UART0: the ROM's log, no part of ours;
  - I2C0: the CAT24C256 at 0x50, the controller's own EEPROM (E1), its WP and address pins grounded as on V2.1.
- **The flash: at least the two 4 MB image slots after the bootloader and the tables**, slot B ending at 0x820000 (`partitions.csv`, M4): a 16 MB chip, as this module's. The slots are the same on every ESP32 board, so one update image serves every unit of the chip.
- **The PSRAM's kind in the board's folder** (M2): octal on the S3R8 (`CONFIG_SPIRAM_MODE_OCT`), its size found at the start (M1).
- **For the bench, not for users:** a USB-UART bridge with the usual two-transistor reset on EN, beside the S3's own USB on one hub, as this module's CH343: `rc_run.py`'s power cut pulls EN through it, a power-on as the S3 reads it. Without one the power cut falls back to the USB's own reset of the digital core, which keeps RTC memory, and `update --expect power-trial` reads the cut trial as not confirmed rather than as a power cut.

## Closed, 2026-12-02

Built, at the bench session with the owner (above). Each requirement is shown where its gate says, but for these, each at the owner's word:
- **Accepted as they stand** ("Accept all", asked to accept the six as recorded and close):
  - T2: two console replies lost in some 10,000 commands (ESP-IDF's USB console drops what the PC does not read within 50 ms; a test run's loss, no user's);
  - F7: the S3's STEP and DIR float through the ROM's time, EN held off by the driver modules' pull-ups; the pulls are V3's board's ("What V3's pins must give the firmware");
  - M5: CI prints ESP-IDF's own size report, not `size_report.py` taught the S3's map;
  - B2: ESP-IDF found where Espressif's installer put it (`configure_idf.ps1`), CI in Espressif's container of the same tag; no script of ours fetches it;
  - F3: the index and schema compared with the Pico W's v2.0.0 recording, not the Pico 2 W's;
  - F5: the ESP32's steps 0.6 to 1.0% under the rate fed, where the Pico 2 W's are exact; the owner's throws on the ESP32 within 0.02 of each other.
- **Skipped** ("Skip those checks"): E3's way back, F5's real throws compared with a Pico on the same controller, the knob LEDs seen on a Pico in the ESP32's controller (the bench session, above).
- **Fixed here, both chips** ("Fix it here"): the network LED left dark after a retry from the hotspot (the bench session, above). With gate 5's mDNS names, the second bug of both chips this ADR fixed; the Pico images differ from main's by those two alone.

**Handed on:**
- to **ADR-018** (Draft): the fit's cost on the ESP32 against the Pico 2 W's, written into its "What we know";
- to **V3's board**: "What V3's pins must give the firmware", above;
- **the release's ESP32 files** ship with the next release after the merge (the owner, gate 7: "Ship, after gate 7").
