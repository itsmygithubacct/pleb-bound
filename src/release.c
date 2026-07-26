#include "release.h"

#include "content.h"

#include <errno.h>
#include <fcntl.h>
#include <inttypes.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

#define PLEB_RELEASE_CHECK_WRITABLE UINT32_C(0x01)
#define PLEB_RELEASE_CHECK_LOGGING UINT32_C(0x02)
#define PLEB_RELEASE_CHECK_RECOVERY UINT32_C(0x04)
#define PLEB_RELEASE_CHECK_SIGNAL UINT32_C(0x08)
#define PLEB_RELEASE_CHECK_WORLD UINT32_C(0x10)
#define PLEB_RELEASE_CHECK_BATTLE UINT32_C(0x20)
#define PLEB_RELEASE_CHECK_ROUNDTRIP UINT32_C(0x40)
#define PLEB_RELEASE_CHECK_ALL UINT32_C(0x7f)

static const char *const RUNTIME_EVENT_NAMES[
    PLEB_RUNTIME_EVENT_COUNT] = {
    "start",
    "graphics",
    "save",
    "input",
    "audio",
    "terminal",
    "renderer",
    "clock",
    "signal",
    "recovery",
    "stop",
    "rotate"
};

static const char *const RUNTIME_RESULT_NAMES[
    PLEB_RUNTIME_RESULT_COUNT] = {
    "ok",
    "degraded",
    "failure"
};

static bool release_fail(char *error, size_t error_size,
                         const char *message)
{
    if (error && error_size)
        (void)snprintf(error, error_size, "%s", message);
    return false;
}

static bool runtime_name_known(const char *name,
                               const char *const *names,
                               size_t count)
{
    size_t index;
    if (!name) return false;
    for (index = 0u; index < count; ++index)
        if (strcmp(name, names[index]) == 0) return true;
    return false;
}

static bool runtime_log_validate(const char *bytes, size_t size,
                                 uint32_t *last_sequence,
                                 uint32_t *record_count)
{
    size_t offset = 0u;
    uint32_t previous = 0u;
    uint32_t records = 0u;
    if ((!bytes && size != 0u) || size > PLEB_RUNTIME_LOG_MAX_BYTES)
        return false;
    while (offset < size) {
        char event[16];
        char result[16];
        uint32_t sequence;
        uint32_t code;
        uint32_t content;
        uint32_t save_version;
        int consumed = 0;
        size_t line_size;
        const char *newline =
            memchr(bytes + offset, '\n', size - offset);
        size_t index;
        if (!newline) return false;
        line_size = (size_t)(newline - (bytes + offset));
        if (line_size == 0u || line_size > 160u) return false;
        for (index = 0u; index < line_size; ++index) {
            unsigned char byte =
                (unsigned char)bytes[offset + index];
            if (byte < 0x20u || byte > 0x7eu) return false;
        }
        if (sscanf(
                bytes + offset,
                "PLEB1 seq=%" SCNu32
                " event=%15[a-z] result=%15[a-z]"
                " code=%" SCNu32 " content=%" SCNx32
                " save=%" SCNu32 "%n",
                &sequence, event, result, &code, &content,
                &save_version, &consumed) != 6 ||
            consumed < 0 || (size_t)consumed != line_size ||
            sequence == 0u ||
            (records > 0u && sequence != previous + UINT32_C(1)) ||
            !runtime_name_known(
                event, RUNTIME_EVENT_NAMES,
                PLEB_RUNTIME_EVENT_COUNT) ||
            !runtime_name_known(
                result, RUNTIME_RESULT_NAMES,
                PLEB_RUNTIME_RESULT_COUNT) ||
            content != PLEB_CONTENT_CRC ||
            save_version != GAME_SAVE_VERSION)
            return false;
        previous = sequence;
        records++;
        offset += line_size + 1u;
    }
    if (last_sequence) *last_sequence = previous;
    if (record_count) *record_count = records;
    return true;
}

