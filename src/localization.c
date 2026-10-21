#include "localization.h"

#include "kilix_state.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct pleb_localization_entry {
    const char *id;
    const char *text;
    const char *domain;
    int columns;
    int lines;
} pleb_localization_entry;

#include "generated_localization.h"

#define LOCALIZATION_DOMAIN_FORMAT UINT32_C(1)
#define LOCALIZATION_DOMAIN_CONTENT UINT32_C(2)
#define LOCALIZATION_DOMAIN_DIALOGUE UINT32_C(4)
#define LOCALIZATION_DOMAIN_ACCESSIBILITY UINT32_C(8)
#define LOCALIZATION_DOMAIN_RUNTIME UINT32_C(16)
#define LOCALIZATION_DOMAIN_ALL UINT32_C(31)

#define LOCALIZATION_FORMAT_TEXT UINT32_C(1)
#define LOCALIZATION_FORMAT_INTEGER UINT32_C(2)
#define LOCALIZATION_FORMAT_PLURAL_ONE UINT32_C(4)
#define LOCALIZATION_FORMAT_PLURAL_OTHER UINT32_C(8)
#define LOCALIZATION_FORMAT_MISSING UINT32_C(16)
#define LOCALIZATION_FORMAT_TYPE UINT32_C(32)
#define LOCALIZATION_FORMAT_BOUNDS UINT32_C(64)
#define LOCALIZATION_FORMAT_ALL UINT32_C(127)

#define LOCALIZATION_GLYPH_SOURCE UINT32_C(1)
#define LOCALIZATION_GLYPH_PSEUDO UINT32_C(2)
#define LOCALIZATION_GLYPH_REJECTION UINT32_C(4)
#define LOCALIZATION_GLYPH_ALL UINT32_C(7)

#define LOCALIZATION_LAYOUT_LABEL UINT32_C(1)
#define LOCALIZATION_LAYOUT_PROSE UINT32_C(2)
#define LOCALIZATION_LAYOUT_DIALOGUE UINT32_C(4)
#define LOCALIZATION_LAYOUT_ACCESSIBILITY UINT32_C(8)
#define LOCALIZATION_LAYOUT_RUNTIME UINT32_C(16)
#define LOCALIZATION_LAYOUT_ALL UINT32_C(31)

static pleb_locale_mode ACTIVE_LOCALE = PLEB_LOCALE_EN_US;
static pleb_localization_layout_audit *ACTIVE_AUDIT;

static bool append_bytes(
    char *output, size_t output_size, size_t *used,
    const char *value, size_t value_size)
{
    if (!output || output_size == 0u || !used || !value ||
        value_size > output_size - 1u ||
        *used > output_size - 1u - value_size)
        return false;
    (void)memcpy(output + *used, value, value_size);
    *used += value_size;
    output[*used] = '\0';
    return true;
}

static bool append_c_string(
    char *output, size_t output_size, size_t *used,
    const char *value)
{
    return value &&
           append_bytes(
               output, output_size, used, value, strlen(value));
}

static bool pseudolocalize(
    const char *source, char *output, size_t output_size)
{
    size_t used = 0u;
    size_t index;
    if (!source || !output || output_size == 0u)
        return false;
    output[0] = '\0';
    if (!append_bytes(output, output_size, &used, "[!! ", 4u))
        return false;
    for (index = 0u; source[index] != '\0'; ++index) {
        char character = source[index];
        if (!append_bytes(
                output, output_size, &used, &character, 1u))
            return false;
        if (strchr("aeiouAEIOU", character) != NULL &&
            !append_bytes(
                output, output_size, &used, &character, 1u))
            return false;
    }
    return append_bytes(output, output_size, &used, " !!]", 4u);
}

void pleb_localization_set_mode(pleb_locale_mode mode)
{
    ACTIVE_LOCALE =
        (unsigned int)mode <
            (unsigned int)PLEB_LOCALE_MODE_COUNT ?
        mode : PLEB_LOCALE_EN_US;
}

pleb_locale_mode pleb_localization_mode(void)
{
    return ACTIVE_LOCALE;
}

