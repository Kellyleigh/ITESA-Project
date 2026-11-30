#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include <time.h>

// FreeRTOS
#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"
#include "semphr.h"

// ---------------------------------------------
// Configuration
// ---------------------------------------------
#define MAX_SLOTS               20
#define VEH_ID_LEN              16
#define SLOT_ID_LEN             4

#define LOG_MSG_LEN             160

#define DEMO_RUNTIME_MS         (60 * 1000)   // run demo for 60s
#define MONITOR_PERIOD_MS       2000
#define DISPLAY_PERIOD_MS       2000
#define NORMAL_ENTRY_PERIOD_MS  3000
#define VIP_ENTRY_PERIOD_MS     7000
#define EXIT_PERIOD_MS          5000

// ---------------------------------------------
// Data structures
// ---------------------------------------------

typedef struct {
    char id[SLOT_ID_LEN];      // e.g., "P01"
    bool occupied;
    char vehicleId[VEH_ID_LEN];
} Slot;

typedef struct {
    char vehicleId[VEH_ID_LEN];
    BaseType_t isVIP;          // pdTRUE if VIP
} VehicleEvent;

typedef struct {
    int slotIndex;             // index of slot to release
} ExitEvent;

// ---------------------------------------------
// Globals
// ---------------------------------------------
static Slot g_slots[MAX_SLOTS];
static SemaphoreHandle_t g_slotsMutex = NULL;

static QueueHandle_t g_qVIP = NULL; // VehicleEvent
static QueueHandle_t g_qNormal = NULL; // VehicleEvent
static QueueHandle_t g_qExits = NULL; // ExitEvent
static QueueHandle_t g_qLogs = NULL; // char[LOG_MSG_LEN]

static FILE* g_logFile = NULL;

// ---------------------------------------------
// Helpers
// ---------------------------------------------
static uint32_t now_ms(void) {
    return (uint32_t)(xTaskGetTickCount() * portTICK_PERIOD_MS);
}

static void send_logf(const char* level, const char* fmt, ...) {
    char msg[LOG_MSG_LEN];
    int n = snprintf(msg, sizeof(msg), "[%s] %8u ms ", level, (unsigned)now_ms());
    if (n < 0) n = 0;

    va_list ap;
    va_start(ap, fmt);
    vsnprintf(msg + n, sizeof(msg) - (size_t)n, fmt, ap);
    va_end(ap);

    // Enqueue the message (best-effort if queue is full)
    (void)xQueueSend(g_qLogs, msg, 0);
}

static int nearest_free_slot_locked(void) {
    // g_slotsMutex must already be held
    for (int i = 0; i < MAX_SLOTS; ++i) {
        if (!g_slots[i].occupied) return i;
    }
    return -1; // none
}

static int remaining_free_locked(void) {
    int freeCount = 0;
    for (int i = 0; i < MAX_SLOTS; ++i) if (!g_slots[i].occupied) ++freeCount;
    return freeCount;
}

static void assign_slot_locked(int slotIdx, const char* vehicleId, BaseType_t isVIP) {
    g_slots[slotIdx].occupied = true;
    strncpy_s(g_slots[slotIdx].vehicleId, VEH_ID_LEN, vehicleId, _TRUNCATE);
    send_logf(isVIP ? "WARNING" : "INFO", "Slot ID: %s, Vehicle ID: %s, Assigned, Priority: %s",
        g_slots[slotIdx].id, g_slots[slotIdx].vehicleId, isVIP ? "VIP" : "Normal");
    send_logf("INFO", "Remaining Available Slots: %d", remaining_free_locked());
}

static void release_slot_locked(int slotIdx) {
    if (slotIdx < 0 || slotIdx >= MAX_SLOTS) return;
    if (!g_slots[slotIdx].occupied) return;

    char veh[VEH_ID_LEN];
    strncpy_s(veh, VEH_ID_LEN, g_slots[slotIdx].vehicleId, _TRUNCATE);

    send_logf("ALERT", "Vehicle Exit Detected. Slot ID: %s, Vehicle ID: %s",
        g_slots[slotIdx].id, veh);

    g_slots[slotIdx].occupied = false;
    g_slots[slotIdx].vehicleId[0] = '\0';

    send_logf("INFO", "Slot Released: %s", g_slots[slotIdx].id);
    send_logf("INFO", "Updated Available Slots: %d", remaining_free_locked());
}

