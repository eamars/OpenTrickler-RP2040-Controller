# esp_driver_usb_serial_jtag (patched copy)

ESP-IDF v6.1's component of the same name (`components/esp_driver_usb_serial_jtag`, without `test_apps`), Apache-2.0
as ESP-IDF is. A component with an ESP-IDF component's name takes its place in the build: the ESP32 boards add this
folder to the build's components (`src/boards/<board>/board.cmake`).

One change, in `src/usb_serial_jtag_connection_monitor.c` (`usb_serial_jtag_sof_tick_hook`): the "no SOF" tolerance (3
ticks) is filled again on every tick that sees a SOF while connected. Upstream (v5.5.2, v6.1) fills it only on a
reconnection, so after three late FreeRTOS ticks every later late tick marks the port disconnected for one tick;
`usb_serial_jtag_write()` returns -1 for a write in that tick, and newlib drops the rest of the `printf`: console lines
and remote-control replies vanish with the host attached. Found and measured by the Open Weapon Mount Computer's
firmware (its own copy's README, 2026-11-06: about 10 lines lost in 5 minutes before, none in an hour after).

On an ESP-IDF upgrade: if the new release fills the tolerance while connected, delete this folder; otherwise copy the
new release's component here again and make the change again.