bool pleb_localization_configure_from_environment(void)
{
    const char *value = getenv("PLEB_BOUND_LOCALE");
    if (!value || value[0] == '\0' ||
        strcmp(value, "en-US") == 0) {
        pleb_localization_set_mode(PLEB_LOCALE_EN_US);
        return true;
    }
    if (strcmp(value, "qps-ploc") == 0) {
        pleb_localization_set_mode(PLEB_LOCALE_PSEUDO);
        return true;
    }
    pleb_localization_set_mode(PLEB_LOCALE_EN_US);
    return false;
}

const char *pleb_localization_visible(
    const char *source, char *buffer, size_t buffer_size,
    bool *complete)
{
    bool result = true;
    if (complete) *complete = true;
    if (!source) source = "";
    if (ACTIVE_LOCALE == PLEB_LOCALE_EN_US)
        return source;
    result = pseudolocalize(source, buffer, buffer_size);
    if (complete) *complete = result;
    return result ? buffer : source;
}

const char *pleb_localization_lookup(const char *text_id)
{
    size_t left = 0u;
    size_t right = PLEB_LOCALIZATION_ENTRY_COUNT;
    if (!text_id) return NULL;
    while (left < right) {
        size_t middle = left + (right - left) / 2u;
        int comparison = strcmp(
            text_id, PLEB_LOCALIZATION_ENTRIES[middle].id);
        if (comparison == 0)
            return PLEB_LOCALIZATION_ENTRIES[middle].text;
        if (comparison < 0)
            right = middle;
        else
            left = middle + 1u;
    }
    return NULL;
}

static const pleb_text_value *find_value(
    const pleb_text_value *values, size_t value_count,
    const char *name, size_t name_size)
{
    size_t index;
    if (!values || !name) return NULL;
    for (index = 0u; index < value_count; ++index)
        if (values[index].name &&
            strlen(values[index].name) == name_size &&
            strncmp(values[index].name, name, name_size) == 0)
            return &values[index];
    return NULL;
}

static bool append_value(
    char *output, size_t output_size, size_t *used,
    const pleb_text_value *value)
{
    char number[32];
    int written;
    if (!value) return false;
    if (value->kind == PLEB_TEXT_VALUE_TEXT)
        return append_c_string(
            output, output_size, used,
            value->text ? value->text : "");
    if (value->kind != PLEB_TEXT_VALUE_INTEGER)
        return false;
    written = snprintf(
        number, sizeof number, "%lld",
        (long long)value->integer);
    return written >= 0 && (size_t)written < sizeof number &&
           append_bytes(
               output, output_size, used,
               number, (size_t)written);
}

static bool append_plural(
    char *output, size_t output_size, size_t *used,
    const char *token, size_t token_size,
    const pleb_text_value *values, size_t value_count)
{
    const char *first = memchr(token, '|', token_size);
    const char *second;
    const char *one;
    const char *other;
    const pleb_text_value *value;
    size_t name_size;
    size_t one_size;
    size_t other_size;
    if (!first) return false;
    second = memchr(
        first + 1, '|',
        token_size - (size_t)(first + 1 - token));
    if (!second) return false;
    name_size = (size_t)(first - token);
    value = find_value(values, value_count, token, name_size);
    if (!value || value->kind != PLEB_TEXT_VALUE_INTEGER)
        return false;
    if ((size_t)(second - first - 1) <= 4u ||
        strncmp(first + 1, "one:", 4u) != 0 ||
        token_size - (size_t)(second + 1 - token) <= 6u ||
        strncmp(second + 1, "other:", 6u) != 0)
        return false;
    one = first + 5;
    one_size = (size_t)(second - one);
    other = second + 7;
    other_size = token_size - (size_t)(other - token);
    return value->integer == 1 ?
        append_bytes(output, output_size, used, one, one_size) :
        append_bytes(output, output_size, used, other, other_size);
}

