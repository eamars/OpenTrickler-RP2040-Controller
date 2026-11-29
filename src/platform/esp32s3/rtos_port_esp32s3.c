/*
 * FreeRTOS's port on the ESP32-S3 (rtos_port.h; ADR-007, gate 2): ESP-IDF's counts a stack in bytes already, and its
 * critical section takes a lock, one for every section of ours.
 */
#include "rtos_port.h"


static portMUX_TYPE rtos_lock = portMUX_INITIALIZER_UNLOCKED;


bool rtos_task_start(TaskFunction_t run, const char *name, uint32_t stack_bytes, void *arg, UBaseType_t priority,
                     TaskHandle_t *handle) {
    return xTaskCreate(run, name, stack_bytes, arg, priority, handle) == pdPASS;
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


// ESP-IDF's scheduler runs already: the start-up's task, ESP-IDF's main task, ends here
void rtos_scheduler_start(void) {
    vTaskDelete(NULL);
}
