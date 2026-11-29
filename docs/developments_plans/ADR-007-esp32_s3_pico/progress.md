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
