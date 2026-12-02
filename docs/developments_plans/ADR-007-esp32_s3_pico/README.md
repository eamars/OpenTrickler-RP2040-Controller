# ADR-007: the same firmware on the ESP32-S3-Pico

Status: **Built** 2026-12-02, closed at the bench session with the owner ([progress](progress.md), "Closed"): every gate built and proven on the ESP32-S3-Pico, U4 by the owner's hands, the Pico W and the Pico 2 W run at the end; six departures accepted by the owner, and three checks that needed a Pico in the ESP32's controller skipped at the owner's word. Before that: **Open** 2026-11-29: approved by the owner as written, with its requirements, its seven gates and what was proposed under "To settle" (ESP-IDF v6.1, slots of 4 MB to be checked against the image in gate 2). **Gate 1 passed the same day** ([progress](progress.md)): every pin of the map works in the V2.1 controller's socket, GPIO33 to 37 among them. Drafted 2026-11-13; its requirements and gates written 2026-11-29 with the owner's four answers of that day.

## What we want

The ESP32-S3-Pico, in the controller's Pico socket, runs the same application: the same menu, the same charge, the same web UI, the same settings. Nothing changes for a Pico W or a Pico 2 W, and a controller board's EEPROM reads the same whichever chip is in its socket.

## Owner's direction