static bool runtime_log_append(
    pleb_runtime_log *log, pleb_runtime_event event,
    pleb_runtime_result result, uint32_t code)
{
    int length;
    if (!log || event < PLEB_RUNTIME_EVENT_START ||
        event >= PLEB_RUNTIME_EVENT_COUNT ||
        result < PLEB_RUNTIME_RESULT_OK ||
        result >= PLEB_RUNTIME_RESULT_COUNT ||
        log->next_sequence == 0u)
        return false;
    length = snprintf(
        log->bytes + log->size,
        sizeof log->bytes - log->size,
        "PLEB1 seq=%" PRIu32 " event=%s result=%s"
        " code=%" PRIu32 " content=%08" PRIx32
        " save=%u\n",
        log->next_sequence, RUNTIME_EVENT_NAMES[event],
        RUNTIME_RESULT_NAMES[result], code,
        PLEB_CONTENT_CRC, (unsigned int)GAME_SAVE_VERSION);
    if (length < 0 ||
        (size_t)length >= sizeof log->bytes - log->size)
        return false;
    log->size += (size_t)length;
    log->next_sequence++;
    return true;
}

bool pleb_runtime_log_init(pleb_runtime_log *log,
                           const char *base_directory)
{
    kilixstate_options options;
    kilixstate_result result;
    size_t loaded = 0u;
    uint32_t last_sequence = 0u;
    bool recovered = false;
    uint32_t recovery_code = 0u;
    if (!log) return false;
    (void)memset(log, 0, sizeof *log);
    log->store.directory_fd = -1;
    kilixstate_options_init(&options);
    options.app_id = GAME_PROFILE.id;
    options.filename = "runtime.log";
    options.base_directory = base_directory;
    options.max_payload = PLEB_RUNTIME_LOG_MAX_BYTES;
    options.format = KILIXSTATE_FORMAT_RAW;
    result = kilixstate_store_init(&log->store, &options);
    if (result != KILIXSTATE_OK) return false;
    result = kilixstate_load(
        &log->store, log->bytes, PLEB_RUNTIME_LOG_MAX_BYTES,
        &loaded);
    if (result == KILIXSTATE_OK) {
        if (!runtime_log_validate(
                log->bytes, loaded, &last_sequence, NULL) ||
            last_sequence == UINT32_MAX) {
            recovered = true;
            recovery_code = (uint32_t)KILIXSTATE_CORRUPT;
            loaded = 0u;
            last_sequence = 0u;
        }
    } else if (result != KILIXSTATE_NOT_FOUND) {
        recovered = true;
        recovery_code = (uint32_t)result;
        loaded = 0u;
        last_sequence = 0u;
    }
    log->size = loaded;
    log->bytes[loaded] = '\0';
    log->next_sequence = last_sequence + UINT32_C(1);
    log->initialized = true;
    if (recovered &&
        !pleb_runtime_log_write(
            log, PLEB_RUNTIME_EVENT_RECOVERY,
            PLEB_RUNTIME_RESULT_OK, recovery_code)) {
        pleb_runtime_log_close(log);
        return false;
    }
    return true;
}

