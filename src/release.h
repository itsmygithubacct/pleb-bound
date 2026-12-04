#ifndef PLEB_BOUND_RELEASE_H
#define PLEB_BOUND_RELEASE_H

#include "game.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define PLEB_RUNTIME_LOG_MAX_BYTES (16u * 1024u)
#define PLEB_RELEASE_UPDATE_HZ UINT32_C(30)
#define PLEB_RELEASE_QUICK_UPDATES UINT32_C(36000)
#define PLEB_RELEASE_FULL_UPDATES UINT32_C(2592000)
#define PLEB_RELEASE_QUICK_EXPECTED_CRC UINT32_C(0xfc176c1a)
#define PLEB_RELEASE_FULL_EXPECTED_CRC UINT32_C(0xb4768077)

typedef enum pleb_runtime_event {
    PLEB_RUNTIME_EVENT_START = 0,
    PLEB_RUNTIME_EVENT_GRAPHICS,
    PLEB_RUNTIME_EVENT_SAVE,
    PLEB_RUNTIME_EVENT_INPUT,
    PLEB_RUNTIME_EVENT_AUDIO,
    PLEB_RUNTIME_EVENT_TERMINAL,
    PLEB_RUNTIME_EVENT_RENDERER,
    PLEB_RUNTIME_EVENT_CLOCK,
    PLEB_RUNTIME_EVENT_SIGNAL,
    PLEB_RUNTIME_EVENT_RECOVERY,
    PLEB_RUNTIME_EVENT_STOP,
    PLEB_RUNTIME_EVENT_ROTATE,
    PLEB_RUNTIME_EVENT_COUNT
} pleb_runtime_event;

typedef enum pleb_runtime_result {
    PLEB_RUNTIME_RESULT_OK = 0,
    PLEB_RUNTIME_RESULT_DEGRADED,
    PLEB_RUNTIME_RESULT_FAILURE,
    PLEB_RUNTIME_RESULT_COUNT
} pleb_runtime_result;

typedef struct pleb_runtime_log {
    kilixstate_store store;
    char bytes[PLEB_RUNTIME_LOG_MAX_BYTES + 1u];
    size_t size;
    uint32_t next_sequence;
    bool initialized;
} pleb_runtime_log;

typedef struct pleb_release_readiness_report {
    uint32_t checks;
    uint32_t updates;
    uint32_t simulated_seconds;
    uint32_t world_updates;
    uint32_t battle_updates;
    uint32_t encounters;
    uint32_t save_roundtrips;
    uint32_t durable_saves;
    uint32_t log_records;
    uint32_t hash;
} pleb_release_readiness_report;

bool pleb_runtime_log_init(pleb_runtime_log *log,
                           const char *base_directory);
bool pleb_runtime_log_write(pleb_runtime_log *log,
                            pleb_runtime_event event,
                            pleb_runtime_result result,
                            uint32_t code);
void pleb_runtime_log_close(pleb_runtime_log *log);

bool pleb_release_readiness_test(
    const char *base_directory, uint32_t updates,
    pleb_release_readiness_report *report,
    char *error, size_t error_size);

#endif
