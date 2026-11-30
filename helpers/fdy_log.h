/**
 * Faraday - one logged result, and the parser for the CSV that holds them.
 *
 * Pure: no furi, no storage, no FuriString, so it builds and unit-tests on the
 * host (see test/host_log_test.c). The results file lives on a card the user
 * can edit, and a tail read can start in the middle of a row, so nothing gets
 * rendered that this parser has not accepted whole.
 */
#pragma once

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/* One row of the log. */
typedef struct {
    uint16_t year;
    uint8_t month, day, hour, minute;
    bool is_nfc;
    uint32_t frequency;
    int16_t base_value, shield_value, atten;
    uint8_t floored;
    char grade[4];
} FdyLogged;

/**
 * Parse one CSV row into @p out.
 *
 * Returns false, leaving @p out untouched, unless the line holds every field,
 * parses cleanly, ends after the grade (bar a line ending), and every value is
 * in range. A row that parses is not automatically a row that makes sense: an
 * out-of-range value rendered unchallenged would appear on screen as a real
 * graded measurement, indistinguishable from one the app took itself.
 */
bool fdy_log_parse(const char* line, FdyLogged* out);

#ifdef __cplusplus
}
#endif
