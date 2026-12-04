/*
 * FreeRTOS's port on the ESP32-S3 (rtos_port.h; ADR-007, gate 2): ESP-IDF's counts a stack in bytes already, and its
 * critical section takes a lock, one for every section of ours.
 */
#include "rtos_port.h"

#include "esp_attr.h"
#include "esp_heap_caps.h"

/*
 * Each task's stack is the Pico's size times this. The same code takes more stack on the S3 than on the RP chips
 * (Xtensa's register windows, our code at -O0): with the Pico's sizes the motors' task had 288 bytes of 1,024 left
 * with nothing running (ADR-007, gate 2). Room to measure each task with its part running (`stats tasks`); each size
 * is set from what that shows at the ADR's end
 */
#define RTOS_STACK_TIMES 2

/*
 * The motors' task on core 1, alone of ours; every other task of ours on either core, as on the RP chips. ESP-IDF's
 * radio, lwIP and timer tasks are on core 0 (sdkconfig.defaults) and run above every priority of ours (Wi-Fi 23, lwIP
 * 18), where the Pico's lwIP runs below the motors': the motors' task free to take core 0 was held off its 1 ms feed,
 * and the step pulses ran dry 943 times in a soak with the web's load (ADR-007, gate 5). On core 1 nothing of ESP-IDF's
 * comes before it. The rest pinned to core 1 with it starved: a charge whose readings' work outgrew the scale's
 * interval held the core at its priority, and the web, the console and the Wi-Fi task below it stopped until a restart
 * (ADR-007, gate 7). Told by its priority, the highest of ours (motors.c's MOTOR_TASK_PRIORITY)
 */
#define RTOS_PINNED_PRIORITY 10
#define RTOS_PINNED_CORE 1


static portMUX_TYPE rtos_lock = portMUX_INITIALIZER_UNLOCKED;


bool rtos_task_start(TaskFunction_t run, const char *name, uint32_t stack_bytes, void *arg, UBaseType_t priority,
                     TaskHandle_t *handle) {
    BaseType_t core = priority >= RTOS_PINNED_PRIORITY ? RTOS_PINNED_CORE : tskNO_AFFINITY;
    return xTaskCreatePinnedToCore(run, name, stack_bytes * RTOS_STACK_TIMES, arg, priority, handle, core) == pdPASS;
}


void rtos_critical_enter(void) {
    taskENTER_CRITICAL(&rtos_lock);
}


void rtos_critical_exit(void) {
    taskEXIT_CRITICAL(&rtos_lock);
}


UBaseType_t rtos_critical_enter_from_isr(void) {
    taskENTER_CRITICAL_ISR(&rtos_lock);
    return 0;
}


void rtos_critical_exit_from_isr(UBaseType_t saved) {
    (void) saved;
    taskEXIT_CRITICAL_ISR(&rtos_lock);
}


/*
 * The heap's failed allocations (rtos_port.h): ESP-IDF's heap calls this for each allocation that finds no room in
 * any place it may take from, before it returns NULL; pvPortMalloc is its heap_caps_malloc. Put in before app_main,
 * by a constructor, so the count is from the start
 */
static volatile uint32_t heap_failed_count = 0;

static IRAM_ATTR void rtos_heap_failed_hook(size_t size, uint32_t caps, const char *function_name) {
    (void) size;
    (void) caps;
    (void) function_name;
    heap_failed_count += 1;
}


__attribute__((constructor)) static void rtos_heap_watch(void) {
    heap_caps_register_failed_alloc_callback(rtos_heap_failed_hook);
}


uint32_t rtos_heap_failed(void) {
    return heap_failed_count;
}


/*
 * The scheduler's start. The start-up (app.c) ends by starting the scheduler, as the RP chips' start-up must. ESP-IDF's
 * own start starts it before app_main (freertos/app_startup.c), and the start-up runs in its main task: the linker
 * wraps every call (CMakeLists.txt, --wrap), ESP-IDF's own going through and the start-up's ending its task. So
 * app.c, which the Pico builds, is as it was (ADR-007, gate 2: the owner, the Pico's images binary identical)
 */
void __real_vTaskStartScheduler(void);

void __wrap_vTaskStartScheduler(void) {
    if (xTaskGetSchedulerState() == taskSCHEDULER_NOT_STARTED) {
        __real_vTaskStartScheduler();
        return;
    }
    vTaskDelete(NULL);
}
