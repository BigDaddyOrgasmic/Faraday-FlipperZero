#include "fdy_logic.h"

uint8_t fdy_normalize(int16_t rssi_dbm) {
    if(rssi_dbm <= FDY_RSSI_FLOOR_DBM) return 0;
    if(rssi_dbm >= FDY_RSSI_CEIL_DBM) return 100;
    return (uint8_t)(
        ((int32_t)(rssi_dbm - FDY_RSSI_FLOOR_DBM) * 100) /
        (FDY_RSSI_CEIL_DBM - FDY_RSSI_FLOOR_DBM));
}

bool fdy_signal_ok(int16_t peak_dbm, int16_t floor_dbm) {
    return (peak_dbm - floor_dbm) >= FDY_SIGNAL_MARGIN_DB;
}

uint32_t fdy_click_interval_ms(int16_t margin_db) {
    /* Subtract only what there is room to subtract. Computing SLOW - step
     * directly wraps around in unsigned arithmetic from the 39th dB (420 / 11
     * is 38.18), and the upper clamp then pins the result at the SLOWEST
     * rate - so the clicks went quiet exactly when a strong leak was found,
     * which is the opposite of what the hunt is for. */
    if(margin_db < 0) margin_db = 0;
    uint32_t step = (uint32_t)margin_db * FDY_CLICK_PER_DB;
    uint32_t span = FDY_CLICK_SLOW_MS - FDY_CLICK_FAST_MS;
    return (step >= span) ? FDY_CLICK_FAST_MS : (FDY_CLICK_SLOW_MS - step);
}

/* Loudest band, and the strongest of the others. Not the average: averaging
 * lets one very quiet band flatter a winner that is really just joint-loudest
 * with its neighbour. */
static uint8_t fdy_best_band(const int16_t* peaks, uint8_t count) {
    uint8_t best = 0;
    for(uint8_t i = 1; i < count; i++) {
        if(peaks[i] > peaks[best]) best = i;
    }
    return best;
}

static int16_t fdy_runner_up(const int16_t* peaks, uint8_t count, uint8_t best) {
    int16_t runner = FDY_RSSI_FLOOR_DBM;
    for(uint8_t i = 0; i < count; i++) {
        if(i != best && peaks[i] > runner) runner = peaks[i];
    }
    return runner;
}

void fdy_band_verdict(const int16_t* peaks, uint8_t count, FdyBandVerdict* out) {
    if(!peaks || !out || count == 0) return;

    uint8_t best = fdy_best_band(peaks, count);
    int16_t runner = fdy_runner_up(peaks, count, best);
    int16_t margin = (int16_t)(peaks[best] - runner);

    out->winner = best;
    out->margin = margin;
    out->found = (peaks[best] >= FDY_BAND_MIN_DBM) && (margin >= FDY_BAND_LEAD_DB);
    /* Led its neighbours but was not loud enough to be a fob in the hand: that
     * is a distance problem, and saying so is worth more than a flat refusal
     * the user cannot act on. */
    out->weak = !out->found && (margin >= FDY_BAND_LEAD_DB);
}

bool fdy_band_certain(const int16_t* peaks, uint8_t count) {
    if(!peaks || count == 0) return false;

    uint8_t best = fdy_best_band(peaks, count);
    int16_t runner = fdy_runner_up(peaks, count, best);
    return peaks[best] >= FDY_BAND_SURE_DBM &&
           (int16_t)(peaks[best] - runner) >= FDY_BAND_SURE_LEAD_DB;
}