**2026-11-13**
- Support the ESP32 platform.
- A compatible dev kit is connected to this computer and should be pin to pin compatible: the Waveshare ESP32-S3-Pico (https://docs.waveshare.com/ESP32-S3-Pico).
- One implementation above the chip.

**2026-11-29**, before any code:
1. "Plan ahead on stage gates."
2. "Making sure you are not altering the functionality. The existing functions must be preserved."
3. "Do not assume the RAM and Flash size, the future OpenTrickler board will have more PSRAM and FLASH. So allocate the budget dynamically."
4. "Do not alter the functionality, flash/eeprom allocation for existing pico based devices."
5. "EEPROM must be compatible with Pico device."
6. "And much more. I need you to list all requirements." They are under [Requirements](#requirements), each with the owner's number it serves.
- "The real ESP32 device is connected on COM10/9."

**2026-11-29**, on the agent's four questions:
- The chip read now, read only, before approval: yes (below, "On the board").
- On "allocate the budget dynamically": "The future version will share the same hardware as OWMC." That is the Open Weapon Mount Computer's ESP32-S3R8, with 8 MB of octal PSRAM and 16 MB of flash (its firmware's `sdkconfig.defaults.esp32s3`: `CONFIG_SPIRAM_MODE_OCT`, `CONFIG_ESPTOOLPY_FLASHSIZE_16MB`; two slots of 4 MB in its `partitions.csv`), as V3 reuses it (V3's REQ-REUSE-001). Read here as M1 to M4 below: one firmware for this module's 2 MB of quad PSRAM and that hardware's 8 MB of octal, nothing assumed, the application's own sizes kept.
- The bench: one controller board, the module swapped: the Pico 2 W and the ESP32 take turns in its socket, so the same EEPROM is read by both (E3).
- V3: "V3 is still not made. The pin map can be changed if needed." So V3 is a later board, and its pins can still follow what the firmware needs: this ADR hands those needs on at its close (gate 7).

**2026-11-29, the approval:** "Approve.", asked "Approve ADR-007's plan and its gate 1?". The plan as written, its proposals under "To settle" with it, and gate 1.

**2026-11-29, during gate 2:**
- ESP-IDF v6.1 kept though it carries mbedTLS 4.1 where the Pico SDK has 3.6.6: "v6.1, as approved".
- "No. For ADR-017, no Pico until the final sign off of the plan. Before that, you shall make sure the Pico W/2W builds are binary identical, with exception of any bug you noticed, or update of dependencies. For dependency update, you shall provide your justification stating why and how. I'm leaning towards no update unless absolutely necessary." ("ADR-017" read as this ADR.) P4 is written so.
- "you shall prioritize on ESP32 port, no worry about Pico builds (in fact, don't build for Pico until the end of the ADR-017). Bottleline: You will not spend any time or token on polishing the software, until you have the full functional ESP32 build. Code cleanup and other compliance work shall be left until the end of the ADR." Read here as: gates 3 to 6 make the ESP32 do everything a Pico does first; the Pico's comparison, the cleanup and the compliance work (warnings, budgets in CI, the stacks' tidying, the docs) go to gate 7.

## Why here

It is the proof of ADR-006. A seam with one platform behind it is a guess. It comes after ADR-016 (the owner, 2026-11-28), which closed 2026-11-29; no ADR is open.

## What we know

**The board** (Waveshare's page and pinout drawing, 2026-11-13; not checked on the board)
- ESP32-S3R2: two cores at 240 MHz, 512 KB RAM, 2 MB PSRAM in the package (quad: the R2 is the quad kind).
- 16 MB flash (W25Q128).
- USB-C with a CH343 serial chip and a CH334 hub chip. The page does not say which pins the serial chip serves, or whether the chip's own USB is behind the hub.
- A WS2812 LED on GPIO21, a BOOT button on GPIO0, a reset button.
- Power, ground, RUN and 3V3_EN are on the pins where a Pico has them.

**On the board** (2026-11-29, read only at the owner's word: esptool 5.6.0's `flash-id` and `espefuse summary` on COM10, from ESP-IDF v6.1's tools; nothing written, the chip reset after)
- **The chip:** ESP32-S3 (QFN56), revision v0.2, 240 MHz, a 40 MHz crystal; MAC `d0:cf:13:51:18:a4`.
- **The PSRAM:** 2 MB, AP Memory's 3.3 V part, in the package (eFuse `PSRAM_CAP` 2M, `PSRAM_VENDOR` AP_3v3): the R2's quad kind, as the page says.
- **The flash:** Winbond (`ef`), device `4018`, 16 MB, quad lines, 3.3 V by eFuse: the W25Q128.
- **Nothing one-way is set:** no secure boot, no flash encryption, download mode on, no JTAG disabled.
- **JTAG goes to the S3's own USB** (`DIS_USB_JTAG`, `DIS_PAD_JTAG` and `STRAP_JTAG_SEL` all 0): by the ESP32-S3's reference manual, from memory, GPIO39 to 42 then come up as plain pins. Gate 1's pin test shows it. The same USB carries a JTAG that ESP's OpenOCD (installed here, `C:/workspace/esp/tools/openocd-esp32`) can use, as the probe does on the Pico.
- **The ROM prints its start on both** UART0 and the USB (`UART_PRINT_CONTROL`, `DIS_USB_SERIAL_JTAG_ROM_PRINT`).

**On this PC** (checked 2026-11-29)
- **The ports**, from Windows' list of devices: COM9 is an Espressif USB Serial/JTAG (303A:1001), the S3's own USB; COM10 is a CH343 (1A86:55D3), and esptool reached the S3's ROM loader through it, so it serves UART0. The hub carries both. **A second pair is plugged in, COM14 (303A:1001) and COM15 (CH343)**: another ESP32-S3 board, not this ADR's, never to be touched by a tool of ours. COM3 is the debug probe.
- **ESP-IDF v6.1** is installed (`C:/workspace/esp/frameworks/esp-idf-v6.1`, `git describe` v6.1), beside v5.5.2. The reference project, the Open Weapon Mount Computer's firmware (`C:/workspace/OpenWeaponMountComputerFirmware`), builds on it in CI (`espressif/idf:v6.1`). ADR-006's paper check read v6.1.1's documentation.
- **No module of ours has an ESP-IDF v6.1 component's name** (our module folders against its `components/`).
- **98 includes of FreeRTOS's headers by their bare names** (`FreeRTOS.h`, `task.h`, `semphr.h`, `queue.h`...). ESP-IDF's FreeRTOS gives the kernel's headers only as `freertos/<name>.h` (its `components/freertos/CMakeLists.txt`); only `FreeRTOSConfig.h` and the port's are also given bare.
- **The reference project patched ESP-IDF's USB Serial/JTAG driver** (its `components/esp_driver_usb_serial_jtag/README.md`): in v6.1, after three late ticks the port counts as gone for one tick, a write in it fails and newlib drops the rest of the `printf`. About 10 console lines and replies lost in 5 minutes before the patch; none in an hour after it. Its remote control runs over that port (`tools/remote_control/rc_run.py`, "opening the port may reset the board").
- **`tests/release_records.py` already compares two images' records** from their DWARF ("with two ELFs, every record laid out the same in both (ADR-007: the RP2040's compiler against ESP-IDF's)").
- **The release's manifest is read by the unit's own key** (`update_poll.c`: only `images.<takes>.`, where `takes` is `pico_w_a`, `pico_w_b` or `pico2_w`). A key for the ESP32 should be passed over by every unit on 2.0.0 or later: read in the code, not shown.
- **The board's name comes from the Pico SDK** (`system_board_name()`, `PICO_RP2350`): an ESP32 build would call itself `pico_w` (ADR-006's review).
- **The update's note at 12 KB** (`update_note_t`, `update.c`) holds the slot tried, how far its trial got, and how the last update ended, with the version running when it was written. It lies on the controller board, not the module. An ESP32 fitted to a controller a Pico left on the same version would read that note as its own.
- **The Pico W's own LED** shows the radio's state (`chip_net_led`, from `wireless.c`). This board's LED is a WS2812, and the S3 has four RMT transmit channels: the two steppers and the two LED strips take them all (ADR-006's paper check).

**The future board: the Motor Expansion Board V3** (its repository, `C:/workspace/RaspberryPi-Pico-Motor-Expansion-Board/motor_expansion_board_v3`, read 2026-11-29)
- An ESP32-S3R8 fitted on the board in place of the Pico (REQ-MCU-001): **8 MB of octal PSRAM** in the package and **16 MB of flash** (OQ-004); two TMC2209s on the board; the Mini12864 kept on its V2 headers, and a 3.5 to 4 inch QSPI display beside it, one at a time (REQ-DISP-001 to 004).
- **Its pins are its own** (`research/PIN_CAPABILITY_CHECK.md`): the scale on GPIO15/16, the TMC line on 17/18, the steppers on 38 to 42 and 48, the EEPROM's I2C on 7/8, the display on 9 to 14 and 43/44 (UART0's pins). The octal PSRAM takes GPIO33 to 37, where this module's map puts the fine motor, the EEPROM and the reset button. The motors' EN is pulled off at reset (OQ-016).
- **The CAT24C256 stays**, at 0x50 (its independent review): the EEPROM's records are the same chip's on both.
- The console must be the S3's own USB there: UART0's pins go to the display.
- Its firmware is out of that repository's scope (DEC-022): it is this one's, a later board.

**Our signals, by the pin they sit on** (this module, in the Pico socket)

