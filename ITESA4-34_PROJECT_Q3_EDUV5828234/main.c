#define _CRT_SECURE_NO_WARNINGS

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

// -----------------------------------------------------------------------------
// Configuration
// -----------------------------------------------------------------------------
#define DEMO_RUNTIME_MS          (60 * 1000)   // run for 60 seconds

#define NS_GREEN_MS              (10 * 1000)
#define NS_YELLOW_MS             (2  * 1000)
#define NS_RED_MS                (12 * 1000)   // equals EW green+yellow

#define EW_GREEN_MS              NS_RED_MS     // 12s total (10+2)
#define EW_YELLOW_MS             (2 * 1000)

#define DISPLAY_PERIOD_MS        (1000)

#define LOG_MSG_LEN              160

// -----------------------------------------------------------------------------
// Types
// -----------------------------------------------------------------------------
typedef enum { TL_RED = 0, TL_YELLOW = 1, TL_GREEN = 2 } LightState;

typedef struct {
    LightState ns;
    LightState ew;
} IntersectionState;

typedef struct {
    char text[LOG_MSG_LEN];
} LogMsg;

// -----------------------------------------------------------------------------
// Globals
// -----------------------------------------------------------------------------
static IntersectionState g_state = { TL_GREEN, TL_RED }; // start NS green, EW red
static SemaphoreHandle_t g_stateMutex = NULL;            // protects g_state
static QueueHandle_t g_logQ = NULL;                      // LogMsg
static FILE* g_logFile = NULL;

// -----------------------------------------------------------------------------
// Helpers
// -----------------------------------------------------------------------------
static uint32_t now_ms(void) { return (uint32_t)(xTaskGetTickCount() * portTICK_PERIOD_MS); }

static const char* s(LightState st) {
    switch (st) {
    case TL_RED: return "Red"; case TL_YELLOW: return "Yellow"; case TL_GREEN: return "Green";
    default: return "?";
    }
}

static void queue_logf(const char* fmt, ...) {
    LogMsg m; memset(&m, 0, sizeof(m));
    int n = snprintf(m.text, sizeof(m.text), "Timestamp: %ums, ", (unsigned)now_ms());
    if (n < 0) n = 0;
    va_list ap; va_start(ap, fmt);
    vsnprintf(m.text + n, sizeof(m.text) - (size_t)n, fmt, ap);
    va_end(ap);
    m.text[sizeof(m.text) - 1] = '\0';
    (void)xQueueSend(g_logQ, &m, 0);
}

static void get_state(IntersectionState* out) {
    xSemaphoreTake(g_stateMutex, portMAX_DELAY);
    *out = g_state;
    xSemaphoreGive(g_stateMutex);
}

static void set_state(LightState ns, LightState ew) {
    xSemaphoreTake(g_stateMutex, portMAX_DELAY);
    g_state.ns = ns; g_state.ew = ew;
    xSemaphoreGive(g_stateMutex);
}

static void log_transition(const char* reason) {
    IntersectionState st; get_state(&st);
    queue_logf("North-South: %s, East-West: %s%s%s", s(st.ns), s(st.ew),
        reason ? ", " : "", reason ? reason : "");
}

// -----------------------------------------------------------------------------
// Tasks
// -----------------------------------------------------------------------------
// Scheduler task: Drives the intersection phases and notifies the logger at each transition.
static void phase_scheduler_task(void* arg) {
    (void)arg;

    // Start phase: NS Green, EW Red
    set_state(TL_GREEN, TL_RED);
    log_transition("Start");

    for (;;) {
        // NS Green (10s), EW Red
        vTaskDelay(pdMS_TO_TICKS(NS_GREEN_MS));
        set_state(TL_YELLOW, TL_RED);
        log_transition("NS -> Yellow");

        // NS Yellow (2s), EW Red
        vTaskDelay(pdMS_TO_TICKS(NS_YELLOW_MS));
        set_state(TL_RED, TL_GREEN);
        log_transition("EW -> Green");

        // EW Green (10s of the 12s red for NS)
        vTaskDelay(pdMS_TO_TICKS(NS_GREEN_MS));
        set_state(TL_RED, TL_YELLOW);
        log_transition("EW -> Yellow");

        // EW Yellow (2s)
        vTaskDelay(pdMS_TO_TICKS(NS_YELLOW_MS));
        set_state(TL_GREEN, TL_RED);
        log_transition("NS -> Green");
    }
}

