/*
 * Host tests for the app's pure decisions.
 *
 * These are the rules that used to live inside HAL-bound files, where the only
 * way to check them was on a device with a fob in hand. Every one of them is a
 * comparison or an arithmetic step, so every one of them is pinned here:
 * the meter scale, the signal gate, the click pacing, and the band verdict.
 *
 *   make -C test
 */
#include "helpers/fdy_logic.h"

#include <stdio.h>

static int failures = 0;
static int checks = 0;

static void expect_int(long got, long want, const char* what) {
    checks++;
    if(got != want) {
        failures++;
        printf("  FAIL  %s: got %ld, want %ld\n", what, got, want);
    }
}

static void expect_bool(bool got, bool want, const char* what) {
    checks++;
    if(got != want) {
        failures++;
        printf("  FAIL  %s: got %d, want %d\n", what, (int)got, (int)want);
    }
}

int main(void) {
    printf("Faraday logic\n");

    printf("- meter scale\n");
    expect_int(fdy_normalize(FDY_RSSI_FLOOR_DBM), 0, "scale bottom is empty");
    expect_int(fdy_normalize(-101), 0, "below the floor is empty");
    expect_int(fdy_normalize(FDY_RSSI_CEIL_DBM), 100, "scale top is full");
    expect_int(fdy_normalize(-29), 100, "above the ceiling is full");
    expect_int(fdy_normalize(-65), 50, "mid scale is half");
    expect_int(fdy_normalize(-100), 0, "exactly the floor");
    expect_int(fdy_normalize(-30), 100, "exactly the ceiling");

    printf("- signal gate\n");
    expect_bool(fdy_signal_ok(-60, -85), true, "25 dB over the floor");
    expect_bool(fdy_signal_ok(-60, -80), true, "exactly 20 dB over");
    expect_bool(fdy_signal_ok(-60, -79), false, "19 dB over");
    expect_bool(fdy_signal_ok(-95, -115), true, "faint but clear of the floor");
    expect_bool(fdy_signal_ok(-95, -105), false, "faint and close to the floor");

    printf("- click pacing\n");
    /* Fastest at a strong leak, slowest at the gate, and never wraps: the
     * subtraction used to underflow from 39 dB and clamp to the SLOWEST rate,
     * so the clicks went quiet on the strongest leak. */
    expect_int(fdy_click_interval_ms(4), 420 - 44, "just over the gate");
    expect_int(fdy_click_interval_ms(0), 420, "at the gate");
    expect_int(fdy_click_interval_ms(31), 420 - 341, "still slowing down");
    expect_int(fdy_click_interval_ms(32), 70, "into the fast band");
    expect_int(fdy_click_interval_ms(39), 70, "past the theoretical wrap point");
    expect_int(fdy_click_interval_ms(100), 70, "very strong leak");

    printf("- band verdict\n");
    {
        /* One band far ahead and loud: found. */
        const int16_t clear[4] = {-95, -60, -92, -96};
        FdyBandVerdict v;
        fdy_band_verdict(clear, 4, &v);
        expect_bool(v.found, true, "a clear loud band is found");
        expect_int(v.winner, 1, "the loud band wins");
        expect_int(v.margin, 32, "margin is over the runner-up");
        expect_bool(v.weak, false, "not weak");

        /* A lead, but too faint to be a fob in the hand. */
        const int16_t faint[4] = {-95, -75, -88, -96};
        fdy_band_verdict(faint, 4, &v);
        expect_bool(v.found, false, "faint lead is not found");
        expect_bool(v.weak, true, "faint lead is called weak");

        /* Loudest, but only just ahead: ambient, not a fob. */
        const int16_t joint[4] = {-95, -60, -55, -96};
        fdy_band_verdict(joint, 4, &v);
        expect_bool(v.found, false, "a 5 dB lead is not enough");
        expect_bool(v.weak, false, "a 5 dB lead is not weak either");
        expect_int(v.winner, 2, "the loudest band is still named");

        /* Nothing anywhere. */
        const int16_t quiet[4] = {-99, -98, -99, -100};
        fdy_band_verdict(quiet, 4, &v);
        expect_bool(v.found, false, "silence is not found");
        expect_bool(v.weak, false, "silence is not weak");
    }

    printf("- band certainty shortcut\n");
    {
        const int16_t clear[4] = {-95, -60, -92, -96};
        const int16_t joint[4] = {-95, -60, -55, -96};
        expect_bool(fdy_band_certain(clear, 4), true, "clear band is certain");
        expect_bool(fdy_band_certain(joint, 4), false, "joint bands are not");
    }

    printf("- a single band\n");
    {
        const int16_t one[1] = {-60};
        FdyBandVerdict v;
        fdy_band_verdict(one, 1, &v);
        expect_int(v.winner, 0, "only band wins");
        expect_bool(v.found, true, "loud single band is found");
    }

    if(failures) {
        printf("%d of %d checks FAILED\n", failures, checks);
        return 1;
    }
    printf("%d checks, 0 failures\nOK\n", checks);
    return 0;
}
