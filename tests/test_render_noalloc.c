#include "game.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>

void *__real_malloc(size_t size);
void *__real_calloc(size_t count, size_t size);
void *__real_realloc(void *pointer, size_t size);
void __real_free(void *pointer);
void *__wrap_malloc(size_t size);
void *__wrap_calloc(size_t count, size_t size);
void *__wrap_realloc(void *pointer, size_t size);
void __wrap_free(void *pointer);

typedef struct allocation_counter {
    bool active;
    size_t operations;
} allocation_counter;

static allocation_counter counter;

void *__wrap_malloc(size_t size)
{
    if (counter.active) counter.operations++;
    return __real_malloc(size);
}

void *__wrap_calloc(size_t count, size_t size)
{
    if (counter.active) counter.operations++;
    return __real_calloc(count, size);
}

void *__wrap_realloc(void *pointer, size_t size)
{
    if (counter.active) counter.operations++;
    return __real_realloc(pointer, size);
}

void __wrap_free(void *pointer)
{
    if (counter.active) counter.operations++;
    __real_free(pointer);
}

static void allocation_watch(void *context, bool active)
{
    allocation_counter *allocation = context;
    allocation->active = active;
}

static size_t allocation_operations(void *context)
{
    const allocation_counter *allocation = context;
    return allocation->operations;
}

int main(void)
{
    pleb_render_allocation_probe probe = {
        &counter,
        allocation_watch,
        allocation_operations
    };
    pleb_render_performance_report report;
    char error[256];
    if (!game_render_performance_test(
            false, &probe, &report, error, sizeof error)) {
        (void)fprintf(
            stderr, "FAIL render-noalloc: %s operations=%zu frames=%d\n",
            error, counter.operations, report.frames);
        return EXIT_FAILURE;
    }
    if (counter.operations != 0u ||
        report.allocation_operations != 0u) {
        (void)fprintf(
            stderr,
            "FAIL render-noalloc: operations=%zu reported=%zu\n",
            counter.operations, report.allocation_operations);
        return EXIT_FAILURE;
    }
    (void)printf(
        "PASS render-noalloc frames=%d operations=%zu hash=%08x\n",
        report.frames, report.allocation_operations, report.hash);
    return EXIT_SUCCESS;
}