| Signal | Pico | ESP32-S3 | | Signal | Pico | ESP32-S3 |
|---|---|---|---|---|---|---|
| Scale TX, RX | GP0, GP1 | 11, 12 | | Encoder A, B | GP15, GP14 | 40, 39 |
| Coarse DIR, STEP, EN | GP2, GP3, GP6 | 13, 14, 17 | | Display CS, SCK, MOSI | GP17, GP18, GP19 | 41, 1, 2 |
| TMC UART TX, RX | GP4, GP5 | 15, 16 | | Display A0, reset | GP20, GP21 | 4, 5 |
| Fine DIR, STEP, EN | GP7, GP8, GP9 | 18, **33, 34** | | Encoder button | GP22 | 6 |
| EEPROM SDA, SCL | GP10, GP11 | **35, 36** | | Servo 0, 1 | GP26, GP27 | 7, 8 |
| Reset button | GP12 | **37** | | LED PWM3 | GP28 | 9 |
| Neopixel | GP13 | 38 | | (Pico's ADC_VREF pin) | pin 35 | 10 |

- **GPIO33 to 37.** Waveshare's page says they are used by octal PSRAM. The fine motor's STEP and EN, the EEPROM and the reset button land on them. **Free on this module** (gate 1): Waveshare's schematic takes them to the header only, and the board drove and pulled each with its quad PSRAM whole throughout. V3's S3R8 takes them (above).
- **The Pico's pin 35** is ADC_VREF. On this board it is GPIO10. Not connected on V2.1 (its netlist; gate 1).
- No strapping pin (0, 3, 45, 46) is on the header.
- GPIO39 to 42 can serve as the chip's JTAG pins; the encoder and the display's CS sit on them. They come up as plain pins (gate 1).
- **At reset**, the RP chips' pins come up with their pull-downs on, so a STEP pin does not float before the firmware sets it. **The S3's STEP and DIR float** from power-on until a firmware takes them, with nothing on the controller or the driver modules to hold them; the bench's driver modules hold EN high, so the drivers stay off meanwhile (gate 1).
- **The power path:** USB's VBUS reaches VSYS through a Schottky diode on the module, so the controller's 5 V cannot back-feed the PC, as with a Pico (gate 1).

**What ESP-IDF gives in place of the Pico SDK**
- The owner's notes on issue #83: step pulses by the RMT peripheral (ESP-IDF's stepper example), the LEDs by RMT (`led_strip`).
- Two application slots with rollback, for updates.
- The reference project builds on ESP-IDF 6.1, with LVGL, OTA, a console and Wi-Fi set-up already working there.
- ADR-006's progress has each of our platform calls beside the ESP-IDF call that would give it, and what differs ("Each call against ESP-IDF, on paper"). What it left to here: the fault's hook has no public counterpart (a linker wrap of the panic handler); the step pulses' stop by registers is HAL's; whether two RMT transactions follow with no gap; whether `esp_ota_end` checks the image's appended hash; whether RTC memory keeps the trial's note across a watchdog restart; the two servo widths take effect a period apart, not at one moment; the chip's id is 6 bytes, ours 8; ESP-IDF's network is events, with no join timeout; the console through a probe is not RTT there.

**From the code**
- Settings are in the EEPROM on the controller board. A controller that changes its module keeps its EEPROM, so the settings follow if both chips read the same layout (ADR-006).

**Handed on by ADR-006** (2026-11-27, Draft; ADR-006 builds none of this, the owner: "For ADR-006 I don't want to include ADR-007 changes")
- Every module is a folder whose build file makes one call, `ot_module`, with the arguments of ESP-IDF's `idf_component_register` and no others. Here the call gets its ESP-IDF branch, which passes them on, as LVGL's own build does; and an `idf.py` project whose component folders are ADR-006's layer folders. A module's name is its folder's, no two the same, as ESP-IDF needs.
- `platform/esp32s3/` behind ADR-006's interfaces, and `boards/esp32s3_pico/`: its pins, its modules, each module's optimisation, and ESP-IDF's own settings (sdkconfig) in place of `FreeRTOSConfig.h`, `lwipopts.h` and `mbedtls_config.h`.
- Stored enums are written as fixed-width types by ADR-006, so a record's bytes no longer hang on an enum's size (one byte with the Pico's compiler; four with ESP-IDF's, as far as is known, not checked). Whatever else the two compilers lay out apart is checked here: every record's size and offsets, by both.
- ADR-006's PC build is the modules' second build before this one.
- Found by ADR-006's review (2026-11-28), each to settle here:
  - `system_board_name()` (`src/services/system/system_control.c`) reads the SDK's `PICO_RP2350`: an ESP32 build would call itself `pico_w`, and the update's board check would take a Pico W's image for its own. The board's name should come from the board's folder.
  - lwIP's internals, `lwip/stats.h` and `lwip/memp.h`, are included outside the platform (`api_v1.c`, `http_server_console.c`), for the `net` counts. ESP-IDF builds lwIP with pools of its own.
  - Whether `bool` and the alignments are the same with ESP-IDF's compiler, and whether it takes `enum : uint8_t` in its C mode (ADR-006's gate 8).

## Requirements

The owner's number each serves is in brackets. "Shown" says how; the gate that shows it is under [Gates](#gates).

### The same function [2]