bool pleb_localization_format_source(
    const char *text_id,
    const pleb_text_value *values, size_t value_count,
    char *output, size_t output_size)
{
    const char *format = pleb_localization_lookup(text_id);
    size_t used = 0u;
    size_t cursor = 0u;
    if (!format || !output || output_size == 0u ||
        (value_count > 0u && !values))
        return false;
    output[0] = '\0';
    while (format[cursor] != '\0') {
        const char *close;
        const char *plural;
        size_t token_size;
        const pleb_text_value *value;
        if (format[cursor] == '}')
            return false;
        if (format[cursor] != '{') {
            if (!append_bytes(
                    output, output_size, &used,
                    &format[cursor], 1u))
                return false;
            cursor++;
            continue;
        }
        close = strchr(format + cursor + 1u, '}');
        if (!close) return false;
        token_size =
            (size_t)(close - (format + cursor + 1u));
        plural = memchr(
            format + cursor + 1u, '|', token_size);
        if (plural) {
            if (!append_plural(
                    output, output_size, &used,
                    format + cursor + 1u, token_size,
                    values, value_count))
                return false;
        } else {
            value = find_value(
                values, value_count,
                format + cursor + 1u, token_size);
            if (!append_value(
                    output, output_size, &used, value))
                return false;
        }
        cursor = (size_t)(close - format) + 1u;
    }
    return true;
}

bool pleb_localization_format(
    const char *text_id,
    const pleb_text_value *values, size_t value_count,
    char *output, size_t output_size)
{
    char source[PLEB_LOCALIZATION_VISIBLE_BYTES];
    if (!pleb_localization_format_source(
            text_id, values, value_count,
            source, sizeof source))
        return false;
    if (ACTIVE_LOCALE == PLEB_LOCALE_PSEUDO)
        return pseudolocalize(source, output, output_size);
    if (strlen(source) >= output_size)
        return false;
    (void)snprintf(output, output_size, "%s", source);
    return true;
}

bool pleb_localization_glyphs_supported(const char *text)
{
    size_t index;
    if (!text) return false;
    for (index = 0u; text[index] != '\0'; ++index) {
        unsigned char value = (unsigned char)text[index];
        if (value < 32u || value > 126u)
            return false;
    }
    return true;
}

static bool push_wrapped_character(
    pleb_text_block *block, size_t columns,
    char value)
{
    size_t *line_count;
    size_t line;
    size_t used;
    if (!block || columns == 0u ||
        columns >= PLEB_LOCALIZATION_LINE_BYTES)
        return false;
    line_count = &block->line_count;
    if (*line_count == 0u) *line_count = 1u;
    line = *line_count - 1u;
    used = strlen(block->lines[line]);
    if (used >= columns) {
        if (*line_count >= PLEB_LOCALIZATION_MAX_LINES)
            return false;
        line = (*line_count)++;
        used = 0u;
    }
    block->lines[line][used] = value;
    block->lines[line][used + 1u] = '\0';
    return true;
}

static bool push_wrapped_word(
    pleb_text_block *block, size_t columns,
    const char *word, size_t word_size)
{
    size_t line;
    size_t used;
    size_t offset = 0u;
    if (!block || !word || word_size == 0u)
        return false;
    if (block->line_count == 0u)
        block->line_count = 1u;
    line = block->line_count - 1u;
    used = strlen(block->lines[line]);
    if (used > 0u && used + 1u + word_size <= columns) {
        if (!push_wrapped_character(block, columns, ' '))
            return false;
    } else if (used > 0u) {
        if (block->line_count >= PLEB_LOCALIZATION_MAX_LINES)
            return false;
        block->line_count++;
    }
    while (offset < word_size) {
        line = block->line_count - 1u;
        used = strlen(block->lines[line]);
        if (used >= columns) {
            if (block->line_count >= PLEB_LOCALIZATION_MAX_LINES)
                return false;
            block->line_count++;
            continue;
        }
        if (!push_wrapped_character(
                block, columns, word[offset]))
            return false;
        offset++;
    }
    return true;
}

bool pleb_localization_wrap_visible(
    const char *visible, size_t columns,
    pleb_text_block *block)
{
    size_t cursor = 0u;
    if (!visible || !block || columns == 0u ||
        columns >= PLEB_LOCALIZATION_LINE_BYTES)
        return false;
    (void)memset(block, 0, sizeof *block);
    while (visible[cursor] != '\0') {
        size_t start;
        while (visible[cursor] != '\0' &&
               isspace((unsigned char)visible[cursor]))
            cursor++;
        if (visible[cursor] == '\0') break;
        start = cursor;
        while (visible[cursor] != '\0' &&
               !isspace((unsigned char)visible[cursor]))
            cursor++;
        if (!push_wrapped_word(
                block, columns, visible + start, cursor - start))
            return false;
    }
    if (block->line_count == 0u)
        block->line_count = 1u;
    return true;
}

