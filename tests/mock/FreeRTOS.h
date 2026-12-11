/* Mock FreeRTOS (TickType_t 32 bit, tick 1 ms, pdMS_TO_TICKS giong ban that). */
#ifndef MOCK_FREERTOS_H
#define MOCK_FREERTOS_H
#include <stdint.h>
typedef uint32_t TickType_t;
typedef long BaseType_t;
typedef unsigned long UBaseType_t;
typedef void *TaskHandle_t;
#define configTICK_RATE_HZ 1000U
#define portMAX_DELAY ((TickType_t)0xffffffffUL)
#define pdTRUE 1
#define pdFALSE 0
#define pdMS_TO_TICKS(x) ((TickType_t)(((TickType_t)(x) * (TickType_t)configTICK_RATE_HZ) / (TickType_t)1000U))
#define portYIELD_FROM_ISR(x) ((void)(x))
#endif
