# Firmware Update via USB

This is how firmware is installed by cable: the first time, the move from an older version, and to bring back a unit that does not start. Your settings are kept: they are stored on the controller board, not on the board in its socket. Going back to an older version is not supported: an older version resets the settings it cannot read.

## Contents

- [Before you start](#before-you-start)
- [Raspberry Pi Pico W and Pico 2 W](#raspberry-pi-pico-w-and-pico-2-w)
- [Waveshare ESP32-S3-Pico](#waveshare-esp32-s3-pico)

## Before you start

1. Find out which board your controller carries. Each takes its own file, and the wrong one does not start.
   - **A Raspberry Pi Pico W or Pico 2 W** has a micro USB port and one button, BOOTSEL. Its name is printed on it: Pico W or Pico 2 W. Follow [Raspberry Pi Pico W and Pico 2 W](#raspberry-pi-pico-w-and-pico-2-w).
   - **A Waveshare ESP32-S3-Pico** has a USB-C port and two buttons, BOOT and RESET. Follow [Waveshare ESP32-S3-Pico](#waveshare-esp32-s3-pico).
2. If you want a copy of your settings, open the unit's web page and press **Export settings** under **Unit › Backup**. The install keeps your settings, but a copy does no harm. **Restore from a file**, beside it, also reads a copy made by an older version's web page.

## Raspberry Pi Pico W and Pico 2 W

> [!TIP]
> Some USB cables are charge-only and cannot transfer data. If your Raspberry Pi Pico does not appear as a drive on your computer after the steps below, try a cable that supports data transfer.

1. From the [latest release](https://github.com/eamars/OpenTrickler-RP2040-Controller/releases/latest), download the file for your Pico. Each file's name starts with its version, `OpenTrickler-2.0.0-` for example, and ends:
   - Raspberry Pi Pico W: `pico_w_full_install.uf2`
   - Raspberry Pi Pico 2 W: `pico2_w_full_install.uf2`

   Take the full install, not the `update` files: those are for the update over Wi-Fi.

   If you cannot read which Pico it is, follow steps 2 to 6 below without a file, until the Pico shows as a drive; the drive's name tells you. Then disconnect the USB cable and come back to this step.
   - a drive named `RPI-RP2`: a Raspberry Pi Pico W;
   - a drive named `RP2350`: a Raspberry Pi Pico 2 W.
2. Disconnect the OpenTrickler controller board from the 12/24V power supply.
3. Connect the small end of your micro USB cable to the Raspberry Pi Pico.
   ![plug-in-pico](../resources/firmware_update/pico-top-plug.png)
4. Hold down the BOOTSEL button on the Raspberry Pi Pico.
   ![bootsel](../resources/firmware_update/bootsel.png)
5. Connect the other end to your desktop computer, laptop, or Raspberry Pi while still holding the BOOTSEL button.
   ![pico-top-plug](../resources/firmware_update/plug-in-pico.png)
6. Your file manager opens, with the Raspberry Pi Pico shown as a drive. Release the BOOTSEL button. Drag and drop the file you downloaded onto the drive. The Pico disconnects and the file manager closes: the firmware is installed.
   ![file_manager](../resources/firmware_update/file_manager.png)
7. Disconnect the USB cable and connect the 12/24V power supply again. The unit starts on the new firmware.

## Waveshare ESP32-S3-Pico

The ESP32-S3-Pico has no drive to copy a file onto. Its own loader takes the file from a web page instead, in Chrome or Edge on a desktop computer or laptop.

> [!TIP]
> Some USB cables are charge-only and cannot transfer data. If no port of the board is listed in step 5, try a cable that supports data transfer.

1. From the [latest release](https://github.com/eamars/OpenTrickler-RP2040-Controller/releases/latest), download the file whose name ends `esp32s3_pico_full_install.bin`. It starts with its version, `OpenTrickler-2.0.0-` for example. Take the full install, not the `update` file: that is for the update over Wi-Fi.
2. Disconnect the OpenTrickler controller board from the 12/24V power supply.
3. Connect the ESP32-S3-Pico's USB-C port to your computer.
4. Start the loader: on the ESP32-S3-Pico, hold down the **BOOT** button, press and release the **RESET** button, then release **BOOT**.
5. In Chrome or Edge, open [Espressif's web flasher](https://espressif.github.io/esptool-js/) and press **Connect**. Two ports of the board are listed: choose the one named **USB JTAG/serial debug unit**.
6. Press **Erase Flash** and wait until it has finished.
7. Under **Program**, set **Flash Address** to **`0x0`**. The page offers `0x1000`, which leaves a board that does not start. Choose the file you downloaded, and press **Program**.
8. When it has finished, press **Disconnect**, then press **RESET** on the ESP32-S3-Pico.
9. Disconnect the USB cable and connect the 12/24V power supply again. The unit starts on the new firmware.