bool pleb_runtime_log_write(pleb_runtime_log *log,
                            pleb_runtime_event event,
                            pleb_runtime_result result,
                            uint32_t code)
{
    char line[192];
    int required;
    if (!log || !log->initialized) return false;
    required = snprintf(
        line, sizeof line,
        "PLEB1 seq=%" PRIu32 " event=%s result=%s"
        " code=%" PRIu32 " content=%08" PRIx32
        " save=%u\n",
        log->next_sequence,
        event >= PLEB_RUNTIME_EVENT_START &&
            event < PLEB_RUNTIME_EVENT_COUNT ?
            RUNTIME_EVENT_NAMES[event] : "",
        result >= PLEB_RUNTIME_RESULT_OK &&
            result < PLEB_RUNTIME_RESULT_COUNT ?
            RUNTIME_RESULT_NAMES[result] : "",
        code, PLEB_CONTENT_CRC,
        (unsigned int)GAME_SAVE_VERSION);
    if (required < 0 || (size_t)required >= sizeof line ||
        (event < PLEB_RUNTIME_EVENT_START ||
         event >= PLEB_RUNTIME_EVENT_COUNT) ||
        (result < PLEB_RUNTIME_RESULT_OK ||
         result >= PLEB_RUNTIME_RESULT_COUNT))
        return false;
    if ((size_t)required >
        PLEB_RUNTIME_LOG_MAX_BYTES - log->size) {
        log->size = 0u;
        log->bytes[0] = '\0';
        log->next_sequence = 1u;
        if (!runtime_log_append(
                log, PLEB_RUNTIME_EVENT_ROTATE,
                PLEB_RUNTIME_RESULT_OK, 0u))
            return false;
    }
    if (!runtime_log_append(log, event, result, code))
        return false;
    if (kilixstate_save(
            &log->store, log->bytes, log->size) != KILIXSTATE_OK)
        return false;
    return true;
}

void pleb_runtime_log_close(pleb_runtime_log *log)
{
    if (!log) return;
    if (log->store.initialized)
        kilixstate_store_close(&log->store);
    log->initialized = false;
}

static bool init_recovery_store(kilixstate_store *store,
                                const char *base_directory)
{
    kilixstate_options options;
    kilixstate_options_init(&options);
    options.app_id = GAME_PROFILE.id;
    options.filename = "release-recovery.save";
    options.base_directory = base_directory;
    options.max_payload = GAME_SAVE_BYTES;
    return kilixstate_store_init(store, &options) == KILIXSTATE_OK;
}

static bool path_mode_is(const char *path, mode_t expected,
                         bool directory)
{
    struct stat status;
    if (!path || stat(path, &status) != 0) return false;
    if (directory ? !S_ISDIR(status.st_mode) :
                    !S_ISREG(status.st_mode))
        return false;
    return (status.st_mode & (mode_t)0777) == expected;
}

static bool store_paths(
    const kilixstate_store *store, char *file_path, size_t file_size,
    char *directory_path, size_t directory_size)
{
    char *slash;
    size_t length;
    if (!store || !file_path || !directory_path ||
        kilixstate_store_path(store, file_path, file_size) !=
            KILIXSTATE_OK)
        return false;
    slash = strrchr(file_path, '/');
    if (!slash) return false;
    length = (size_t)(slash - file_path);
    if (length == 0u || length >= directory_size) return false;
    (void)memcpy(directory_path, file_path, length);
    directory_path[length] = '\0';
    return true;
}

static bool write_all(int fd, const uint8_t *bytes, size_t size)
{
    size_t offset = 0u;
    while (offset < size) {
        ssize_t written = write(fd, bytes + offset, size - offset);
        if (written > 0) {
            offset += (size_t)written;
        } else if (written < 0 && errno == EINTR) {
            continue;
        } else {
            return false;
        }
    }
    return true;
}

static bool state_bytes_equal(const game_state *first,
                              const game_state *second)
{
    uint8_t first_bytes[GAME_SAVE_BYTES];
    uint8_t second_bytes[GAME_SAVE_BYTES];
    return first && second &&
           game_save_encode(first, first_bytes) == GAME_SAVE_BYTES &&
           game_save_encode(second, second_bytes) == GAME_SAVE_BYTES &&
           memcmp(first_bytes, second_bytes, GAME_SAVE_BYTES) == 0;
}

static bool roundtrip_state(game_state *game)
{
    uint8_t before[GAME_SAVE_BYTES];
    uint8_t after[GAME_SAVE_BYTES];
    game_state restored;
    if (!game ||
        game_save_encode(game, before) != GAME_SAVE_BYTES ||
        !game_save_decode(&restored, before, sizeof before) ||
        game_save_encode(&restored, after) != GAME_SAVE_BYTES ||
        memcmp(before, after, sizeof before) != 0)
        return false;
    *game = restored;
    return true;
}

