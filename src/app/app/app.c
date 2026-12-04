/*
 * The start-up: each module started in order, and what each needs of another handed to it (ADR-006)
 */

#include <FreeRTOS.h>
#include <task.h>
#include <assert.h>
#include <stdio.h>
#include <stdint.h>
#include "chip.h"
#include "rtos_port.h"

#include "FreeRTOSConfig.h"
#include "configuration.h"

// modules
#include "activity.h"
#include "app.h"
#include "events.h"
#include "motors.h"
#include "eeprom.h"
#include "scale.h"
#include "display.h"
#include "calibration.h"
#include "gate_walk.h"
#include "charge_mode.h"
#include "charge_profiles.h"
#include "cleanup_mode.h"
#include "rest_endpoints.h"
#include "wireless.h"
#include "neopixel_led.h"
#include "mini_12864_module.h"
#include "menu.h"
#include "menu_view_12864.h"
#include "profile.h"
#include "gate.h"
#if FEATURE_SERVO_GATE
#include "servo_gate.h"
#endif
#include "rc_console.h"
#include "http_server.h"
#include "update.h"
#include "update_poll.h"
#include "https_client.h"
#include "jobs.h"


// The network is up (the Wi-Fi's task): the pages and the API, the portal at / on any network, which opens the
// set-up by itself on a unit never set up; then our own HTTP server (ADR-003, gate 2), in its own task, on lwIP's
// sockets. The Wi-Fi names neither (ADR-006, gate 6)
static void app_network_up(void) {
    rest_endpoints_init();
    static const http_server_network_t http_network = {
        .host_is_own = wireless_host_is_own,
        .own_address = wireless_own_address,
        .listening = wireless_server_listening,
    };
    http_server_start(&http_network);
}

// What follows the network: the web started; an image on trial told the unit is on its network; the update's poll
static const wireless_listener_t app_wireless_listener = {
    .network_up = app_network_up,
    .reachable = update_network_ready,
    .station_joined = update_poll_station_joined,
};


int main()
{
#if RC_TEST_HANG_AT_START
    // A test build (rc_run.py update --expect back): it never starts, and only the boot's own watchdog ends its trial
    while (true) {
        // nothing: the hang is the test
    }
#endif
    // The console, over RTT through the debug probe (ADR-001): first, so every printf below reaches it
    chip_console_start();
    printf("OpenTrickler starting\n");

    // What the unit is doing, and the lock its settings' writes share (ADR-003, gate 3), and its event log, which
    // begins with this start (gate 4): before any task
    activity_init();
    events_init();

    // The image slots (ADR-004): on a trial, the watchdog is armed now, before the slow parts of the start-up
    update_init();

    // Initialize EEPROM first
    eeprom_init();
    update_start_note();     // the trial's note, now the EEPROM is up (ADR-008, gate 2)

    // Initialize Neopixel RGB on the mini 12864 board
    neopixel_led_init();

    // Configure other functions from mini 12864 display
    mini_12864_module_init();

    // The fetch's allocator, before the Wi-Fi starts: on ESP-IDF it is mbedTLS's for the Wi-Fi's own blocks too
    if (!https_client_init()) {
        printf("Update: no room for the fetch's lock\n");
    }

    // Initialize wireless settings; what follows the network handed to it first
    wireless_set_listener(&app_wireless_listener);
    wireless_init();

    // The motors and their drivers. A driver that does not answer does not stop the start-up (ADR-012)
    motors_init();

    // The scale's makes this build carries, each by its stored number, then the scale (ADR-006, gate 6)
#if !RC_TEST_NO_AND_FXI
    scale_register_make(SCALE_DRIVER_AND_FXI, &and_fxi_scale_make);   // a test build leaves it out (gate 9)
#endif
    scale_register_make(SCALE_DRIVER_STEINBERG_SBS, &steinberg_scale_make);
    scale_register_make(SCALE_DRIVER_GNG_JJB, &gng_scale_make);
    scale_register_make(SCALE_DRIVER_USSOLID_JFDBS, &ussolid_scale_make);
    scale_register_make(SCALE_DRIVER_JM_SCIENCE, &jm_science_scale_make);
    scale_register_make(SCALE_DRIVER_CREEDMOOR, &creedmoor_scale_make);
    scale_register_make(SCALE_DRIVER_RADWAG_PS_R2, &radwag_ps_r2_scale_make);
    scale_register_make(SCALE_DRIVER_SARTORIUS, &sartorius_scale_make);
    scale_register_make(SCALE_DRIVER_GENERIC_DRV, &generic_scale_make);
    scale_register_make(SCALE_DRIVER_FA_EN, &fa_en_scale_make);
    scale_init();

    // Initialize charge mode settings; the simulated scale is told where a throw's target is read
    charge_mode_config_init();
    scale_simulation_set_target_source(charge_mode_get_throw_target);

    // Initialize profile data
    profile_data_init();

    // The charge profiles (ADR-014), after the powders: their defaults take the powders' stored choice, and the
    // chosen one's powder is the powder in use
    charge_profiles_init();

    // The servo gate, where the build carries it, handed to all that ask for a gate (ADR-006, gate 9): charge mode,
    // the cleanup, the menu and the API. This is the one place that asks whether it is in the build
#if FEATURE_SERVO_GATE
    servo_gate_init();
    gate_set(servo_gate_calls());
#endif

    // The update's channel and source, and its poll (ADR-010, gate 5): it polls once Wi-Fi joins
    if (!update_poll_init()) {
        printf("Update: no room for the poll's lock\n");
    }

    // The job task, where the charge, a cleanup and an update run, then the screen's (ADR-010, gate 2). Each job's
    // run is handed to it here: the job task names none (ADR-006, gate 6)
    if (!jobs_init()) {
        printf("Jobs: no room for the job task\n");
        assert(false);
    }
    // Each with its description (ADR-020, gate 3): the PC build checks the tables (tests/host/job_steps_test.c)
    if (!jobs_register(&charge_job, charge_mode_menu) || !jobs_register(&cleanup_job, cleanup_mode_menu) ||
        !jobs_register(&update_job, update_mode_menu) || !jobs_register(&calibration_job, calibration_job_run)) {
        printf("Jobs: a job was not taken\n");
        assert(false);
    }
#if FEATURE_SERVO_GATE
    // The gate set up by watching it (ADR-020, gate 4): a job of the gate's, only where the build carries one
    if (!jobs_register(&gate_walk_job, gate_walk_job_run)) {
        printf("Jobs: the gate's walk was not taken\n");
        assert(false);
    }
#endif
    // The menu draws with LVGL: at 1024 words it had 142 left (ADR-010, gate 4). Its locks first: the web and the
    // console read its frame
    menu_set_view(menu_view_12864());       // the build's one view; the menu names none (ADR-006, gate 6)
    menu_init();
    rtos_task_start(menu_task, "Menu Task", 5120, NULL, 6, NULL);  // 3,784 bytes used through `reach` (ADR-008)

    // The remote control's console task, the screen's and the web server's commands handed to it first: it names
    // neither (ADR-006, gate 6)
    if (!menu_console_init() || !http_server_console_init()) {
        printf("Console: a command was not taken\n");
    }
    rc_console_init();

    // Start RTOS
    vTaskStartScheduler();

    while (true)
        ;
}
