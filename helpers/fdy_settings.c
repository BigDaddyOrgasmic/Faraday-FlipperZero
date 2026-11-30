#include "fdy_settings.h"

void fdy_settings_encode(const FaradaySettings* s, uint8_t* raw) {
    if(!s || !raw) return;
    raw[0] = s->band_index;
    raw[1] = s->sound ? 1u : 0u;
    raw[2] = s->led ? 1u : 0u;
    raw[3] = 0u; // reserved
}

bool fdy_settings_decode(const uint8_t* raw, size_t len, FaradaySettings* out, uint8_t band_count) {
    if(!raw || !out) return false;
    if(len < FDY_SETTINGS_RECORD_V1_LEN) return false;

    FaradaySettings decoded;
    decoded.band_index = raw[0];
    /* An index past the table measures ambient noise and grades it, so fall
     * back to 433.92 (index 1) rather than to band 0. */
    if(decoded.band_index >= band_count) decoded.band_index = band_count > 1u ? 1u : 0u;
    decoded.sound = raw[1] != 0u;
    decoded.led = raw[2] != 0u;

    *out = decoded;
    return true;
}
