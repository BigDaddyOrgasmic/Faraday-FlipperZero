#include "../faraday_i.h"

/* Ticks (100 ms each) spent listening on each band before moving on.
 *
 * A fob does not transmit continuously - it sends short bursts with gaps
 * between them - so the question is not "is the carrier there" but "did we
 * happen to be listening on the right band while a burst was going out".
 * Measured across one session at 400 ms, the SAME fob on the SAME band read
 * -90, -67, -52, -84, -60 and -31 dBm on successive passes: the sweep was
 * regularly landing entirely inside a gap, and the scan then reported no fob.
 * 500 ms is long enough to cover a typical burst interval. */
#define FDY_BAND_DWELL_TICKS 5

/* Maximum sweeps. Each one is another chance to catch a burst. */
#define FDY_BAND_PASSES 5

/* The verdict rules (minimum level, required lead, and the "already beyond
 * argument" shortcut) live in helpers/fdy_logic.h with the rest of the measured
 * thresholds, so they are host-tested rather than re-derived here. */

static void faraday_band_ok_cb(void* context) {
    FaradayApp* app = context;
    view_dispatcher_send_custom_event(app->view_dispatcher, FaradayCustomEventOk);
}

/** Hand the view a complete frame. Used on entry as well as on every tick. */
static void faraday_band_publish(FaradayApp* app) {
    const FdyBandScan* s = &app->scan;
    BandData d;
    memset(&d, 0, sizeof(d));
    for(uint8_t i = 0; i < FDY_BAND_COUNT; i++) {
        d.label[i] = fdy_bands[i].label;
        d.peak[i] = s->peak[i];
        d.norm[i] = fdy_normalize(s->peak[i]);
    }
    d.active = s->active;
    d.pass = s->pass;
    d.passes = FDY_BAND_PASSES;
    d.done = s->done;
    d.found = s->found;
    d.weak = s->weak;
    d.winner = s->winner;
    d.margin = s->margin;
    band_view_update(app->band_view, &d);
}

static void faraday_band_reset(FaradayApp* app) {
    FdyBandScan* s = &app->scan;
    memset(s, 0, sizeof(*s));
    for(uint8_t i = 0; i < FDY_BAND_COUNT; i++) {
        s->peak[i] = FDY_RSSI_FLOOR_DBM;
    }
    fdy_subghz_set_freq(app->subghz, fdy_bands[0].frequency);
    fdy_subghz_reset_peak(app->subghz);
}

void faraday_scene_band_on_enter(void* context) {
    FaradayApp* app = context;

    faraday_band_reset(app);
    band_view_set_ok_callback(app->band_view, faraday_band_ok_cb, app);

    fdy_subghz_start(app->subghz);
    /* start() clears the pending reset, and the reset in faraday_band_reset()
     * ran before it, so re-arm here or band 0's peak carries the previous
     * screen's last reading. */
    fdy_subghz_reset_peak(app->subghz);

    /* Push a populated frame BEFORE switching, or the first thing drawn comes
     * from a zeroed model - blank band labels and "Scanning 1/0", because the
     * total pass count had not been sent yet. */
    faraday_band_publish(app);
    view_dispatcher_switch_to_view(app->view_dispatcher, FaradayViewBand);
}

/** Already beyond argument? Loud in absolute terms and far ahead of the rest. */
static bool faraday_band_certain(const FdyBandScan* s) {
    return fdy_band_certain(s->peak, FDY_BAND_COUNT);
}

/** Decide, once every pass is in. */
static void faraday_band_decide(FaradayApp* app) {
    FdyBandScan* s = &app->scan;

    FdyBandVerdict v;
    fdy_band_verdict(s->peak, FDY_BAND_COUNT, &v);
    s->winner = v.winner;
    s->margin = v.margin;
    s->found = v.found;
    s->weak = v.weak;
    s->done = true;

    if(s->found) {
        faraday_notify_lock(app);
    } else {
        faraday_notify_reject(app);
    }
}

bool faraday_scene_band_on_event(void* context, SceneManagerEvent event) {
    FaradayApp* app = context;
    FdyBandScan* s = &app->scan;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom) {
        if(event.event == FaradayCustomEventOk) {
            if(!s->done) {
                consumed = true; // still sweeping; let it finish
            } else if(s->found) {
                /* Adopt it. This is the entire point of the screen: the user
                 * should never have to know what band their car is on. */
                app->settings.band_index = s->winner;
                fdy_store_settings_save(&app->settings);
                faraday_notify_lock(app);
                scene_manager_previous_scene(app->scene_manager);
                consumed = true;
            } else {
                faraday_band_reset(app); // nothing found: sweep again
                consumed = true;
            }
        }
    } else if(event.type == SceneManagerEventTypeTick) {
        if(!s->done) {
            FdySubGhzSnapshot sn;
            fdy_subghz_get(app->subghz, &sn);

            /* Record the loudest thing heard on this band. The peak-hold is
             * reset on every retune, so this is only ever this band's own. */
            if(sn.peak > s->peak[s->active]) s->peak[s->active] = sn.peak;

            if(++s->dwell >= FDY_BAND_DWELL_TICKS) {
                s->dwell = 0;
                s->active = (uint8_t)((s->active + 1) % FDY_BAND_COUNT);
                if(s->active == 0) {
                    s->pass++;
                    /* Decide early when a band is already beyond argument, or
                     * when the passes have run out. */
                    if(faraday_band_certain(s) || s->pass >= FDY_BAND_PASSES) {
                        faraday_band_decide(app);
                    }
                }
                if(!s->done) {
                    fdy_subghz_set_freq(app->subghz, fdy_bands[s->active].frequency);
                    fdy_subghz_reset_peak(app->subghz);
                }
            }
        }

        faraday_band_publish(app);
        consumed = true;
    }
    return consumed;
}

void faraday_scene_band_on_exit(void* context) {
    FaradayApp* app = context;
    fdy_subghz_stop(app->subghz);
    /* Leave the radio tuned to whatever the user is actually going to test on,
     * so the next scene does not have to undo this screen's last hop. */
    uint8_t bi = app->settings.band_index;
    if(bi >= FDY_BAND_COUNT) bi = 1;
    fdy_subghz_set_freq(app->subghz, fdy_bands[bi].frequency);
}
