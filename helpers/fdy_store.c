#include "fdy_store.h"
#include "fdy_grade.h"
#include "fdy_log.h"
#include "fdy_subghz.h"

#include <furi_hal.h>
#include <storage/storage.h>
#include <toolbox/saved_struct.h>
#include <toolbox/stream/stream.h>
#include <toolbox/stream/file_stream.h>
#include <datetime/datetime.h>
#include <stdio.h>
#include <string.h>

#define FDY_SETTINGS_PATH APP_DATA_PATH("settings.bin")
#define FDY_RESULTS_PATH APP_DATA_PATH("results.csv")
#define FDY_SETTINGS_MAGIC 0xFD
/* Version 1 stored the live struct. Version 2 stores a fixed record, so the
 * next field added does not change the stored size and reset every install. */
#define FDY_SETTINGS_VERSION 2
#define FDY_SETTINGS_V1_VERSION 1

/* How many logged tests we keep in memory while scanning the file. The log
 * itself is allowed to grow; we only ever render the newest slice.
 *
 * Eight, not twenty: this ring is a local on the 4 KB GUI stack that also
 * carries the scene and the storage calls, and twenty 20-byte records left it
 * 400 bytes tighter for 12 rows nobody scrolls to. Eight fills the screen
 * twice over. */
#define FDY_RESULTS_MAX 8

/* How much of the END of the file we read.
 *
 * The log is append-only, so the newest rows live at the tail. Scanning from
 * the head with a line cap filled the ring with the oldest results on a
 * long-lived install and never showed the test that had just been taken. 16 KB
 * is about 170 rows at our ~96 bytes, far more than the ring holds. */
#define FDY_TAIL_BYTES (16u * 1024u)

/* Card-side safety on top of the tail window: a file of short junk lines could
 * otherwise hand the GUI thread thousands of parses. */
#define FDY_WINDOW_LINES 400u

static void fdy_store_ensure_dir(void) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    storage_common_mkdir(storage, STORAGE_APP_DATA_PATH_PREFIX);
    furi_record_close(RECORD_STORAGE);
}

/* ---------------- settings ---------------- */

void fdy_store_settings_save(const FaradaySettings* s) {
    furi_assert(s);
    fdy_store_ensure_dir();

    uint8_t raw[FDY_SETTINGS_RECORD_LEN];
    fdy_settings_encode(s, raw);
    saved_struct_save(
        FDY_SETTINGS_PATH,
        raw,
        sizeof(raw),
        FDY_SETTINGS_MAGIC,
        FDY_SETTINGS_VERSION);
}

void fdy_store_settings_load(FaradaySettings* s) {
    furi_assert(s);

    uint8_t raw[FDY_SETTINGS_RECORD_LEN];
    FaradaySettings loaded;

    if(saved_struct_load(
           FDY_SETTINGS_PATH, raw, sizeof(raw), FDY_SETTINGS_MAGIC, FDY_SETTINGS_VERSION)) {
        if(fdy_settings_decode(raw, sizeof(raw), &loaded, FDY_BAND_COUNT)) *s = loaded;
        return;
    }

    /* Version 1 wrote the live struct, which was the same three bytes the codec
     * starts with, so an install that predates version 2 keeps its settings
     * instead of being reset by the format bump. */
    if(saved_struct_load(
           FDY_SETTINGS_PATH,
           raw,
           FDY_SETTINGS_RECORD_V1_LEN,
           FDY_SETTINGS_MAGIC,
           FDY_SETTINGS_V1_VERSION)) {
        if(fdy_settings_decode(raw, FDY_SETTINGS_RECORD_V1_LEN, &loaded, FDY_BAND_COUNT)) {
            *s = loaded;
        }
    }
    /* Nothing valid on disk: the caller keeps the defaults it set. */
}

/* ---------------- result log ---------------- */