- **F1. Every function of the base build, as on the Pico 2 W.** The menu and its screens; the charge, the cleanup and the calibration; the auto-tuner as it is (AGENTS.md: not touched); the powders and the loads; the ten makes of scale and the simulated scale; the TMC2209s; the servo gate; the LEDs; the portal and its set-up from the hotspot's captive portal; API v1 with its index, schema, events, stream, throws, guide, PIN and hello; the update over Wi-Fi, offered at the screen and on the web; the console and the remote control. Nothing left out, nothing added.
- **F2. One implementation above the chip.** No file outside `platform/` and `boards/` includes ESP-IDF's own headers (`esp_*`, `driver/`, `hal/`, `soc/`, `rom/`) or the Pico SDK's, and nothing above the platform asks which chip it is on. `tools/module_graph.py` holds it for both builds.
- **F3. The same answers.** The API's index and schema the same on both but for what a unit says of itself (its board, version and id); the same pages. Shown by `tests/web_test.py --record` from the ESP32 against the Pico 2 W's recording.
- **F4. The same screens.** `menu_tour --compare` against the Pico 2 W's baseline, picture for picture, but the pages that name the board or an address.
- **F5. The same timing where the powder or a person sees it.** The step rates, the lowest and the highest, on a logic analyser as the Pico 2 W's; the motors fed every millisecond with no late feed in a soak with `--load`; a throw's time and accuracy as the Pico 2 W's with the same profile (the owner's real throw).
- **F6. The same safety, each rule shown on the ESP32.** The tricklers move only on a real, fresh reading (ADR-013: `charge_fault`; `sim bad`, which gives NaN there where the Pico W's float code gives infinity); no feed, no steps; a fault stops the motors first (ADR-012: `pulses`, in its ESP32 form: a reset, an abort, a panic, a watchdog); a stored make the build lacks runs nothing in its place (ADR-006, gate 9); no EEPROM or no scale refuses a charge (ADR-017).
- **F7. The motors' pins safe from power-on.** No STEP floating and no driver enabled through the ROM's and the bootloader's time, before the firmware takes the pins. Measured on the board, with the controller's own pulls.
- **F8. Each platform interface keeps the rules its header writes** (ADR-006, "How an interface is made"). A rule ESP-IDF cannot hold (above: the servos' one moment, the fault's hook, the id's 8 bytes) changes only with the owner's word, and the Pico's side stays as it is.

### The Pico boards untouched [4]

- **P1. The flash and RAM as they are:** on the Pico W the bootloader and the slots at their offsets and sizes, on the Pico 2 W its partition table; the full installs; the FreeRTOS heap (112 KB and 144 KB), lwIP's 40,960 bytes, LVGL's 14 KB, every task's stack and priority, every module's optimisation.
- **P2. The EEPROM's map as it is**, slot for slot (`eeprom.h`).
- **P3. The release's Pico files and manifest keys as they are** (`pico_w_a`, `pico_w_b`, `pico2_w`, their full installs), and their build commands and scripts.
- **P4. The Pico's images binary identical to main's** (the owner, 2026-11-29), but for a bug's fix, or a dependency's update given with why and how (the owner leans to none): compared byte for byte by `tools/image_compare.py` (every file of each build, the version's and the commit's text and the seal the only bytes that may differ), the release's five builds among them. **No Pico is built or run until the ADR's end:** the comparison then, and the Pico runs on the probe (`flash`, `menu_tour --compare`, `charge_cycle`) with the final sign-off. `module_graph.py`, `host_test.py` and `release_records.py` pass.
- **P5. Shared code changed only where ESP-IDF needs it, and the least.** Three are known: the FreeRTOS includes' spelling, the board's name from the board's folder, lwIP's internal counts behind an interface. Each further one is written in progress.md with why.

### The EEPROM, the Pico's [5]

- **E1. The same chip, address and map:** the CAT24C256 at 0x50, `eeprom.h` as it is, on this module and on V3. The spare slot, the 15 KB kept empty, the lock, a save whole or not at all, the I2C's time limit, the erase and its refusal on a trial: as the Pico has them.
- **E2. Every record laid out as the Pico's compiler lays it.** `release_records.py --elf <a Pico's> --elf <the ESP32's>` passes, the floors (v1.21, v2.0.0) held by the ESP32's image too. Shown before the ESP32 reads its first byte.
- **E3. Both ways, every value meaning the same.** A controller board set up by a Pico read by the ESP32 with every setting the same; one changed on the ESP32 read back by the Pico; a settings' copy of one restored onto the other. The stored values that touch the chip mean the same: the Wi-Fi's security, the servos' widths, the motors' currents and microsteps, the scale's rate and format, the LEDs' order, the display's settings. Where the chip cannot give a value exactly (a servo's width, 14 bits on the S3), the nearest, said here.
- **E4. No record or field for the ESP32 alone:** the application is the same. One ever needed is appended by AGENTS.md's rules, in a slot free on a 128 kbit chip.
- **E5. No setting of ours in the chip's flash.** ESP-IDF's Wi-Fi keeps its settings in RAM (`WIFI_STORAGE_RAM`); its NVS holds only the radio's own calibration. The EEPROM is the one store, so the settings follow the controller board, not the module.
- **E6. What a chip writes of itself is not read by another as its own.** The update's note at 12 KB (above): an ESP32 fitted to a controller a Pico left, or the reverse, must not take the other's trial or last result for its own. Settled in gate 6, the Pico's record left as it is if it can be.
- **E7. The unit's id is the module's, as today.** A controller moved from a Pico to the ESP32 takes the ESP32's name on the network and its hotspot's key, as with another Pico today. The 8 bytes are made from what the S3 gives (its MAC's 6, or its 16-byte unique id), and ADR-008's two hashes are kept as they are.

### Memory and flash found, not assumed [3]

- **M1. No flash or PSRAM size written down as known**, in the code or the ESP32's build. At each start the firmware reads what the chip has (the flash, the PSRAM, the internal RAM free) and says it (`stats`, the start's log).
- **M2. The PSRAM's kind is the board's, its size the chip's.** Quad on this module's S3R2, octal on the S3R8 of OWMC's hardware, which the future board shares (the owner), each set in its board's folder (it cannot be found at start: ESP-IDF builds for one kind). The size is found at start. A chip with none, or less than it needs, says so at start, and what cannot run refuses (fail early).
- **M3. Our allocations by what they need, not by where the RAM lies.** What DMA, an interrupt or a flash write touches from internal RAM; large buffers from PSRAM where there is one. The sizes the application keeps (the 32 throws, the 64 events, the web's six slots, LVGL's pool, the stacks) are the Pico 2 W's, so it behaves the same; growing them with the RAM found is not done here (to settle).
- **M4. The image slots are the same size on every ESP32 board**, so one update image serves every unit of that chip. They are fixed for good at a unit's first install (an update never rewrites the partition table, as on the Pico), and sized by the image and its growth (ADR-005), not by the chip's flash. The flash past them is found at start and left for a later ADR.
- **M5. ADR-005's budgets kept for the ESP32:** flash by module (`size_report.py` taught ESP-IDF's map), RAM at link time, the heap's low marks at run time, printed by CI as for the Pico.

