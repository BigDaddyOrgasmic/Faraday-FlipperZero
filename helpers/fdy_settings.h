/**
 * Faraday - the settings record on disk.
 *
 * Pure: no furi, no storage, so it builds and unit-tests on the host (see
 * test/host_settings_test.c). The record is a fixed four bytes, not the live
 * struct: saved_struct validates the stored size, so persisting sizeof(struct)
 * means the next field added silently drops every existing file to defaults.
 * A fixed length plus a per-field decode that clamps survives that, and the
 * decoder only writes the caller's struct on a clean parse.
 */
#pragma once

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/** User settings. */
typedef struct {
    uint8_t band_index; // index into fdy_bands
    bool sound;
    bool led;
} FaradaySettings;

/** Current record: band, sound, led, reserved. Reserved stays 0. */
#define FDY_SETTINGS_RECORD_LEN 4u

/** Version 1 wrote the live struct, which was exactly these three bytes. */
#define FDY_SETTINGS_RECORD_V1_LEN 3u

/** Serialise @p s into a record buffer of FDY_SETTINGS_RECORD_LEN. */
void fdy_settings_encode(const FaradaySettings* s, uint8_t* raw);

/**
 * Decode a record into @p out, clamped to @p band_count bands.
 *
 * Returns false for a record shorter than the v1 length or a null argument,
 * leaving @p out untouched so the caller keeps its defaults. A band index past
 * the end of the table becomes the 433.92 default; flags are normalised to 0/1
 * because reading a _Bool that holds 2 is undefined.
 */
bool fdy_settings_decode(const uint8_t* raw, size_t len, FaradaySettings* out, uint8_t band_count);

#ifdef __cplusplus
}
#endif