bool fdy_store_result_append(const FdyResult* r) {
    furi_assert(r);
    fdy_store_ensure_dir();

    DateTime dt;
    furi_hal_rtc_get_datetime(&dt);

    char line[128];
    int n = snprintf(
        line,
        sizeof(line),
        "%04u-%02u-%02u,%02u:%02u,%s,%lu,%d,%d,%d,%u,%s\n",
        (unsigned)dt.year,
        (unsigned)dt.month,
        (unsigned)dt.day,
        (unsigned)dt.hour,
        (unsigned)dt.minute,
        r->is_nfc ? "NFC" : "SUBGHZ",
        (unsigned long)r->frequency,
        (int)r->base_value,
        (int)r->shield_value,
        (int)r->atten,
        r->floored ? 1u : 0u,
        fdy_rating_letter((FdyRating)r->rating));
    if(n <= 0) return false;

    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* file = storage_file_alloc(storage);
    bool ok = false;
    if(storage_file_open(file, FDY_RESULTS_PATH, FSAM_WRITE, FSOM_OPEN_APPEND)) {
        ok = storage_file_write(file, line, (size_t)n) == (size_t)n;
        storage_file_close(file);
    }
    storage_file_free(file);
    furi_record_close(RECORD_STORAGE);
    return ok;
}

/* Human label for a logged frequency.
 *
 * With its unit: the NFC rows said "13.56 MHz" while the Sub-GHz rows said
 * "433.92", so the one column that should have made the two comparable read
 * as two different kinds of thing. */
static const char* fdy_freq_label(bool is_nfc, uint32_t hz) {
    static char buf[16];
    if(is_nfc) return "13.56 MHz";
    for(size_t i = 0; i < FDY_BAND_COUNT; i++) {
        if(fdy_bands[i].frequency == hz) {
            snprintf(buf, sizeof(buf), "%s MHz", fdy_bands[i].label);
            return buf;
        }
    }
    return "Sub-GHz";
}

uint8_t fdy_store_results_render(FuriString* out, uint8_t max) {
    furi_assert(out);
    if(max > FDY_RESULTS_MAX) max = FDY_RESULTS_MAX;
    if(max == 0) return 0; // the ring arithmetic below is modulo `max`

    Storage* storage = furi_record_open(RECORD_STORAGE);
    Stream* stream = file_stream_alloc(storage);
    FdyLogged ring[FDY_RESULTS_MAX];
    uint8_t count = 0; // entries held
    uint8_t head = 0; // next write slot

    if(file_stream_open(stream, FDY_RESULTS_PATH, FSAM_READ, FSOM_OPEN_EXISTING)) {
        /* Start inside the tail when the file is longer than the window. A
         * seek that lands mid-row leaves a fragment, which the parser drops. */
        size_t size = stream_size(stream);
        if(size > FDY_TAIL_BYTES) {
            stream_seek(stream, (int32_t)(size - FDY_TAIL_BYTES), StreamOffsetFromStart);
        }

        FuriString* line = furi_string_alloc();
        uint32_t scanned = 0;
        while(stream_read_line(stream, line)) {
            if(++scanned > FDY_WINDOW_LINES) break;
            FdyLogged e;
            if(!fdy_log_parse(furi_string_get_cstr(line), &e)) continue;

            ring[head] = e; // rolling window: keep only the newest `max`
            head = (uint8_t)((head + 1) % max);
            if(count < max) count++;
        }
        furi_string_free(line);
    }

    stream_free(stream);
    furi_record_close(RECORD_STORAGE);

    /* Newest first: walk the ring backwards from the most recent write. */
    for(uint8_t i = 0; i < count; i++) {
        uint8_t idx = (uint8_t)((head + max - 1 - i) % max);
        const FdyLogged* e = &ring[idx];
        furi_string_cat_printf(
            out,
            "\e#%s  %s%d %s\n%s\n%02u-%02u %02u:%02u\nair %d, bag %d\n\n",
            // screen-ok: "A+  >=-100 dB\n433.92 MHz\n09-26 10:53\nair -100, bag -100"
            e->grade,
            e->floored ? ">=" : "",
            (int)e->atten,
            e->is_nfc ? "%" : "dB",
            fdy_freq_label(e->is_nfc, e->frequency),
            (unsigned)e->month,
            (unsigned)e->day,
            (unsigned)e->hour,
            (unsigned)e->minute,
            (int)e->base_value,
            (int)e->shield_value);
    }

    return count;
}

const char* fdy_store_results_path(void) {
    return FDY_RESULTS_PATH;
}
