#define _CRT_SECURE_NO_WARNINGS

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include <time.h>
#include <math.h>

// FreeRTOS
#include "FreeRTOS.h"
#include "task.h"
#include "semphr.h"

// -----------------------------------------------------------------------------
// Configuration
// -----------------------------------------------------------------------------
#define DEMO_RUNTIME_MS          (60 * 1000)   // run demo for 60 seconds
#define PRESSURE_PERIOD_MS       5000
#define VIBRATION_PERIOD_MS      7000
#define DISPLAY_PERIOD_MS        2000
#define LOG_PERIOD_MS           10000

// -----------------------------------------------------------------------------
// Globals (shared state protected by mutex)
// -----------------------------------------------------------------------------
static float g_pressure_kpa = 101.3f;  // initial atmospheric pressure
static float g_vibration_g = 0.58f;   // initial vibration in g
static SemaphoreHandle_t g_dataMutex = NULL;

static FILE* g_logFile = NULL;

// -----------------------------------------------------------------------------
// Helpers
// -----------------------------------------------------------------------------
static uint32_t now_ms(void) {
    return (uint32_t)(xTaskGetTickCount() * portTICK_PERIOD_MS);
}

static float clampf(float v, float lo, float hi) {
    if (v < lo) return lo; if (v > hi) return hi; return v;
}

// Simulated sensors: add small random walk around a nominal value
static float read_pressure_sensor_sim(float current) {
    // Random drift +/- 1.5 kPa, slow trend
    float delta = ((float)(rand() % 301) - 150.0f) / 100.0f; // -1.50 .. +1.50
    float next = current + delta * 0.15f; // smooth it
    return clampf(next, 95.0f, 110.0f);
}

static float read_vibration_sensor_sim(float current) {
    // Random drift +/- 0.1 g, occasional spikes
    float delta = ((float)(rand() % 21) - 10.0f) / 100.0f;   // -0.10 .. +0.10
    if ((rand() % 20) == 0) delta += 0.15f;                  // ~5% spike
    float next = current + delta * 0.25f; // smooth it
    return clampf(next, 0.00f, 1.50f);
}

// -----------------------------------------------------------------------------
// Tasks
// -----------------------------------------------------------------------------
static void pressure_task(void* arg) {
    (void)arg;
    TickType_t last = xTaskGetTickCount();
    for (;;) {
        vTaskDelayUntil(&last, pdMS_TO_TICKS(PRESSURE_PERIOD_MS));
        // Simulate sensor
        float newVal;
        {
            // Read based on previous state for smoother evolution
            xSemaphoreTake(g_dataMutex, portMAX_DELAY);
            float prev = g_pressure_kpa;
            xSemaphoreGive(g_dataMutex);
            newVal = read_pressure_sensor_sim(prev);
        }
        // Write shared
        xSemaphoreTake(g_dataMutex, portMAX_DELAY);
        g_pressure_kpa = newVal;
        xSemaphoreGive(g_dataMutex);
    }
}

static void vibration_task(void* arg) {
    (void)arg;
    TickType_t last = xTaskGetTickCount();
    for (;;) {
        vTaskDelayUntil(&last, pdMS_TO_TICKS(VIBRATION_PERIOD_MS));
        float newVal;
        {
            xSemaphoreTake(g_dataMutex, portMAX_DELAY);
            float prev = g_vibration_g;
            xSemaphoreGive(g_dataMutex);
            newVal = read_vibration_sensor_sim(prev);
        }
        xSemaphoreTake(g_dataMutex, portMAX_DELAY);
        g_vibration_g = newVal;
        xSemaphoreGive(g_dataMutex);
    }
}

static void display_task(void* arg) {
    (void)arg;
    TickType_t last = xTaskGetTickCount();
    for (;;) {
        vTaskDelayUntil(&last, pdMS_TO_TICKS(DISPLAY_PERIOD_MS));
        float p, v;
        xSemaphoreTake(g_dataMutex, portMAX_DELAY);
        p = g_pressure_kpa; v = g_vibration_g;
        xSemaphoreGive(g_dataMutex);
        printf("[Display] %8ums  Current Pressure: %.2f kPa, Vibration: %.2f g\n", (unsigned)now_ms(), p, v);
        fflush(stdout);
    }
}

