/*
 * Host tests for the settings record.
 *
 * saved_struct checks the magic, the version and the size, never the bytes, and
 * the file it reads lives on a card the user can edit. Every field therefore
 * has to be normalised after a load, and the record has to stay readable across
 * the next field being added - which is what the fixed length is for.
 *
 *   make -C test
 */
#include "helpers/fdy_settings.h"

#include <stdio.h>
#include <string.h>

static int failures = 0;
static int checks = 0;

static void expect(int got, int want, const char* what) {
    checks++;
    if(got != want) {
        failures++;
        printf("  FAIL  %s: got %d, want %d\n", what, got, want);
    }
}

int main(void) {
    printf("Faraday settings record\n");

    printf("- round trip\n");
    {
        FaradaySettings in = {.band_index = 2, .sound = false, .led = true};
        uint8_t raw[FDY_SETTINGS_RECORD_LEN];
        FaradaySettings out;
        memset(&out, 0, sizeof(out));
        fdy_settings_encode(&in, raw);
        expect(raw[0], 2, "encoded band");
        expect(raw[1], 0, "encoded sound");
        expect(raw[2], 1, "encoded led");
        expect(raw[3], 0, "encoded reserved byte");
        expect(fdy_settings_decode(raw, sizeof(raw), &out, 4), 1, "decode ok");
        expect(out.band_index, 2, "decoded band");
        expect(out.sound, 0, "decoded sound");
        expect(out.led, 1, "decoded led");
    }

    printf("- version 1 records still load\n");
    {
        /* v1 was the live struct: band, sound, led, no reserved byte. */
        const uint8_t v1[FDY_SETTINGS_RECORD_V1_LEN] = {3, 1, 0};
        FaradaySettings out;
        memset(&out, 0, sizeof(out));
        expect(fdy_settings_decode(v1, sizeof(v1), &out, 4), 1, "v1 decode ok");
        expect(out.band_index, 3, "v1 band");
        expect(out.sound, 1, "v1 sound");
        expect(out.led, 0, "v1 led");
    }

    printf("- a band that no longer exists\n");
    {
        const uint8_t raw[FDY_SETTINGS_RECORD_LEN] = {9, 1, 1, 0};
        FaradaySettings out;
        memset(&out, 0, sizeof(out));
        expect(fdy_settings_decode(raw, sizeof(raw), &out, 4), 1, "decode ok");
        expect(out.band_index, 1, "band clamped to the 433.92 default");
    }

    printf("- a _Bool holding something other than 0 or 1\n");
    {
        const uint8_t raw[FDY_SETTINGS_RECORD_LEN] = {0, 2, 255, 0};
        FaradaySettings out;
        memset(&out, 0, sizeof(out));
        expect(fdy_settings_decode(raw, sizeof(raw), &out, 4), 1, "decode ok");
        expect(out.sound, 1, "sound normalised");
        expect(out.led, 1, "led normalised");
    }

    printf("- short record\n");
    {
        const uint8_t raw[2] = {2, 1};
        FaradaySettings out = {.band_index = 3, .sound = false, .led = false};
        expect(fdy_settings_decode(raw, sizeof(raw), &out, 4), 0, "decode fails");
        expect(out.band_index, 3, "caller keeps its defaults");
        expect(out.sound, 0, "caller keeps its defaults");
    }

    printf("- null arguments\n");
    {
        FaradaySettings out;
        expect(fdy_settings_decode(NULL, FDY_SETTINGS_RECORD_LEN, &out, 4), 0, "null raw");
        expect(fdy_settings_decode((const uint8_t*)"\0\0\0\0", FDY_SETTINGS_RECORD_LEN, NULL, 4),
               0,
               "null out");
    }

    if(failures) {
        printf("%d of %d checks FAILED\n", failures, checks);
        return 1;
    }
    printf("%d checks, 0 failures\nOK\n", checks);
    return 0;
}
