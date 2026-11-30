/**
 * Faraday - the rules that decide what the numbers mean.
 *
 * Pure: no furi, no HAL, no GUI. Thresholds and arithmetic only, so the host
 * tests in test/host_logic_test.c can pin them without a device and a fob.
 *
 * Everything here was already a comparison buried in a HAL-bound file; moving
 * it changes no behaviour and lets CI hold the rules still.
 */
#pragma once

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Meter scale, in dBm. -100 reads empty (bare noise floor), -30 pegs it - the
 * span a fob's carrier sweeps from "sealed in a good pouch" to "pressed against
 * the antenna".
 *
 * FDY_RSSI_FLOOR_DBM is also the "nothing heard yet" seed for a per-band peak.
 * It is a DISPLAY bound, not a measurement: never seed a noise-floor tracker
 * from it (see fdy_subghz.c). */
#define FDY_RSSI_FLOOR_DBM (-100)
#define FDY_RSSI_CEIL_DBM (-30)

/* Depth of the trace ring both views render. Defined once: it was copied into
 * four headers under #ifndef guards, which is four places to edit one number. */
#define FDY_HISTORY_LEN 64

/** Map an RSSI in dBm onto the 0..100 meter scale. */
uint8_t fdy_normalize(int16_t rssi_dbm);

/* A capture only counts if the carrier rose this far out of the tracked noise
 * floor. MEASURED: bare ambient on a quiet 433.92 channel peaks 13 to 14 dB
 * over the floor within 90 s, while a fob at arm's length sits 30 to 60 dB
 * over it. 20 separates the two. */
#define FDY_SIGNAL_MARGIN_DB 20

/** Did the peak carry clear of the floor? */
bool fdy_signal_ok(int16_t peak_dbm, int16_t floor_dbm);

/* Leak-hunt click pacing, in dB over the floor. */
#define FDY_CLICK_SLOW_MS 420
#define FDY_CLICK_FAST_MS 70
#define FDY_CLICK_PER_DB 11

/** Milliseconds between geiger clicks; fastest on a strong leak. */
uint32_t fdy_click_interval_ms(int16_t margin_db);

/* Band scan verdict. A band is only called when it is BOTH loud in absolute
 * terms AND clearly ahead of the runner-up; either alone misfires. Ambient 315
 * MHz traffic reads 14 dB over the other bands, and a real fob at -60 leads a
 * noisy neighbour by only 18.
 *
 * Saying "no fob heard" is always available; naming the wrong band is not
 * recoverable, because every later measurement is then taken against noise. */
#define FDY_BAND_MIN_DBM (-70)
#define FDY_BAND_LEAD_DB 10

/* Stop early on a band that is already beyond argument. Only the awkward cases
 * pay for the extra passes. */
#define FDY_BAND_SURE_DBM (-60)
#define FDY_BAND_SURE_LEAD_DB 20

typedef struct {
    uint8_t winner; // loudest band, named even on a miss
    int16_t margin; // winner's lead over the strongest other band
    bool found; // loud enough and clear enough to adopt
    bool weak; // led its neighbours but too faint: "hold it closer"
} FdyBandVerdict;

/** Decide the scan. @p peaks holds @p count readings, one per band. */
void fdy_band_verdict(const int16_t* peaks, uint8_t count, FdyBandVerdict* out);

/** Already beyond argument: loud and far ahead. */
bool fdy_band_certain(const int16_t* peaks, uint8_t count);

#ifdef __cplusplus
}
#endif
