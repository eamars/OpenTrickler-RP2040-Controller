"""An ESP32 board's link for rc_run.py (ADR-007, gate 2): its console on the chip's own USB, and esptool on the same port.

The Pico boards are reached through the debug probe (openocd, RTT). An ESP32-S3 is reached through its own USB, its
Serial/JTAG port, which ESP-IDF's console uses (CONFIG_ESP_CONSOLE_USB_SERIAL_JTAG). What gate 1 found of it:
- the port's USB serial number is the chip's MAC, so the unit is found by its own id, never by a default port: more
  than one ESP32 can be on the PC;
- it goes away while the chip restarts and comes back within a second: a reader waits for it and opens it again;
- opening it with DTR and RTS low does not restart the chip.

esptool comes from the ESP-IDF installation the build used (IDF_PYTHON_ENV_PATH, as configure_env sets it), or PATH.
"""

import os
import shutil
import subprocess
import threading
import time
from pathlib import Path

import serial
from serial.tools import list_ports

# The S3's own USB Serial/JTAG port
ESP_USB_JTAG = (0x303A, 0x1001)
BAUD = 115200
REOPEN_S = 15.0         # how long the port may be away (a restart, a write of the flash) before the link gives up
FLASH_BAUD = 460800


def find_port(mac):
    """
    The serial port of the ESP32 whose chip has this MAC: its USB Serial/JTAG port's serial number.

    Args:
        mac: the chip's MAC, as "d0:cf:13:51:18:a4" (any case).

    Returns:
        The port's device name ("COM9"), or None when no such port is there now.
    """
    wanted = mac.strip().upper()
    for port in list_ports.comports():
        if (port.vid, port.pid) == ESP_USB_JTAG and (port.serial_number or "").upper() == wanted:
            return port.device
    return None


def esptool_command():
    """
    esptool, from the ESP-IDF installation's Python environment, or PATH.

    Returns:
        The command as a list.
    """
    env = os.environ.get("IDF_PYTHON_ENV_PATH")
    if env:
        for candidate in (Path(env) / "Scripts" / "esptool.exe", Path(env) / "bin" / "esptool"):
            if candidate.exists():
                return [str(candidate)]
    found = shutil.which("esptool") or shutil.which("esptool.py")
    if found:
        return [found]
    raise RuntimeError("no esptool: run configure_env first (IDF_PYTHON_ENV_PATH), or put esptool on PATH")


# The Waveshare ESP32-S3-Pico's CH343, on the S3's UART0 with the usual two-transistor reset on EN and GPIO0, beside
# the S3's own USB on the module's hub (ADR-007, gate 1)
ESP_UART_BRIDGE = (0x1A86, 0x55D3)


def _windows_location(instance_id):
    # The device's place on the USB, as Windows gives it: pyserial gives none for the S3's own port
    found = subprocess.run(["powershell", "-NoProfile", "-Command",
                            f"(Get-PnpDeviceProperty -InstanceId '{instance_id}' "
                            f"-KeyName DEVPKEY_Device_LocationPaths).Data[0]"],
                           capture_output=True, text=True, timeout=30)
    return found.stdout.strip() or None


def find_reset_bridge(mac):
    """
    The port of the USB-UART bridge on the same hub as this ESP32's own USB port: its module's, whose RTS pulls the
    chip's EN low.

    Args:
        mac: the chip's MAC.

    Returns:
        The bridge's device name ("COM10"), or None when the module has none, or it is not told apart.
    """
    ports = list_ports.comports()
    wanted = mac.strip().upper()
    native = next((port for port in ports if (port.vid, port.pid) == ESP_USB_JTAG and
                   (port.serial_number or "").upper() == wanted), None)
    bridges = [port for port in ports if (port.vid, port.pid) == ESP_UART_BRIDGE]
    if native is None or not bridges:
        return None
    if native.location:
        # Linux and macOS: "1-2.3.2:1.0", the hub "1-2.3"
        hub = native.location.split(":")[0].rsplit(".", 1)[0]
        return next((bridge.device for bridge in bridges if bridge.location and
                     bridge.location.split(":")[0].rsplit(".", 1)[0] == hub), None)
    if os.name != "nt":
        return None
    # Windows: "...#USB(3)#USB(2)", the hub "...#USB(3)"
    place = _windows_location(f"USB\\VID_{ESP_USB_JTAG[0]:04X}&PID_{ESP_USB_JTAG[1]:04X}\\{wanted}")
    if place is None:
        return None
    hub = place.rsplit("#", 1)[0]
    for bridge in bridges:
        at = _windows_location(f"USB\\VID_{ESP_UART_BRIDGE[0]:04X}&PID_{ESP_UART_BRIDGE[1]:04X}\\"
                               f"{bridge.serial_number}")
        if at is not None and at.rsplit("#", 1)[0] == hub:
            return bridge.device
    return None


