# The base build (ADR-006, gate 3), one list for every board: a Pico's (base.cmake, with the Pico's third-party code)
# and an ESP32's (ADR-007). A board's file includes it and says what it carries of it, as a list of modules: an
# ESP32's takes platform/rp2 out and its own chip's side in.

# The base build: every module the firmware has (the owner, 2026-11-27: everything of today is the base build).
# Each is a folder under src/. A module that requires one not listed here fails as CMake generates
set(OT_BASE_MODULES
    app/app
    ui/menu ui/view_12864 ui/mini_12864
    web/http_server web/api
    console/remote_control
    services/activity services/calibration services/calibration_method services/charge services/charge_control
    services/charge_profiles services/cleanup services/events services/gate services/gate_walk services/job_steps services/jobs services/leds services/motors services/profile services/scale
    services/servo_gate services/settings services/storage services/system services/update services/update_fetch
    services/wireless
    drivers/cat24c256 drivers/scale_protocols drivers/tmc2209 drivers/uc1701
    common/http_json common/ring
    platform platform/rp2
)

# The parts a build may leave out (ADR-006, gate 9), each in the list above and on by default: -DFEATURE_<NAME>=OFF
# leaves it out. The servo gate's users are handed it by the start-up's wiring, or nothing (gate.h)
ot_feature(servo_gate services/servo_gate
           "the shutters' servos: GET /api/v1/gate, settings/gate, the screen's Settings, Servo gate")