static void logging_task(void* arg) {
    (void)arg;

    // Open the log file (safe version on MSVC).
#ifdef _MSC_VER
    if (fopen_s(&g_logFile, "plant_log.txt", "w") != 0) {
        g_logFile = NULL;
    }
#else
    g_logFile = fopen("plant_log.txt", "w");
#endif

    if (!g_logFile) {
        // File open failed — continue silently with console-only output
        printf("[WARN] %8ums  Could not open plant_log.txt for writing. Continuing without file logging.\n", (unsigned)now_ms());
        fflush(stdout);
    }
    else {
        fprintf(g_logFile, "# Industrial Plant Monitoring Log\n");
        fprintf(g_logFile, "# Columns: Timestamp_ms, Pressure_kPa, Vibration_g\n");
        fflush(g_logFile);
    }

    TickType_t last = xTaskGetTickCount();
    for (;;) {
        vTaskDelayUntil(&last, pdMS_TO_TICKS(LOG_PERIOD_MS));
        float p, v;
        xSemaphoreTake(g_dataMutex, portMAX_DELAY);
        p = g_pressure_kpa; v = g_vibration_g;
        xSemaphoreGive(g_dataMutex);

        // Console summary (optional)
        printf("[Log]     %8ums  Pressure: %.2f kPa, Vibration: %.2f g\n", (unsigned)now_ms(), p, v);
        fflush(stdout);

        // File logging
        if (g_logFile) {
            fprintf(g_logFile, "Timestamp: %ums, Pressure: %.2f kPa, Vibration: %.2f g\n", (unsigned)now_ms(), p, v);
            fflush(g_logFile);
        }
    }
}

static void shutdown_task(void* arg) {
    (void)arg;
    vTaskDelay(pdMS_TO_TICKS(DEMO_RUNTIME_MS));
    printf("[INFO]    %8ums  Demo runtime reached (%d ms). Shutting down...\n", (unsigned)now_ms(), DEMO_RUNTIME_MS);
    fflush(stdout);
    vTaskEndScheduler();
}

// -----------------------------------------------------------------------------
// main
// -----------------------------------------------------------------------------
int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);   // immediate console output
    srand((unsigned)time(NULL));

    g_dataMutex = xSemaphoreCreateMutex();
    configASSERT(g_dataMutex != NULL);

    BaseType_t ok = pdPASS;
    ok &= xTaskCreate(pressure_task, "pressure", 768, NULL, tskIDLE_PRIORITY + 2, NULL);
    ok &= xTaskCreate(vibration_task, "vibration", 768, NULL, tskIDLE_PRIORITY + 2, NULL);
    ok &= xTaskCreate(display_task, "display", 768, NULL, tskIDLE_PRIORITY + 1, NULL);
    ok &= xTaskCreate(logging_task, "logger", 896, NULL, tskIDLE_PRIORITY + 1, NULL);
    ok &= xTaskCreate(shutdown_task, "shutdown", 512, NULL, tskIDLE_PRIORITY + 1, NULL);

    configASSERT(ok == pdPASS);

    // Start scheduler (on Windows, tasks run on Win32 threads)
    vTaskStartScheduler();

    //return here only after vTaskEndScheduler()
    if (g_logFile) { fclose(g_logFile); g_logFile = NULL; }
    return 0;
}

/*
Build notes (Visual Studio x64, FreeRTOS Win32 port):
1) Add FreeRTOS sources:
   - FreeRTOS-Kernel/*.c: tasks.c, queue.c, list.c, timers.c, event_groups.c, stream_buffer.c
   - FreeRTOS-Kernel/portable/MSVC-MingW/port.c
   - FreeRTOS-Kernel/portable/MemMang/heap_4.c  (ensure only ONE heap_x.c is added)
   Include paths: FreeRTOS-Kernel/include, FreeRTOS-Kernel/portable/MSVC-MingW, <your config dir>
2) Ensure FreeRTOSConfig.h defines a sufficiently large heap, e.g.:
     #define configTOTAL_HEAP_SIZE ( ( size_t ) ( 1024 * 1024 ) )
3) Project ? Properties ? Advanced: Character Set = Use Multi-Byte Character Set.
4) Linker ? System ? Subsystem = Console. Platform = x64.
5) Run the program; check console output and plant_log.txt in the working directory.
*/