class SerialLink:
    """The console's bytes over the chip's USB, the port opened again whenever it comes back."""

    def __init__(self, mac, log):
        """
        Find the unit's port and open it.

        Args:
            mac: the chip's MAC (its port's USB serial number).
            log: the SessionLog.
        """
        if not mac:
            raise RuntimeError("an ESP32 board's unit is named by its chip's MAC: --mac (or OT_ESP32_MAC)")
        self.mac = mac
        self.log = log
        self.lock = threading.Lock()
        self.port = None
        self.paused = False
        self.closed = False
        self.drops = 0
        self._open(REOPEN_S)
        self.log.write("rc", f"the unit {self.mac} on {self.port.port}")

    def _open(self, wait_s):
        deadline = time.monotonic() + wait_s
        while True:
            device = find_port(self.mac)
            if device is not None:
                port = serial.Serial()
                port.port = device
                port.baudrate = BAUD
                port.timeout = 0.1
                port.dtr = False
                port.rts = False
                try:
                    port.open()
                    self.port = port
                    return
                except serial.SerialException:
                    pass
            if time.monotonic() > deadline:
                raise RuntimeError(f"no ESP32 with the MAC {self.mac} on any port within {wait_s:.0f} s")
            time.sleep(0.1)

    def recv(self):
        """
        Bytes from the console, waiting for some. While the port is away (the chip restarting), it is waited for.

        Returns:
            The bytes; b"" only once the link is closed.
        """
        while True:
            if self.closed:
                return b""
            if self.paused or self.port is None:
                time.sleep(0.05)
                continue
            try:
                # A byte, then what else has come: a read of more waits out its whole timeout for bytes that may
                # not come (pySerial on Windows), and every reply was 0.1 s late
                data = self.port.read(1)
                if data:
                    data += self.port.read(self.port.in_waiting)
            except (serial.SerialException, OSError, TypeError, AttributeError):
                self._reopen()
                continue
            if data:
                return data

    def _reopen(self):
        with self.lock:
            if self.closed or self.paused:
                return
            try:
                self.port.close()
            except Exception:
                pass
            self.port = None
            self.drops += 1
            started = time.monotonic()
            try:
                self._open(REOPEN_S)
            except RuntimeError as error:
                self.log.write("rc", f"the console's port did not come back: {error}")
                self.closed = True
                return
            self.log.write("rc", f"the console's port came back after {time.monotonic() - started:.1f} s")

    def send(self, data):
        """Bytes to the console; once again after the port comes back, if it was away."""
        for _ in range(2):
            with self.lock:
                port = self.port
            if port is not None:
                try:
                    port.write(data)
                    return
                except (serial.SerialException, OSError):
                    pass
            self._reopen()
        raise OSError("the console's port is away")

    def hard_reset(self):
        """
        The chip reset through its USB, as esptool resets it: EN held low by RTS, DTR low, then let go. The port goes
        away and comes back.
        """
        with self.lock:
            self.port.dtr = False
            self._set_rts(True)
            time.sleep(0.2)
            self._set_rts(False)
        self.log.write("rc", "the chip reset through its USB (RTS)")

    def enable_reset(self):
        """
        The chip reset by its EN pin, as a power cut resets it: the module's bridge's RTS held for 0.2 s, its DTR off,
        so GPIO0 stays high and the chip starts its firmware. The S3 reads the start as a power-on. The bridge is found
        once, on the module's hub (find_reset_bridge).

        Returns:
            The bridge's device name, or None when the module has none: nothing is done.
        """
        if not hasattr(self, "bridge"):
            self.bridge = find_reset_bridge(self.mac)
        if self.bridge is None:
            return None
        with serial.Serial() as bridge:
            bridge.port = self.bridge
            bridge.dtr = False
            bridge.rts = False
            bridge.open()
            bridge.rts = True
            bridge.dtr = False
            time.sleep(0.2)
            bridge.rts = False
            bridge.dtr = False
        self.log.write("rc", f"the chip reset by its EN pin, through its module's bridge on {self.bridge} (RTS)")
        return self.bridge

    def _set_rts(self, state):
        # Windows' usbser.sys sends the lines' state only when DTR is written too, as esptool's own reset does it
        # (esp_pylib's set_rts): an RTS alone never reached the chip (ADR-007, gate 2)
        self.port.rts = state
        self.port.dtr = self.port.dtr

    def write_flash(self, build, chip):
        """
        A full install through esptool on the same port: the whole flash erased, then what the build's flash_args
        names (the bootloader, the partition table, the slots' data, the image in the first slot), each verified by
        its hash. The console's port is let go meanwhile and taken again after.

        Args:
            build: the build folder (flash_args beside the ELF).
            chip: esptool's name for the chip ("esp32s3").

        Returns:
            (written, verified): the images flash_args names, and how many esptool verified.
        """
        args_file = Path(build) / "flash_args"
        written = sum(1 for line in args_file.read_text().splitlines() if line.strip().startswith("0x"))
        with self.lock:
            self.paused = True
            device = self.port.port
            self.port.close()
            self.port = None
        try:
            command = esptool_command() + ["--chip", chip, "-p", device, "-b", str(FLASH_BAUD), "--before",
                                           "default-reset", "--after", "hard-reset", "write-flash", "--erase-all",
                                           "@flash_args"]
            self.log.write("rc", "> " + " ".join(command))
            done = subprocess.run(command, cwd=build, capture_output=True, text=True, errors="replace")
            for line in (done.stdout + done.stderr).splitlines():
                self.log.write("esptool", line)
            verified = (done.stdout + done.stderr).count("Hash of data verified")
            return written, verified if done.returncode == 0 else 0
        finally:
            with self.lock:
                self.paused = False
            self._open(REOPEN_S)

    def close(self):
        self.closed = True
        with self.lock:
            if self.port is not None:
                try:
                    self.port.close()
                except Exception:
                    pass
