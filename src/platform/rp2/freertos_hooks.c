#include <FreeRTOS.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <task.h>

#include "rtos_port.h"


// The FreeRTOS heap's failed allocations since the start (rtos_port.h)
static volatile uint32_t heap_failed_count = 0;

/*
 * A pvPortMalloc() that finds no room calls this before it returns NULL. The NULL is its caller's to handle (the
 * charge's "No memory", the storage's refusal), as on the ESP32, so this only counts it and says so: the first, then
 * each time the count is a power of two
 */
void vApplicationMallocFailedHook( void )
{
    uint32_t count = heap_failed_count + 1;
    heap_failed_count = count;
    if ((count & (count - 1)) == 0) {
        printf("Heap: an allocation failed (%lu since the start), %u bytes free\n", (unsigned long) count,
               (unsigned) xPortGetFreeHeapSize());
    }
}
/*-----------------------------------------------------------*/


uint32_t rtos_heap_failed(void) {
    return heap_failed_count;
}

// The task whose stack overflowed, for the probe to read after the assertion (the stacks are sized from what each
// used, ADR-008); nothing is printed from a stack that may be spent
volatile const char *stack_overflow_task = NULL;

void vApplicationStackOverflowHook( TaskHandle_t pxTask, char *pcTaskName )
{
    ( void ) pxTask;
    stack_overflow_task = pcTaskName;

    /* Run time stack overflow checking is performed if
    configCHECK_FOR_STACK_OVERFLOW is defined to 1 or 2.  This hook
    function is called if a stack overflow is detected. */

    /* Force an assert. */
    configASSERT( ( volatile void * ) NULL );
}
/*-----------------------------------------------------------*/

void vApplicationIdleHook( void )
{
    volatile size_t xFreeHeapSpace;

    /* This is just a trivial example of an idle hook.  It is called on each
    cycle of the idle task.  It must *NOT* attempt to block.  In this case the
    idle task just queries the amount of FreeRTOS heap that remains.  See the
    memory management section on the http://www.FreeRTOS.org web site for memory
    management options.  If there is a lot of heap memory free then the
    configTOTAL_HEAP_SIZE value in FreeRTOSConfig.h can be reduced to free up
    RAM. */
    xFreeHeapSpace = xPortGetFreeHeapSize();

    /* Remove compiler warning about xFreeHeapSpace being set but never used. */
    ( void ) xFreeHeapSpace;
}
/*-----------------------------------------------------------*/

void vApplicationTickHook( void )
{
#if mainCREATE_SIMPLE_BLINKY_DEMO_ONLY == 0
    {
        /* The full demo includes a software timer demo/test that requires
        prodding periodically from the tick interrupt. */
        #if (mainENABLE_TIMER_DEMO == 1)
        vTimerPeriodicISRTests();
        #endif

        /* Call the periodic queue overwrite from ISR demo. */
        #if (mainENABLE_QUEUE_OVERWRITE == 1)
        vQueueOverwritePeriodicISRDemo();
        #endif

        /* Call the periodic event group from ISR demo. */
        #if (mainENABLE_EVENT_GROUP == 1)
        vPeriodicEventGroupsProcessing();
        #endif

        /* Call the code that uses a mutex from an ISR. */
        #if (mainENABLE_INTERRUPT_SEMAPHORE == 1)
        vInterruptSemaphorePeriodicTest();
        #endif

        /* Call the code that 'gives' a task notification from an ISR. */
        #if (mainENABLE_TASK_NOTIFY == 1)
        xNotifyTaskFromISR();
        #endif
    }
#endif
}