### The build [2, 4]

- **B1. One tree, two builds.** Each module's build file the same one call, `ot_module()`, given its ESP-IDF branch: `idf_component_register`, every module linked whole (the hard fault's handler, ADR-006), every module compiled with the image's definitions (`RC_TEST_*`, `FEATURE_*`). An ESP-IDF project whose components are our module folders; `platform/esp32s3/`; `boards/esp32s3_pico/` with its pin map, sdkconfig, partition table, modules and each module's optimisation.
- **B2. ESP-IDF's version written once,** in `toolchain.env`, with its managed components locked (`dependencies.lock`: mDNS, the LED strip); fetched by the set-up scripts on Windows and Linux; CI builds the ESP32 image on every build from the gate that first makes one.
- **B3. Third-party code:** LVGL is our submodule with our `lv_conf.h` and fonts, not a managed component; lwIP, mbedTLS and FreeRTOS are ESP-IDF's, set by sdkconfig to what the Pico's settings give: the tick at 1000 Hz, the stack and allocation checks, sockets and TCP connections enough for the server's six slots and its stream cap, a send buffer of the web's measured size.
- **B4. Every test build with a meaning on the ESP32 builds there too** (`RC_TEST_*`, `HTTPS_TEST_CA`), so its proofs are the same runs.
- **B5. No module of ours takes an ESP-IDF component's name**, held by a check.

### Updates and recovery [2]