// ---------------------------------------------
// Tasks
// ---------------------------------------------

static void log_task(void* arg) {
    (void)arg;

    // Open log file lazily inside task
    if (fopen_s(&g_logFile, "parking_log.txt", "w") != 0) {
        g_logFile = NULL;
        send_logf("ERROR", "Failed to open parking_log.txt for writing");
    }

    char msg[LOG_MSG_LEN];
    for (;;) {
        if (xQueueReceive(g_qLogs, msg, portMAX_DELAY) == pdTRUE) {
            // Console
            puts(msg);
            fflush(stdout);
            // File
            if (g_logFile) {
                fprintf(g_logFile, "%s\n", msg);
                fflush(g_logFile);
            }
        }
    }
}

static void slot_monitor_task(void* arg) {
    (void)arg;
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(MONITOR_PERIOD_MS));
        xSemaphoreTake(g_slotsMutex, portMAX_DELAY);
        int freeCount = remaining_free_locked();
        xSemaphoreGive(g_slotsMutex);
        send_logf("INFO", "Remaining Available Slots: %d", freeCount);
    }
}

static void entry_task(void* arg) {
    (void)arg;
    VehicleEvent ev;

    for (;;) {
        // Always prefer VIP events if available
        if (xQueueReceive(g_qVIP, &ev, pdMS_TO_TICKS(100)) != pdTRUE) {
            // No VIP immediately available; check normal queue with block
            (void)xQueueReceive(g_qNormal, &ev, pdMS_TO_TICKS(100));
        }

        if (ev.vehicleId[0] == '\0') {
            // no event received in this cycle
            continue;
        }

        xSemaphoreTake(g_slotsMutex, portMAX_DELAY);
        int freeIdx = nearest_free_slot_locked();
        if (freeIdx >= 0) {
            assign_slot_locked(freeIdx, ev.vehicleId, ev.isVIP);
        }
        else {
            send_logf("ERROR", "No available slots for Vehicle ID: %s (Priority: %s)",
                ev.vehicleId, ev.isVIP ? "VIP" : "Normal");
        }
        xSemaphoreGive(g_slotsMutex);

        // clear ev for next iteration
        memset(&ev, 0, sizeof(ev));
    }
}

static void exit_task(void* arg) {
    (void)arg;
    ExitEvent ex;
    for (;;) {
        if (xQueueReceive(g_qExits, &ex, portMAX_DELAY) == pdTRUE) {
            xSemaphoreTake(g_slotsMutex, portMAX_DELAY);
            release_slot_locked(ex.slotIndex);
            xSemaphoreGive(g_slotsMutex);
        }
    }
}