static void put_u32(uint8_t *bytes, size_t offset, uint32_t value)
{
    bytes[offset] = (uint8_t)(value & UINT32_C(0xff));
    bytes[offset + 1u] =
        (uint8_t)((value >> 8) & UINT32_C(0xff));
    bytes[offset + 2u] =
        (uint8_t)((value >> 16) & UINT32_C(0xff));
    bytes[offset + 3u] =
        (uint8_t)((value >> 24) & UINT32_C(0xff));
}

static uint32_t release_report_hash(
    const game_state *game,
    const pleb_release_readiness_report *report)
{
    uint8_t bytes[GAME_SAVE_BYTES + 36u];
    size_t offset = GAME_SAVE_BYTES;
    if (!game || !report ||
        game_save_encode(game, bytes) != GAME_SAVE_BYTES)
        return 0u;
    put_u32(bytes, offset, report->checks);
    offset += 4u;
    put_u32(bytes, offset, report->updates);
    offset += 4u;
    put_u32(bytes, offset, report->simulated_seconds);
    offset += 4u;
    put_u32(bytes, offset, report->world_updates);
    offset += 4u;
    put_u32(bytes, offset, report->battle_updates);
    offset += 4u;
    put_u32(bytes, offset, report->encounters);
    offset += 4u;
    put_u32(bytes, offset, report->save_roundtrips);
    offset += 4u;
    put_u32(bytes, offset, report->durable_saves);
    offset += 4u;
    put_u32(bytes, offset, report->log_records);
    offset += 4u;
    return kilixstate_crc32(bytes, offset);
}