bool pleb_localization_wrap(
    const char *source, size_t columns,
    pleb_text_block *block)
{
    char visible[PLEB_LOCALIZATION_VISIBLE_BYTES];
    const char *text;
    bool complete;
    if (!source || !block)
        return false;
    text = pleb_localization_visible(
        source, visible, sizeof visible, &complete);
    return complete &&
           pleb_localization_wrap_visible(text, columns, block);
}

void pleb_localization_audit_begin(
    pleb_localization_layout_audit *audit)
{
    ACTIVE_AUDIT = audit;
    if (audit) {
        (void)memset(audit, 0, sizeof *audit);
        audit->hash = UINT32_C(2166136261);
    }
}

void pleb_localization_audit_text(
    int canvas_width, int canvas_height,
    int x, int y, const char *text, int scale,
    bool reduced_title)
{
    pleb_localization_audit_text_metrics(
        canvas_width, canvas_height, x, y, text, scale,
        reduced_title, 8, 16);
}

void pleb_localization_audit_text_metrics(
    int canvas_width, int canvas_height,
    int x, int y, const char *text, int scale,
    bool reduced_title, float advance, float glyph_height)
{
    uint32_t values[5];
    if (!ACTIVE_AUDIT || !text)
        return;
    if (scale < 1) scale = 1;
    ACTIVE_AUDIT->draws++;
    if (reduced_title)
        ACTIVE_AUDIT->reduced_titles++;
    if (x < 0 || y < 0 ||
        x > canvas_width || y > canvas_height ||
        (double)scale + (double)strlen(text) * (double)advance * scale >
            (double)(canvas_width - x) ||
        ((double)glyph_height + 1.0) * scale > canvas_height - y) {
        if (ACTIVE_AUDIT->clipped == 0) {
            ACTIVE_AUDIT->clipped_x = x;
            ACTIVE_AUDIT->clipped_y = y;
            ACTIVE_AUDIT->clipped_scale = scale;
            (void)snprintf(
                ACTIVE_AUDIT->clipped_text,
                sizeof ACTIVE_AUDIT->clipped_text,
                "%.95s", text);
        }
        ACTIVE_AUDIT->clipped++;
    }
    values[0] = (uint32_t)x;
    values[1] = (uint32_t)y;
    values[2] = (uint32_t)scale;
    values[3] = (uint32_t)strlen(text);
    values[4] = kilixstate_crc32(text, strlen(text));
    ACTIVE_AUDIT->hash ^=
        kilixstate_crc32(values, sizeof values);
    ACTIVE_AUDIT->hash *= UINT32_C(16777619);
}

void pleb_localization_audit_end(void)
{
    ACTIVE_AUDIT = NULL;
}

static bool localization_fail(
    char *error, size_t error_size, const char *message)
{
    if (error && error_size > 0u)
        (void)snprintf(error, error_size, "%s", message);
    return false;
}

static uint32_t domain_mask(const char *domain)
{
    if (strcmp(domain, "format") == 0)
        return LOCALIZATION_DOMAIN_FORMAT;
    if (strcmp(domain, "content") == 0)
        return LOCALIZATION_DOMAIN_CONTENT;
    if (strcmp(domain, "dialogue") == 0)
        return LOCALIZATION_DOMAIN_DIALOGUE;
    if (strcmp(domain, "accessibility") == 0)
        return LOCALIZATION_DOMAIN_ACCESSIBILITY;
    if (strcmp(domain, "runtime") == 0)
        return LOCALIZATION_DOMAIN_RUNTIME;
    return UINT32_C(0);
}

static uint32_t layout_mask(const char *domain)
{
    if (strcmp(domain, "dialogue") == 0)
        return LOCALIZATION_LAYOUT_DIALOGUE;
    if (strcmp(domain, "accessibility") == 0)
        return LOCALIZATION_LAYOUT_ACCESSIBILITY;
    if (strcmp(domain, "runtime") == 0)
        return LOCALIZATION_LAYOUT_RUNTIME;
    if (strcmp(domain, "content") == 0)
        return LOCALIZATION_LAYOUT_PROSE |
               LOCALIZATION_LAYOUT_LABEL;
    return UINT32_C(0);
}