- **U1. The update over Wi-Fi by ESP-IDF's two slots and its rollback**, behind `update_slots.h`: the same job, offer, trial and its watchdog, confirmation on the network, going back, refusals and events.
- **U2. An image says its board** (`esp32s3_pico`, from the board's folder) **and its version**, read as the Pico's are. The ESP32 refuses a Pico's image and every Pico the ESP32's (`wrong_chip`, `wrong_board`); no going back to an older version.
- **U3. A release carries the ESP32's update image and full install under its own key**, and a unit on 2.0.0 or later polling that manifest is still offered its own. Whether a release gives the ESP32's files to users is the owner's word at the close.
  - **One release train** (the owner, 2026-11-29: "I don't want to keep it complicated"; asked to write one train into U3, "Yes, and proceed"): every release carries every target it ships, all built from one commit at one version, as `build_release.py` makes them, and the unit takes its own image by its board's key. A fix for one target alone is still a release of every target, its note saying which boards it changes. No target has a version of its own, nor any part of the firmware.
  - Why: a unit reads only the newest release (v2.0.0's poll: GitHub's latest, or the first of the beta list), and a check whose release lacks the unit's image fails ("the release has no image pico2_w"). A release made for some targets alone would show the others' units a failed check, and a unit behind would miss a release of its target that is no longer the newest. Each release's manifest could carry forward every other target's newest image by its address (`url`, which v2.0.0 reads), at the cost of the release script finding each target's last release; not needed while every release carries every target. Most fixes are every target's anyway: only `platform/` and `boards/` differ by chip.
- **U4. Recovery by USB from the ROM's loader** (BOOT held, reset): a full install that wipes the flash and writes the bootloader, the partition table and slot A, by a way a person can use, written in a manual.
- **U5. Nothing one-way on the chip:** no eFuse burned, no flash encryption, no secure boot, by any build or tool.

### The bench and the tools [2, 4]

- **T1. The bench rules as they are**, the ESP32 included: no contact until the owner says the bench is ready, each session; the cup checked by the tools; the motors may turn; the hopper empty unless said.
- **T2. `rc_run.py` drives the ESP32 with the same commands and verdicts:** written by esptool, its console on the S3's own USB (COM9 here), the `@` lines as on the Pico. ESP-IDF's panic, abort, assert and watchdog lines count as failures. No console line lost (the reference project's patched driver, above).
- **T3. A tool finds its unit by the unit's own id, never by a default port:** another ESP32-S3 is on this PC.
- **T4. The Pico's tools and runs unchanged.**

## What we do

- **The ESP-IDF version: v6.1**, the reference project's, installed here, and the one ADR-006's paper check read (proposed).
- **`ot_module()`'s ESP-IDF branch and one ESP-IDF project** (B1). Where the project's top file lies is the first gate's to try: the root `CMakeLists.txt` is the Pico SDK's.
- **The FreeRTOS includes:** the Pico's 98 left as they are if ESP-IDF's branch can give the kernel's folder bare to our modules; written `freertos/` on both only if it cannot (P5).
- **`platform/esp32s3/`** behind ADR-006's interfaces: step pulses by RMT with a PCNT counting each STEP pin; the LEDs by RMT; the servos by LEDC; the serial ports, the display's SPI and the EEPROM's I2C by ESP-IDF's drivers; Wi-Fi and the hotspot by ESP-IDF, its DHCP server, a DNS server on a socket for the captive portal, mDNS by its component; our HTTP server (ADR-003) on its lwIP's sockets; the slots by its OTA calls; the console on its USB Serial/JTAG.
- **`boards/esp32s3_pico/`:** the pin map above as its own file (a board's pins are its own, as V3 shows), quad PSRAM, its partition table.
- **The slots: 4 MB each, proposed** (the reference project's), checked against the image's size in gate 2 before it is fixed, since it is for good (M4).
- **Peripherals counted before they are given:** RMT transmit 4 (two steppers, two strips), PCNT 2 of 4, UART 2 of 3 (the scale, the TMC line), I2C 1, SPI 1 (SPI2), LEDC 2 channels. The board's own LED, a fifth WS2812, by the LED strip's SPI back end on SPI3, or the radio's LED not shown on this board (the owner's word): gate 3.
- **The motors' task on the core the Wi-Fi does not run on**, its interrupts safe while the flash is written, as F5 and F6 need: gate 4 measures it.
- **The tools:** `rc_run.py` given a serial transport and esptool beside its probe and openocd, by `--board esp32s3_pico`, its commands unchanged (T2, T3). What the reference project's runner learned is taken from it.
- **The board's own LED** (GPIO21) for what the Pico W's on-board LED shows today.
- **USB recovery** is the chip's ROM loader, entered with the BOOT button. Shown, as on the Pico.
- **Its tier.** With 16 MB it can carry the extended modules (ADR-005); none is added here (F1).

## Gates

Each gate approved and built on its own, proven on the board before the next, and mergeable by a PR of its own; the ADR is Open from the first until the last closes it. Every gate ends with P4 on the Pico's two images.

### Gate 1: the board, before any code of ours

- **On paper, no contact:** the V2.1 controller's schematic (what the Pico's pin 35 carries; the pulls on STEP, DIR and EN; the 5 V path) and the Waveshare's (USB and VSYS together; what GPIO33 to 37 meet). A USB cable and the controller's supply together are checked for back-feed before the module goes in the socket.
- **On the board, the bench ready:** the chip read, read only (done 2026-11-29, above, "On the board"); a pin test outside the tree (each pin of the map driven and read back, one at a time, 33 to 37 and 39 to 42 among them); each motor pin from power-on to the test's start on a logic analyser; which port resets the chip when opened.
- **Its end:** a table in progress.md, each pin passed or not. If 33 to 37 are not free, the work stops and the owner decides (a different module, or a changed controller board).
- Requirements shown: F7 in part, M2's kind, T3.

**Passed 2026-11-29** ([progress](progress.md)): five runs of the pin test (`tools/esp32s3_pin_check`) in the V2.1 controller's socket, each 27 of 27 pins as the netlist says and the PSRAM whole; GPIO33 to 37 free; the power path as a Pico's; the unit's console found by the chip's MAC. Two things for the later gates: the S3's STEP pins float until a firmware takes them (gate 4), and the S3's own USB goes away for 0.3 s at each restart (gate 2's tools).

### Gate 2: the tree built by ESP-IDF, to the console

- `ot_module()`'s ESP-IDF branch, the project, ESP-IDF v6.1 in `toolchain.env`, CI (B1, B2, B5); the shared changes (P5).
- `platform/esp32s3`'s system, task and console calls. Every other interface answers that its part is not there (the radio not started, no I2C reply, no step pulses...), so the firmware's own fail-early paths run, each said once at the start.
- The partition table and the memory found, printed at start (M1, M2, M4); the image's size against its slot.
- `rc_run.py`'s ESP32 transport: `flash`, `send`, `reset`, `watch` (T2, T3).
- Proof, on the board off the controller: the image starts, the console answers `state` and `stats`, each absent part said, no panic in a 10 minute `watch`; **`release_records.py` with both images' ELFs passes (E2)**; `module_graph.py` passes on both builds (F2); on the Pico on the probe, P4 (shared files change here).

**Built 2026-11-29** ([progress](progress.md)), on `adr007_gate2`: the whole tree links under ESP-IDF v6.1 (937 KB, 22% of its slot) and runs on the board, in the controller's socket (the image drives no pin), each part not built yet answering as absent and the firmware's own fail-early paths taking it; `rc_run.py --board esp32s3_pico` flashes, sends and resets it, and a 10-minute watch passes; every stored record is laid out as the Pico's compiler lays it (E2); both Pico images are binary identical to main's but for the commit's text and the seal (`tools/image_compare.py`). What differs from the plan:
- **ESP-IDF v6.1 carries mbedTLS 4.1** (the Pico SDK 3.6.6): kept at the owner's word, the three mbedTLS users each with a 4.x branch beside their 3.6 lines;
- **the modules' build files are as they were** but three, each naming its own target by a variable: a wrapper in the build folder makes each module a component, as ESP-IDF reads a component's file first in a script where `ot_module` is not;
- **the chip's id is the flash's unique id**, not the MAC, which the S3 sends on the air;
- **the ESP32's differences are its own:** the start-up's start of the scheduler wrapped by the linker on the ESP32 alone; lwIP's counts read as before where lwIP keeps them, "uncounted" where it keeps none;
- **no Pico run** (the owner): the Pico images compared byte for byte in its place, the runs at the ADR's sign-off;
- **the S3 takes more stack** than the Pico for the same code: measured with each part running in gates 3 and 4.

### Gate 3: the unit at rest: storage, the screen, the controls, the LEDs

- The I2C for the EEPROM, the SPI for the UC1701, the pins' edges for the knob and buttons, the LED strips and the board's LED. In the controller's socket.
- Proof: the settings a Pico 2 W left read the same, field for field against its copy, and one changed on the ESP32 read back by the Pico 2 W (E3, first part); `menu_tour --compare tests/menu_baseline/pico2_w` (F4), `reach`, `knob`, `press`; ADR-017's storage faults (`RC_TEST_EEPROM_ABSENT`, `RECORD_DAMAGED`, `SAVE_CUT`); the LEDs by the owner's eye.

**Built 2026-11-29** ([progress](progress.md)), on `adr007_gate2`: the pins, the I2C, the SPI and the LED strips on ESP-IDF's drivers. The ESP32 reads the EEPROM the Pico 2 W left, 205 fields of 205 the same (`rc_run.py settings --console`, the unit having no network yet); every screen drawn as the Pico 2 W's, pixel for pixel, but for what gates 4 and 5 bring (the network's mark, the drivers' fault) and the data stored since its baseline; `reach` whole but the charge's screens; ADR-017's storage faults as on the Pico; the panel, the knob and the LEDs by the owner's eye and hand, the LEDs' signal the Pico's bit for bit. What differs from the plan:
- **the board's LED goes to gate 5,** with the network's task, its one caller;
- **the Pico 2 W reading back what the ESP32 changed** waits for the ADR's end (no Pico until then, the owner);
- **each task's stack is twice the Pico's on the S3** until the ADR's end sizes each from what was measured (the menu used 4,488 bytes; the Pico's 5,120 would leave 632).

### Gate 4: the motors and the scale

- The two serial ports (the scale, the TMC line), the step pulses, the fault's stop, the servos.
- **The motor pins taken first at the start,** EN high and STEP low, as early as ESP-IDF allows (its bootloader's hook, if that is earliest): on the S3 they float until then (gate 1), where the RP chips' pull-downs hold them.
- Proof: `tmc <coarse|fine> setup`, `scale_frames` with the A&D, `charge_cycle`, `charge_fault`, `pulses` in its ESP32 form (F6); the rates on a logic analyser against the Pico 2 W's (F5); the motor pins from power-on with this firmware (F7); the servos' widths measured.

**Built 2026-11-29** ([progress](progress.md)), on `adr007_gate2`: the serial ports, the step pulses (RMT, counted by PCNT), the fault's stop and the servos on ESP-IDF's drivers; the motor pins taken in the bootloader's first hook. The drivers set up over the S3's UART with no failed write; every A&D frame read, idle and with both motors turning; `charge_cycle` and `reach` whole; `pulses` in its ESP32 form, the chip's own counters read inside the panic: steps as the fault came, none after the stop. What differs from the plan:
- **no logic analyser** (the owner, gate 1): the rates by the chip's own counter. They run 0.6% (the highest) to 1.0% (the lowest) under the rate fed, some 12 us of low between two RMT transactions; weighed at the close against the Pico 2 W (F5);
- **the servos last** (the owner: the bench's gate is not calibrated): their widths measured on a pin no servo is on, within 2 us of the Pico 2 W's; the servos on the controller not moved, and their two widths may take effect a period apart (F8), both the owner's word;
- **`charge_fault` in gate 5:** it reads the charge's settings and asks its purge over the web API;
- **the motor pins through the ROM's time** are the board's to hold (the driver modules' pull-ups keep EN high): handed to V3's board.

### Gate 5: the network

- Wi-Fi as a station and as the hotspot, the captive portal's DHCP and DNS, mDNS, the web on ESP-IDF's lwIP, `net`.
- Proof: `api_check`, `stream_check`, `web_robust`, `settings_roundtrip`, `tuning_check`, `pin_check`; `soak 600 --load --stream --throws` (no late feed, the heap given back); the set-up's join from the hotspot; a phone on the hotspot with no internet (the owner); `web_test.py --record` compared (F3).

**Built 2026-11-29** ([progress](progress.md)), on `adr007_gate2`: the Wi-Fi, the hotspot with ESP-IDF's DHCP server and a DNS server of ours, lwIP's own mDNS responder (the Pico's, compiled from ESP-IDF's lwIP), the module's LED; ESP-IDF's lwIP set as the Pico's, IPv4 alone. Every check passes but `api_check`'s update actions (gate 6); `soak 600 --load --stream --throws` with no late feed and the heap given back; F3 the same index and schema as the Pico W's v2.0.0; the owner's phone on the hotspot (the captive portal, the set-up), and the unit on the owner's four-node mesh. What differs from the plan:
- **a bug of both chips fixed, the Pico's images with it** (the owner's word): every unit announced its services by the same names, and the second unit on a network lost its mDNS; each now by the unit's own name;
- **every task of ours on core 1**, ESP-IDF's radio and lwIP on core 0: free to take either core, they held the motors' feed off (943 late feeds in a soak);
- **a join tries each access point of the name**, ESP-IDF's `failure_retry_cnt`;
- **`charge_fault` here**, from gate 4: ADR-013's five runs as on the Pico;
- **open:** two console replies lost in some 10,000 commands (T2).

### Gate 6: updates and recovery

- `update_slots.h` on ESP-IDF's OTA calls, the image's board and version, the trial's watchdog and note, E6; the release's ESP32 files and manifest key; the full install.
- Proof: `slot_trial` confirmed, back and refused; `update` confirmed, back, refused, cut, `power-upload` and `power-trial` from the local OTA server; each chip refusing the other's image (U2); a Pico on 2.0.0 offered its own from a manifest with the ESP32's key (U3); a full install from the ROM's loader, the person's way (U4).

**Built 2026-11-29** ([progress](progress.md)), on `adr007_gate2`, but for U4's person's way, **done by the owner at the bench on 2026-12-02** (BOOT and RESET, Espressif's web flasher in Chrome). Every outcome of an update on the ESP32: confirmed, back (not confirmed, did not start), refused (`not_newer`, `not_an_image`, `wrong_board`, `hash_mismatch`), cut, `power-upload` and `power-trial`; the unit's own download over HTTP and HTTPS from the local OTA server, the shipping build refusing the test chain; `api_check` 47 of 47; the full install made by each build and written through the ROM's loader. What differs from the plan:
- **`slot_trial` not run:** it is the probe's, and the ESP32 has none; `update` gives each of its outcomes;
- **the power cut is the EN pin,** pulled by the module's CH343: the nearest the PC comes, read by the S3 as a power-on;
- **E6 settled with the Pico's record as it is:** a note passes between the chips only on the same release, or by a module swapped during a trial's minute with the power off, as between two Picos today;
- **U3 built after the owner's word on one release train** (U3, above): `build_release.py` makes every target's images and checks each is of the commit; CI builds the Pico's and the ESP32's in their own jobs and makes the one release in a job after both (not yet run on GitHub). The bench's Pico W on 2.0.0 and the ESP32 each offered its own image from the same manifest. U2: the Pico W refused the ESP32's image as too large for its slot; the Pico 2 W's refusal at the close.

### Gate 7: the close

- The owner's real throw against the Pico 2 W (F5); the module swap both ways, end to end, a settings' copy compared each way (E3); the budgets in CI (M5); AGENTS.md's ESP32 part; a manual if the ESP32 is to ship; the release's decision (U3). Closed in its branch before its PR.
- **What V3's pins must give the firmware**, handed to V3's board (the owner: its pin map can still change), from what gates 1 to 6 found: the console on GPIO19 and 20; every motor pin quiet from power-on, with no strapping pin and no pin that pulses at the start; a counter's input on each STEP pin; the peripherals each part took; whatever else the gates met.

**Built 2026-12-02** ([progress](progress.md), gate 7 and "Closed"): everything without hands done from 2026-11-29 (P4 byte for byte, the Pico W's and the ESP32's last runs, F8 as the owner accepted it, the test hooks, M5, AGENTS.md's ESP32 part, the README, V3's needs; on the ESP32 only the motors' task kept on core 1); then the bench session with the owner: U4 the person's way, the servo's first real move, the owner's real throws on the ESP32, the calibration, F6's two "no scale" refusals, the LEDs, U5; the Pico W's `charge_cycle`; the Pico 2 W on a board of its own (its step rates, the charge's cost against the ESP32's, its refusal of the ESP32's image); the manual's ESP32 section. What differs from the plan:
- **a bug of both chips fixed, the Pico's images with it** (the owner: "Fix it here"): the network LED left dark by a command its queue dropped, after a retry from the hotspot (progress, the bench session);
- **no module swap** (the owner): the Pico 2 W's runs on a board of its own; E3's way back, F5's comparison of real throws and the knob LEDs seen on a Pico in the ESP32's controller skipped ("Skip those checks");
- **six departures accepted** (the owner, "Accept all"): T2's two lost console replies, F7's pins through the ROM's time left to V3's board, M5 by ESP-IDF's own size tool, B2's ESP-IDF found where its installer put it, F3 against the Pico W's recording, F5's ESP32 steps 0.6 to 1.0% slow.

## How the unit shows it works

On the ESP32-S3-Pico in the controller's socket (the gates above say where each is shown):
- `menu_tour` gives the same forms as the Pico 2 W's baseline;
- `charge_cycle` passes;
- the owner's real throw: time and accuracy as on the Pico 2 W with the same profile;
- a controller set up with a Pico 2 W, then fitted with the ESP32, has its settings, and back again;
- an update over Wi-Fi, and a recovery by USB;
- ADR-008's web UI, the same pages, with ADR-008's checks: every page from a phone on the unit's access point with no internet, commissioning opened by the captive portal, the unit's report of what it carries (its larger flash may carry more) and only those pages shown (handed on by ADR-008, 2026-11-18: ADR-008 is proven on the Pico W and the Pico 2 W, as this board comes after it);
- the step pulses on a scope or logic analyser against the Pico 2 W's, at the lowest and the highest speed;
- at every gate, the Pico's two images as P4 says.

## Not in this ADR

- A larger or colour screen. The mini 12864 stays.
- Bluetooth.
- Anything the ESP32 could do that the Pico does not: the application is the same.
- **V3's board** (its pins, its octal PSRAM, its QSPI display, its TMC2209s on the board): a board folder of a later ADR, once its hardware exists ("V3 is still not made", the owner). Designed for here on paper: the pins a board's own (above), the PSRAM's kind a board's (M2), the console on the S3's own USB (T2); what its pins must give, handed on at the close.
- eFuses, flash encryption, secure boot (U5).

## To settle before approval

- **The ESP-IDF version.** Proposed: v6.1 (above).
- ~~Whether there is one controller board for both modules on the bench, or two.~~ One, the module swapped (the owner, 2026-11-29).
- **"Allocate the budget dynamically"**, as read here (M1 to M4): one firmware for this module's 2 MB of quad PSRAM and the future board's 8 MB of octal (OWMC's hardware, the owner), nothing assumed and the RAM placed by what each part needs, the application's own sizes kept as the Pico 2 W's. Sizes that grow with the RAM found (more throws kept, more web clients) would make the ESP32 behave unlike the Pico (F1): not done here, a later ADR's at the owner's word.
- ~~V3 in this ADR or a later one.~~ Later: it is not made, and its pins can still change (the owner, 2026-11-29).
- **The slots' size**, for good: proposed 4 MB each, as on OWMC's hardware, checked against the image in gate 2.
- **The board's own LED**, if the S3 has no channel left for it (gate 3).
- **Approval of gate 1**, which needs the controller's and the module's schematics and then the board: the pin test writes a program of its own into the module's flash, over Waveshare's demo.