bool pleb_release_readiness_test(
    const char *base_directory, uint32_t updates,
    pleb_release_readiness_report *report,
    char *error, size_t error_size)
{
    static const char orphan_name[] =
        ".kilixstate.0000000000000000.tmp";
    pleb_release_readiness_report measured = {0};
    pleb_runtime_log runtime_log;
    kilixstate_store recovery_store;
    kilix_game_signal_scope signals = {0};
    game_state saved;
    game_state loaded;
    game_state soak;
    uint8_t saved_bytes[GAME_SAVE_BYTES];
    char save_path[KILIXSTATE_PATH_CAPACITY];
    char log_path[KILIXSTATE_PATH_CAPACITY];
    char directory_path[KILIXSTATE_PATH_CAPACITY];
    char log_directory[KILIXSTATE_PATH_CAPACITY];
    char orphan_path[KILIXSTATE_PATH_CAPACITY];
    uint32_t roundtrip_stride;
    uint32_t durable_stride;
    uint32_t index;
    size_t log_size = 0u;
    uint32_t log_count = 0u;
    int path_length;
    int orphan_fd = -1;
    bool signal_installed = false;
    bool log_ready = false;
    bool store_ready = false;
    bool orphan_created = false;
    bool ok = false;
    uint32_t expected_hash = 0u;

    (void)memset(&runtime_log, 0, sizeof runtime_log);
    (void)memset(&recovery_store, 0, sizeof recovery_store);
    recovery_store.directory_fd = -1;
    if (!base_directory || base_directory[0] != '/' ||
        updates < UINT32_C(1000) ||
        updates % PLEB_RELEASE_UPDATE_HZ != 0u)
        return release_fail(
            error, error_size,
            "release test requires an absolute directory and whole seconds");
    if (!pleb_runtime_log_init(&runtime_log, base_directory))
        return release_fail(
            error, error_size, "runtime log initialization failed");
    log_ready = true;
    if (!pleb_runtime_log_write(
            &runtime_log, PLEB_RUNTIME_EVENT_START,
            PLEB_RUNTIME_RESULT_OK, 0u))
        goto cleanup;
    measured.log_records++;
    if (!init_recovery_store(&recovery_store, base_directory))
        goto cleanup;
    store_ready = true;

    game_init(&saved);
    for (index = 1u; index < PLEB_PARTY_COUNT; ++index)
        if (!game_party_join(&saved, (int)index)) goto cleanup;
    if (game_save_encode(&saved, saved_bytes) != GAME_SAVE_BYTES ||
        game_save_store(&recovery_store, &saved) != KILIXSTATE_OK ||
        !store_paths(
            &recovery_store, save_path, sizeof save_path,
            directory_path, sizeof directory_path) ||
        !store_paths(
            &runtime_log.store, log_path, sizeof log_path,
            log_directory, sizeof log_directory) ||
        strcmp(directory_path, log_directory) != 0 ||
        !path_mode_is(directory_path, (mode_t)0700, true) ||
        !path_mode_is(save_path, (mode_t)0600, false) ||
        !path_mode_is(log_path, (mode_t)0600, false))
        goto cleanup;
    measured.checks |= PLEB_RELEASE_CHECK_WRITABLE;

    path_length = snprintf(
        orphan_path, sizeof orphan_path, "%s/%s",
        directory_path, orphan_name);
    if (path_length < 0 ||
        (size_t)path_length >= sizeof orphan_path)
        goto cleanup;
    orphan_fd = open(
        orphan_path,
        O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC | O_NOFOLLOW,
        0600);
    if (orphan_fd < 0 ||
        !write_all(orphan_fd, saved_bytes, 37u) ||
        close(orphan_fd) != 0)
        goto cleanup;
    orphan_fd = -1;
    orphan_created = true;
    game_init(&loaded);
    if (game_load_store(&recovery_store, &loaded) != KILIXSTATE_OK ||
        !state_bytes_equal(&saved, &loaded))
        goto cleanup;
    measured.checks |= PLEB_RELEASE_CHECK_RECOVERY;
    if (!pleb_runtime_log_write(
            &runtime_log, PLEB_RUNTIME_EVENT_RECOVERY,
            PLEB_RUNTIME_RESULT_OK, 1u))
        goto cleanup;
    measured.log_records++;

    if (!kilix_game_signals_install(&signals)) goto cleanup;
    signal_installed = true;
    if (raise(SIGTERM) != 0 ||
        !kilix_game_signals_requested(&signals) ||
        kilix_game_signals_number(&signals) != SIGTERM)
        goto cleanup;
    kilix_game_signals_restore(&signals);
    signal_installed = false;
    if (game_save_store(&recovery_store, &loaded) != KILIXSTATE_OK) goto cleanup;
    game_init(&saved);
    if (game_load_store(&recovery_store, &saved) != KILIXSTATE_OK ||
        !state_bytes_equal(&saved, &loaded))
        goto cleanup;
    measured.checks |= PLEB_RELEASE_CHECK_SIGNAL;
    if (!pleb_runtime_log_write(
            &runtime_log, PLEB_RUNTIME_EVENT_SIGNAL,
            PLEB_RUNTIME_RESULT_OK, (uint32_t)SIGTERM))
        goto cleanup;
    measured.log_records++;

    game_init(&soak);
    for (index = 1u; index < PLEB_PARTY_COUNT; ++index)
        if (!game_party_join(&soak, (int)index)) goto cleanup;
    roundtrip_stride =
        updates >= UINT32_C(216000) ?
        UINT32_C(54000) : updates / UINT32_C(4);
    if (roundtrip_stride == 0u) roundtrip_stride = 1u;
    durable_stride =
        updates >= UINT32_C(648000) ?
        UINT32_C(648000) : updates;
    for (index = 0u; index < updates; ++index) {
        game_mode before = soak.mode;
        game_autopilot(&soak);
        if (before != GAME_MODE_ENCOUNTER &&
            soak.mode == GAME_MODE_ENCOUNTER)
            measured.encounters++;
        if (soak.mode == GAME_MODE_ENCOUNTER)
            measured.battle_updates++;
        else if (soak.mode == GAME_MODE_WORLD)
            measured.world_updates++;
        game_update(&soak);
        if (!game_validate(&soak, error, error_size)) goto cleanup;
        if ((index + UINT32_C(1)) % roundtrip_stride == 0u ||
            index + UINT32_C(1) == updates) {
            if (!roundtrip_state(&soak)) goto cleanup;
            measured.save_roundtrips++;
        }
        if ((index + UINT32_C(1)) % durable_stride == 0u ||
            index + UINT32_C(1) == updates) {
            if (game_save_store(&recovery_store, &soak) !=
                    KILIXSTATE_OK)
                goto cleanup;
            game_init(&loaded);
            if (game_load_store(&recovery_store, &loaded) !=
                    KILIXSTATE_OK ||
                !state_bytes_equal(&soak, &loaded))
                goto cleanup;
            soak = loaded;
            measured.durable_saves++;
        }
    }
    measured.updates = updates;
    measured.simulated_seconds = updates / PLEB_RELEASE_UPDATE_HZ;
    if (measured.world_updates == 0u ||
        measured.world_updates + measured.battle_updates != updates)
        goto cleanup;
    measured.checks |= PLEB_RELEASE_CHECK_WORLD;
    if (measured.battle_updates == 0u || measured.encounters == 0u)
        goto cleanup;
    measured.checks |= PLEB_RELEASE_CHECK_BATTLE;
    if (measured.save_roundtrips < 4u ||
        measured.durable_saves == 0u)
        goto cleanup;
    measured.checks |= PLEB_RELEASE_CHECK_ROUNDTRIP;

    if (!pleb_runtime_log_write(
            &runtime_log, PLEB_RUNTIME_EVENT_STOP,
            PLEB_RUNTIME_RESULT_OK, updates))
        goto cleanup;
    measured.log_records++;
    if (kilixstate_load(
            &runtime_log.store, runtime_log.bytes,
            PLEB_RUNTIME_LOG_MAX_BYTES, &log_size) != KILIXSTATE_OK ||
        !runtime_log_validate(
            runtime_log.bytes, log_size, NULL, &log_count) ||
        log_count < measured.log_records ||
        !path_mode_is(log_path, (mode_t)0600, false))
        goto cleanup;
    measured.checks |= PLEB_RELEASE_CHECK_LOGGING;
    if (measured.checks != PLEB_RELEASE_CHECK_ALL) goto cleanup;
    measured.hash = release_report_hash(&soak, &measured);
    expected_hash =
        updates == PLEB_RELEASE_QUICK_UPDATES ?
        PLEB_RELEASE_QUICK_EXPECTED_CRC :
        updates == PLEB_RELEASE_FULL_UPDATES ?
        PLEB_RELEASE_FULL_EXPECTED_CRC : 0u;
    if (expected_hash != 0u && measured.hash != expected_hash) {
        if (error && error_size)
            (void)snprintf(
                error, error_size,
                "release readiness hash expected=%08" PRIx32
                " actual=%08" PRIx32,
                expected_hash, measured.hash);
        goto cleanup;
    }
    if (report) *report = measured;
    if (error && error_size) error[0] = '\0';
    ok = true;

cleanup:
    if (orphan_fd >= 0) (void)close(orphan_fd);
    if (orphan_created) (void)unlink(orphan_path);
    if (signal_installed) kilix_game_signals_restore(&signals);
    if (store_ready) kilixstate_store_close(&recovery_store);
    if (log_ready) pleb_runtime_log_close(&runtime_log);
    if (!ok && (!error || error_size == 0u || error[0] == '\0'))
        (void)release_fail(
            error, error_size, "release readiness check failed");
    return ok;
}