static bool replay_formats(
    pleb_localization_replay_report *report)
{
    static const pleb_text_value transform_one[] = {
        {"count", PLEB_TEXT_VALUE_INTEGER, 1, NULL},
        {"description", PLEB_TEXT_VALUE_TEXT, 0, "warm parcel"}
    };
    static const pleb_text_value transform_many[] = {
        {"count", PLEB_TEXT_VALUE_INTEGER, 7, NULL},
        {"description", PLEB_TEXT_VALUE_TEXT, 0, "warm parcels"}
    };
    static const pleb_text_value wrong_type[] = {
        {"count", PLEB_TEXT_VALUE_TEXT, 0, "one"},
        {"description", PLEB_TEXT_VALUE_TEXT, 0, "parcel"}
    };
    char output[PLEB_LOCALIZATION_VISIBLE_BYTES];
    char small[8];
    pleb_locale_mode prior_mode = pleb_localization_mode();
    pleb_localization_set_mode(PLEB_LOCALE_EN_US);
    if (!pleb_localization_format(
            "format.inventory.transform-steps",
            transform_one, 2u, output, sizeof output) ||
        strstr(output, "1 STEP") == NULL) {
        pleb_localization_set_mode(prior_mode);
        return false;
    }
    report->format_mask |=
        LOCALIZATION_FORMAT_INTEGER |
        LOCALIZATION_FORMAT_TEXT |
        LOCALIZATION_FORMAT_PLURAL_ONE;
    report->format_samples++;
    if (!pleb_localization_format(
            "format.inventory.transform-steps",
            transform_many, 2u, output, sizeof output) ||
        strstr(output, "7 STEPS") == NULL) {
        pleb_localization_set_mode(prior_mode);
        return false;
    }
    report->format_mask |= LOCALIZATION_FORMAT_PLURAL_OTHER;
    report->format_samples++;
    if (pleb_localization_format(
            "format.inventory.transform-steps",
            transform_one, 1u, output, sizeof output)) {
        pleb_localization_set_mode(prior_mode);
        return false;
    }
    report->format_mask |= LOCALIZATION_FORMAT_MISSING;
    report->format_samples++;
    if (pleb_localization_format(
            "format.inventory.transform-steps",
            wrong_type, 2u, output, sizeof output)) {
        pleb_localization_set_mode(prior_mode);
        return false;
    }
    report->format_mask |= LOCALIZATION_FORMAT_TYPE;
    report->format_samples++;
    if (pleb_localization_format(
            "format.inventory.transform-steps",
            transform_many, 2u, small, sizeof small)) {
        pleb_localization_set_mode(prior_mode);
        return false;
    }
    report->format_mask |= LOCALIZATION_FORMAT_BOUNDS;
    report->format_samples++;
    pleb_localization_set_mode(PLEB_LOCALE_PSEUDO);
    if (!pleb_localization_format(
            "format.inventory.transform-steps",
            transform_many, 2u, output, sizeof output) ||
        strncmp(output, "[!! ", 4u) != 0) {
        pleb_localization_set_mode(prior_mode);
        return false;
    }
    report->format_samples++;
    pleb_localization_set_mode(prior_mode);
    return true;
}

static void hash_catalog_bytes(
    uint32_t *hash, const void *bytes, size_t size)
{
    if (!hash || !bytes) return;
    *hash ^= kilixstate_crc32(bytes, size);
    *hash *= UINT32_C(16777619);
}

static uint32_t compiled_catalog_crc(void)
{
    uint32_t hash = UINT32_C(2166136261);
    size_t index;
    for (index = 0u;
         index < PLEB_LOCALIZATION_ENTRY_COUNT; ++index) {
        const pleb_localization_entry *entry =
            &PLEB_LOCALIZATION_ENTRIES[index];
        int dimensions[2] = {entry->columns, entry->lines};
        hash_catalog_bytes(&hash, entry->id, strlen(entry->id));
        hash_catalog_bytes(&hash, entry->text, strlen(entry->text));
        hash_catalog_bytes(
            &hash, entry->domain, strlen(entry->domain));
        hash_catalog_bytes(&hash, dimensions, sizeof dimensions);
    }
    return hash;
}

