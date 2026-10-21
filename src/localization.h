#ifndef PLEB_BOUND_LOCALIZATION_H
#define PLEB_BOUND_LOCALIZATION_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define PLEB_LOCALIZATION_VISIBLE_BYTES 512
#define PLEB_LOCALIZATION_LINE_BYTES 96
#define PLEB_LOCALIZATION_MAX_LINES 16

#define PLEB_LOCALIZATION_EXPECTED_CATALOG_CRC UINT32_C(0x52a3ab7f)
#define PLEB_LOCALIZATION_EXPECTED_REPLAY_CRC UINT32_C(0x284285cb)

typedef enum pleb_locale_mode {
    PLEB_LOCALE_EN_US = 0,
    PLEB_LOCALE_PSEUDO,
    PLEB_LOCALE_MODE_COUNT
} pleb_locale_mode;

typedef enum pleb_text_value_kind {
    PLEB_TEXT_VALUE_INTEGER = 0,
    PLEB_TEXT_VALUE_TEXT,
    PLEB_TEXT_VALUE_KIND_COUNT
} pleb_text_value_kind;

typedef struct pleb_text_value {
    const char *name;
    pleb_text_value_kind kind;
    int64_t integer;
    const char *text;
} pleb_text_value;

typedef struct pleb_text_block {
    char lines[PLEB_LOCALIZATION_MAX_LINES][PLEB_LOCALIZATION_LINE_BYTES];
    size_t line_count;
} pleb_text_block;

typedef struct pleb_localization_layout_audit {
    int draws;
    int clipped;
    int reduced_titles;
    int clipped_x;
    int clipped_y;
    int clipped_scale;
    char clipped_text[96];
    uint32_t hash;
} pleb_localization_layout_audit;

typedef struct pleb_localization_replay_report {
    uint32_t domain_mask;
    uint32_t format_mask;
    uint32_t glyph_mask;
    uint32_t layout_mask;
    uint32_t screen_mask;
    uint32_t scale_mask;
    uint32_t size_mask;
    uint32_t catalog_crc;
    uint32_t hash;
    int strings;
    int formats;
    int pseudo_strings;
    int layout_entries;
    int format_samples;
    int glyph_samples;
    int frames;
    int draws;
    int clipped;
} pleb_localization_replay_report;

void pleb_localization_set_mode(pleb_locale_mode mode);
pleb_locale_mode pleb_localization_mode(void);
bool pleb_localization_configure_from_environment(void);

const char *pleb_localization_visible(
    const char *source, char *buffer, size_t buffer_size,
    bool *complete);
const char *pleb_localization_lookup(const char *text_id);
bool pleb_localization_format(
    const char *text_id,
    const pleb_text_value *values, size_t value_count,
    char *output, size_t output_size);
bool pleb_localization_format_source(
    const char *text_id,
    const pleb_text_value *values, size_t value_count,
    char *output, size_t output_size);
bool pleb_localization_wrap(
    const char *source, size_t columns,
    pleb_text_block *block);
bool pleb_localization_wrap_visible(
    const char *visible, size_t columns,
    pleb_text_block *block);
bool pleb_localization_glyphs_supported(const char *text);

void pleb_localization_audit_begin(
    pleb_localization_layout_audit *audit);
void pleb_localization_audit_text(
    int canvas_width, int canvas_height,
    int x, int y, const char *text, int scale,
    bool reduced_title);
void pleb_localization_audit_text_metrics(
    int canvas_width, int canvas_height,
    int x, int y, const char *text, int scale,
    bool reduced_title, float advance, float glyph_height);
void pleb_localization_audit_end(void);

bool pleb_localization_replay_test(
    pleb_localization_replay_report *report,
    char *error, size_t error_size);
bool pleb_localization_catalog_replay_test(
    pleb_localization_replay_report *report,
    char *error, size_t error_size);

#endif