// NS task: acts on the current state (placeholder to satisfy the "task per direction" requirement)
static void north_south_task(void* arg) {
    (void)arg;
    IntersectionState st, prev = { (LightState)255, (LightState)255 };
    for (;;) {
        get_state(&st);
        if (st.ns != prev.ns) {
            // Local action hook if you wanted to drive GPIOs/LEDs; here we just note change
            prev.ns = st.ns;
        }
        vTaskDelay(pdMS_TO_TICKS(50)); // small polling period
    }
}

// EW task: acts on the current state (placeholder to satisfy the "task per direction" requirement)
static void east_west_task(void* arg) {
    (void)arg;
    IntersectionState st, prev = { (LightState)255, (LightState)255 };
    for (;;) {
        get_state(&st);
        if (st.ew != prev.ew) {
            prev.ew = st.ew;
        }
        vTaskDelay(pdMS_TO_TICKS(50));
    }
}

// Display task: prints the current state every 1 second
static void display_task(void* arg) {
    (void)arg;
    TickType_t last = xTaskGetTickCount();
    for (;;) {
        vTaskDelayUntil(&last, pdMS_TO_TICKS(DISPLAY_PERIOD_MS));
        IntersectionState st; get_state(&st);
        printf("[Display] %8ums  North-South: %s, East-West: %s\n", (unsigned)now_ms(), s(st.ns), s(st.ew));
        fflush(stdout);
    }
}

// Logging task: writes transition messages enqueued by scheduler into traffic_log.txt
static void logging_task(void* arg) {
    (void)arg;

#ifdef _MSC_VER
    if (fopen_s(&g_logFile, "traffic_log.txt", "w") != 0) { g_logFile = NULL; }
#else
    g_logFile = fopen("traffic_log.txt", "w");
#endif
    if (!g_logFile) {
        printf("[WARN]    %8ums  Could not open traffic_log.txt. Continuing without file logging.\n", (unsigned)now_ms());
        fflush(stdout);
    }
    else {
        fprintf(g_logFile, "# Traffic Light Log\n# Columns: Timestamp_ms, North-South, East-West, Note\n");
        fflush(g_logFile);
    }

    LogMsg m;
    for (;;) {
        if (xQueueReceive(g_logQ, &m, portMAX_DELAY) == pdTRUE) {
            // Console mirror (optional)
            printf("[Log]     %s\n", m.text);
            fflush(stdout);
            if (g_logFile) { fprintf(g_logFile, "%s\n", m.text); fflush(g_logFile); }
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

    g_stateMutex = xSemaphoreCreateMutex();
    g_logQ = xQueueCreate(32, sizeof(LogMsg));
    configASSERT(g_stateMutex && g_logQ);

    BaseType_t ok = pdPASS;
    ok &= xTaskCreate(phase_scheduler_task, "scheduler", 1024, NULL, tskIDLE_PRIORITY + 3, NULL);
    ok &= xTaskCreate(north_south_task, "NS", 768, NULL, tskIDLE_PRIORITY + 2, NULL);
    ok &= xTaskCreate(east_west_task, "EW", 768, NULL, tskIDLE_PRIORITY + 2, NULL);
    ok &= xTaskCreate(display_task, "display", 768, NULL, tskIDLE_PRIORITY + 1, NULL);
    ok &= xTaskCreate(logging_task, "logger", 896, NULL, tskIDLE_PRIORITY + 1, NULL);
    ok &= xTaskCreate(shutdown_task, "shutdown", 512, NULL, tskIDLE_PRIORITY + 1, NULL);
    configASSERT(ok == pdPASS);

    vTaskStartScheduler();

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
3) Project → Properties → Advanced: Character Set = Use Multi-Byte Character Set.
4) Linker → System → Subsystem = Console. Platform = x64.
5) Run the program; console updates every 1s; transitions logged to traffic_log.txt.
*/