bool pleb_localization_catalog_replay_test(
    pleb_localization_replay_report *report,
    char *error, size_t error_size)
{
    char pseudo[PLEB_LOCALIZATION_VISIBLE_BYTES];
    uint32_t hash = UINT32_C(2166136261);
    size_t index;
    pleb_locale_mode prior_mode;
    if (!report || !error || error_size == 0u)
        return false;
    (void)memset(report, 0, sizeof *report);
    error[0] = '\0';
    prior_mode = pleb_localization_mode();
    pleb_localization_set_mode(PLEB_LOCALE_PSEUDO);
    for (index = 0u;
         index < PLEB_LOCALIZATION_ENTRY_COUNT; ++index) {
        const pleb_localization_entry *entry =
            &PLEB_LOCALIZATION_ENTRIES[index];
        pleb_text_block block;
        bool complete;
        const char *visible;
        uint32_t entry_domain = domain_mask(entry->domain);
        if (index > 0u &&
            strcmp(
                PLEB_LOCALIZATION_ENTRIES[index - 1u].id,
                entry->id) >= 0) {
            pleb_localization_set_mode(prior_mode);
            return localization_fail(
                error, error_size,
                "stable text ids are not strictly ordered");
        }
        if (entry_domain == UINT32_C(0) ||
            !pleb_localization_glyphs_supported(entry->text) ||
            !pleb_localization_lookup(entry->id) ||
            strcmp(
                pleb_localization_lookup(entry->id),
                entry->text) != 0) {
            pleb_localization_set_mode(prior_mode);
            return localization_fail(
                error, error_size,
                "catalog entry identity or source glyphs are invalid");
        }
        report->domain_mask |= entry_domain;
        report->glyph_mask |= LOCALIZATION_GLYPH_SOURCE;
        report->glyph_samples += (int)strlen(entry->text);
        visible = pleb_localization_visible(
            entry->text, pseudo, sizeof pseudo, &complete);
        if (!complete ||
            !pleb_localization_glyphs_supported(visible)) {
            pleb_localization_set_mode(prior_mode);
            return localization_fail(
                error, error_size,
                "pseudolocale expansion or glyph coverage failed");
        }
        report->glyph_mask |= LOCALIZATION_GLYPH_PSEUDO;
        report->pseudo_strings++;
        report->glyph_samples += (int)strlen(visible);
        if (!pleb_localization_wrap(
                entry->text, (size_t)entry->columns, &block) ||
            block.line_count > (size_t)entry->lines) {
            pleb_localization_set_mode(prior_mode);
            return localization_fail(
                error, error_size,
                "pseudolocale layout contract overflowed");
        }
        report->layout_mask |= layout_mask(entry->domain);
        report->layout_entries++;
        hash ^= kilixstate_crc32(entry->id, strlen(entry->id));
        hash *= UINT32_C(16777619);
        hash ^= kilixstate_crc32(visible, strlen(visible));
        hash *= UINT32_C(16777619);
        hash ^= (uint32_t)block.line_count;
        hash *= UINT32_C(16777619);
        if (entry_domain == LOCALIZATION_DOMAIN_FORMAT)
            report->formats++;
        else
            report->strings++;
    }
    if (pleb_localization_glyphs_supported("bad\x1ftext")) {
        pleb_localization_set_mode(prior_mode);
        return localization_fail(
            error, error_size,
            "unsupported control glyph was accepted");
    }
    report->glyph_mask |= LOCALIZATION_GLYPH_REJECTION;
    if (!replay_formats(report)) {
        pleb_localization_set_mode(prior_mode);
        return localization_fail(
            error, error_size,
            "variable or plural formatting replay failed");
    }
    report->catalog_crc = compiled_catalog_crc();
    report->hash = hash;
    pleb_localization_set_mode(prior_mode);
    if (report->domain_mask != LOCALIZATION_DOMAIN_ALL ||
        report->format_mask != LOCALIZATION_FORMAT_ALL ||
        report->glyph_mask != LOCALIZATION_GLYPH_ALL ||
        report->layout_mask != LOCALIZATION_LAYOUT_ALL)
        return localization_fail(
            error, error_size,
            "localization replay coverage is incomplete");
    if (PLEB_LOCALIZATION_EXPECTED_CATALOG_CRC != UINT32_C(0) &&
        report->catalog_crc !=
            PLEB_LOCALIZATION_EXPECTED_CATALOG_CRC)
        return localization_fail(
            error, error_size,
            "compiled localization catalog changed");
    return true;
}