static void simulator_task(void* arg) {
    (void)arg;
    TickType_t lastWake = xTaskGetTickCount();
    int normalCounter = 1;
    int vipCounter = 1;

    for (;;) {
        // Periodic normal vehicle arrival
        if (xTaskGetTickCount() - lastWake >= pdMS_TO_TICKS(NORMAL_ENTRY_PERIOD_MS)) {
            lastWake = xTaskGetTickCount();
        }

        // Normal arrival
        {
            VehicleEvent v = { 0 };
            snprintf(v.vehicleId, sizeof(v.vehicleId), "V%03d", normalCounter++);
            v.isVIP = pdFALSE;
            (void)xQueueSend(g_qNormal, &v, 0);
            send_logf("INFO", "Normal Vehicle Detected. Vehicle ID: %s", v.vehicleId);
        }

        vTaskDelay(pdMS_TO_TICKS(1000));

        // VIP arrival occasionally
        if ((normalCounter % (VIP_ENTRY_PERIOD_MS / 1000)) == 0) {
            VehicleEvent v = { 0 };
            snprintf(v.vehicleId, sizeof(v.vehicleId), "VIP%03d", vipCounter++);
            v.isVIP = pdTRUE;
            (void)xQueueSend(g_qVIP, &v, 0);
            send_logf("WARNING", "VIP Vehicle Detected! Vehicle ID: %s", v.vehicleId);
        }

        // Random exit roughly every EXIT_PERIOD_MS
        if ((normalCounter % (EXIT_PERIOD_MS / 1000)) == 0) {
            // pick a random occupied slot to exit
            xSemaphoreTake(g_slotsMutex, portMAX_DELAY);
            int occupiedCount = 0;
            for (int i = 0; i < MAX_SLOTS; ++i) if (g_slots[i].occupied) ++occupiedCount;
            if (occupiedCount > 0) {
                int pick = rand() % occupiedCount;
                int idx = -1;
                for (int i = 0; i < MAX_SLOTS; ++i) if (g_slots[i].occupied) {
                    if (pick-- == 0) { idx = i; break; }
                }
                // Prepare exit event after releasing mutex to avoid blocking logger
                xSemaphoreGive(g_slotsMutex);
                ExitEvent ex = { .slotIndex = idx };
                (void)xQueueSend(g_qExits, &ex, 0);
            }
            else {
                xSemaphoreGive(g_slotsMutex);
            }
        }

        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}

static void shutdown_task(void* arg) {
    (void)arg;
    vTaskDelay(pdMS_TO_TICKS(DEMO_RUNTIME_MS));
    send_logf("INFO", "Demo runtime reached (%d ms). Shutting down...", DEMO_RUNTIME_MS);
    vTaskEndScheduler();
}

// ---------------------------------------------
// Initialization
// ---------------------------------------------
static void init_slots(void) {
    for (int i = 0; i < MAX_SLOTS; ++i) {
        snprintf(g_slots[i].id, sizeof(g_slots[i].id), "P%02d", i + 1);
        g_slots[i].occupied = false;
        g_slots[i].vehicleId[0] = '\0';
    }
}

// ---------------------------------------------
// main()
// ---------------------------------------------
int main(void) {
    // Ensure immediate console output while debugging
    setvbuf(stdout, NULL, _IONBF, 0);

    srand((unsigned)time(NULL));

    init_slots();

    g_slotsMutex = xSemaphoreCreateMutex();
    g_qVIP = xQueueCreate(16, sizeof(VehicleEvent));
    g_qNormal = xQueueCreate(32, sizeof(VehicleEvent));
    g_qExits = xQueueCreate(16, sizeof(ExitEvent));
    g_qLogs = xQueueCreate(64, LOG_MSG_LEN);

    configASSERT(g_slotsMutex);
    configASSERT(g_qVIP && g_qNormal && g_qExits && g_qLogs);

    // Create tasks
    BaseType_t ok = pdPASS;
    ok &= xTaskCreate(log_task, "logger", 1024, NULL, tskIDLE_PRIORITY + 3, NULL);
    ok &= xTaskCreate(slot_monitor_task, "monitor", 768, NULL, tskIDLE_PRIORITY + 2, NULL);
    ok &= xTaskCreate(entry_task, "entry", 896, NULL, tskIDLE_PRIORITY + 2, NULL);
    ok &= xTaskCreate(exit_task, "exit", 768, NULL, tskIDLE_PRIORITY + 2, NULL);
    ok &= xTaskCreate(simulator_task, "sim", 896, NULL, tskIDLE_PRIORITY + 1, NULL);
    ok &= xTaskCreate(shutdown_task, "shutdown", 512, NULL, tskIDLE_PRIORITY + 1, NULL);
    configASSERT(ok == pdPASS);

    // Start scheduler
    vTaskStartScheduler();

    // Execution resumes here only after vTaskEndScheduler()
    if (g_logFile) {
        fclose(g_logFile);
        g_logFile = NULL;
    }

    return 0;
}

/*
Build notes (Visual Studio, FreeRTOS Windows Port):
1) Use the FreeRTOS Win32 demo (or add the Win32 port files) – include directories must contain:
   - FreeRTOS-Kernel/include, portable/MSVC-MingW, and your config directory (FreeRTOSConfig.h).
2) Add heap_4.c (or another heap_x.c) to the project, and ensure configTOTAL_HEAP_SIZE is large enough.
3) Create a Console Application (Subsystem: Console). Compile as C (not C++), or adjust prototypes if compiling as C++.
4) Place this file as main.c, build, run. The program writes to console and parking_log.txt in the working directory.
*/
