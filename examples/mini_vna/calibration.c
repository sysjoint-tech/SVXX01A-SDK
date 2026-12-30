/* SOLT acquisition, completion polling and calibration dialog. */
#include "ui.h"

#define CAL_WAIT_NOTICE_MS 60000u

static const uint8_t cal_actions[] = {
    CALSTAT_OPEN, CALSTAT_SHORT, CALSTAT_LOAD, CALSTAT_THRU, CAL_FUN_DONE
};
static const char *const cal_names[] = {"Open", "Short", "Load", "Thru", "Apply"};

/* Only the worker issues calibration operations. The UI sees a snapshot. */
static struct {
    int step, pending;
    uint32_t started, data_seq, reply;
    vna_sweep_cfg_t cfg;
    char note[88];
} s_cal;
volatile int s_cal_dialog;

int s_cal_wait_reply;
static int s_cal_dismiss;
static uint32_t s_cal_requested_at;

int cal_same_sweep(const vna_sweep_cfg_t *cfg)
{
    return same_sweep_settings(cfg, &s_cal.cfg);
}

void cal_poll(const vna_state_t *state, const vna_sweep_cfg_t *cfg)
{
    if (!s_cal.pending || state->cal_busy) return;
    int step = s_cal.pending;
    s_cal.pending = 0;
    int rc = set_run(0);
    if (!cal_same_sweep(cfg) || rc != VNA_OK) {
        s_cal.step = CAL_INTERRUPTED;
        snprintf(s_cal.note, sizeof(s_cal.note), "Sweep changed or could not pause. Discard this calibration.");
        return;
    }
    uint32_t mask = step == CAL_APPLY ? VNA_CAL_STATUS_APPLIED : cal_actions[step - CAL_OPEN];
    if (!(state->cal_status & mask)) {
        rt_kprintf("[mini_vna] %s ended without its calibration status bit.\n",
                   cal_names[step - CAL_OPEN]);
        snprintf(s_cal.note, sizeof(s_cal.note), "%s failed. Check connections and retry.",
                 cal_names[step - CAL_OPEN]);
        return;
    }
    rt_kprintf("[mini_vna] %s calibration complete.\n", cal_names[step - CAL_OPEN]);
    s_cal.step = step + 1;
    s_cal.note[0] = 0;
}

int cal_step(void)
{
    return s_cal.step;
}

int cal_pending(void)
{
    return s_cal.pending;
}

void cal_snapshot(mini_snap_t *tmp, const vna_state_t *state)
{
    tmp->cal_step = s_cal.step;
    tmp->cal_pending = s_cal.pending;
    tmp->cal_reply = s_cal.reply;
    if (s_cal.pending) {
        uint32_t elapsed = rt_tick_get_millisecond() - s_cal.started;
        tmp->cal_seconds = elapsed / 1000u;
        tmp->cal_slow = elapsed >= CAL_WAIT_NOTICE_MS;
        if (s_cal.pending != CAL_APPLY) tmp->cal_frames = state->data_seq - s_cal.data_seq;
    }
    memcpy(tmp->cal_note, s_cal.note, sizeof(tmp->cal_note));
}

static int cal_command(request_t req)
{
    vna_state_t state;
    vna_sweep_cfg_t cfg;
    if (vna_get_state(&state) != VNA_OK || vna_sweep_get_cfg(&cfg) != VNA_OK)
        return VNA_ERR_STATE;
    if (state.cal_busy || s_cal.pending || state.single_pending) return VNA_ERR_BUSY;
    if ((uint64_t)s_cal.step != req.a) return VNA_ERR_AGAIN;

    int rc;
    switch (req.cmd) {
    case CMD_CAL_BEGIN:
        if (s_cal.step) return VNA_ERR_STATE;
        s_cal.cfg = cfg;
        rc = set_run(0);
        if (rc == VNA_OK) rc = vna_sweep_wait_applied(3000);
        if (rc == VNA_OK && !s_worker_stop) rc = app_cal_start(CAL_FUN_RESET);
        else if (rc == VNA_OK) rc = VNA_ERR_STATE;
        if (rc != VNA_OK) {
            if (cfg.run_enabled && !s_worker_stop) set_run(1);
            return rc;
        }
        s_cal.step = CAL_OPEN;
        break;
    case CMD_CAL_STEP:
        if (s_cal.step < CAL_OPEN || s_cal.step > CAL_APPLY) return VNA_ERR_STATE;
        if (!cal_same_sweep(&cfg)) {
            s_cal.step = CAL_INTERRUPTED;
            snprintf(s_cal.note, sizeof(s_cal.note), "Sweep changed. Discard this calibration.");
            return VNA_ERR_STATE;
        }
        if (s_cal.step == CAL_APPLY &&
            (state.cal_status & (CALSTAT_OPEN | CALSTAT_SHORT | CALSTAT_LOAD | CALSTAT_THRU)) !=
            (CALSTAT_OPEN | CALSTAT_SHORT | CALSTAT_LOAD | CALSTAT_THRU)) {
            s_cal.step = CAL_INTERRUPTED;
            snprintf(s_cal.note, sizeof(s_cal.note), "A standard is missing. Discard and start again.");
            return VNA_ERR_STATE;
        }
        rc = vna_sweep_wait_applied(3000);
        if (rc != VNA_OK || s_worker_stop) return rc == VNA_OK ? VNA_ERR_STATE : rc;
        /* Explicitly start sweeps for standard acquisition. Solving the
         * correction uses the collected data and can stay in Hold. */
        if (s_cal.step != CAL_APPLY) {
            rc = set_run(1);
            if (rc != VNA_OK) return rc;
        }
        rt_kprintf("[mini_vna] Requesting %s calibration.\n", cal_names[s_cal.step - CAL_OPEN]);
        if (s_worker_stop) return VNA_ERR_STATE;
        rc = app_cal_start(cal_actions[s_cal.step - CAL_OPEN]);
        if (rc != VNA_OK) {
            set_run(0);
            return rc;
        }
        s_cal.pending = s_cal.step;
        s_cal.started = rt_tick_get_millisecond();
        s_cal.data_seq = state.data_seq;
        rt_kprintf("[mini_vna] %s calibration accepted.\n", cal_names[s_cal.step - CAL_OPEN]);
        break;
    case CMD_CAL_CLOSE:
        if (!s_cal.step) return VNA_OK;
        if (s_cal.step != CAL_COMPLETE) {
            rc = app_cal_start(CAL_FUN_RESET);
            if (rc != VNA_OK) return rc;
        }
        /* A new generation prevents a frame measured on a standard from
         * becoming the first displayed DUT trace, even in Hold. */
        cfg.run_enabled = s_cal.cfg.run_enabled;
        rc = vna_sweep_set_cfg(&cfg);
        if (rc != VNA_OK) return rc;
        reset_live();
        s_cal.step = CAL_IDLE;
        break;
    default:
        return VNA_ERR_PARAM;
    }
    s_cal.note[0] = 0;
    return VNA_OK;
}

void cal_request(request_t req)
{
    int cmd = req.cmd;
    int rc = cal_command(req);
    if (rc != VNA_OK && rc != VNA_ERR_AGAIN)
        rt_kprintf("[mini_vna] Calibration command %d rejected (rc=%d).\n", cmd, rc);
    if (rc != VNA_OK && rc != VNA_ERR_AGAIN && s_cal.step != CAL_INTERRUPTED)
        snprintf(s_cal.note, sizeof(s_cal.note), rc == VNA_ERR_BUSY ?
                 "Wait for the current acquisition to finish." :
                 rc == VNA_ERR_IO ? "Save failed. Check the TF card and free space." :
                 "Calibration action failed (rc=%d).", rc);
    ++s_cal.reply;
}

int finish_calibration(void)
{
    /* The firmware owns accepted calibration actions. An external stop
     * request must not restore sweep settings while a standard is in use. */
    int restore = 1;
    if (s_cal.step) {
        uint32_t started = rt_tick_get_millisecond();
        vna_state_t state;
        for (;;) {
            if (vna_get_state(&state) == VNA_OK && !state.cal_busy) {
                if (s_cal.step != CAL_COMPLETE &&
                    !(s_cal.pending == CAL_APPLY && (state.cal_status & VNA_CAL_STATUS_APPLIED)))
                    app_cal_start(CAL_FUN_RESET);
                break;
            }
            if ((uint32_t)(rt_tick_get_millisecond() - started) >= 5000u) {
                rt_kprintf("[mini_vna] Calibration still busy. Sweep settings were not restored.\n");
                restore = 0;
                break;
            }
            rt_thread_mdelay(40);
        }
    }
    return restore;
}

enum { CAL_PANEL_W = 544, CAL_PANEL_H = 265, CAL_BUTTON_Y = 204 };

/* A button press can change any line of the dialog. */
lv_area_t cal_area(void)
{
    int x = (s_w - CAL_PANEL_W) / 2, y = (s_h - CAL_PANEL_H) / 2;
    return (lv_area_t){x - 1, y - 1, x + CAL_PANEL_W, y + CAL_PANEL_H};
}

void draw_calibration(const mini_snap_t *sp)
{
    static const char *const prompts[] = {
        "Connect the OPEN standard to port 1.",
        "Connect the SHORT standard to port 1.",
        "Connect the matched LOAD to port 1.",
        "Connect port 1 to port 2 with the THRU.",
        "Calculate and apply the correction."
    };
    int x = (s_w - CAL_PANEL_W) / 2, y = (s_h - CAL_PANEL_H) / 2;
    int step = sp->cal_step;
    int busy = s_cal_wait_reply || sp->cal_busy || sp->cal_pending;
    char sweep[96], start[24], stop[24], progress[96];
    mhz_text(start, sizeof(start), sp->start_hz);
    mhz_text(stop, sizeof(stop), sp->stop_hz);
    snprintf(sweep, sizeof(sweep), "%s - %s MHz    %d pts", start, stop, sp->sweep_points);
    box(x - 1, y - 1, CAL_PANEL_W + 2, CAL_PANEL_H + 2, 10, RULE);
    box(x, y, CAL_PANEL_W, CAL_PANEL_H, 10, PANEL);
    label(x + 22, y + 30, 142, LEFT, 20, TEXT, "SOLT Cal");
    label(x + 169, y + 30, CAL_PANEL_W - 191, RIGHT, 16, MUTED, sweep);
    for (int i = 0; i < COUNT(cal_names); ++i) {
        int left = x + 22 + i * 101;
        int stage = i + CAL_OPEN;
        int color = stage == step ? CYAN : stage < step && step != CAL_INTERRUPTED ? GREEN : MUTED;
        label(left, y + 75, 94, CENTER, 16, color, cal_names[i]);
        box(left, y + 91, 94, 2, 0, color == MUTED ? GRID : color);
    }
    const char *prompt, *detail, *primary, *secondary;
    if (step == CAL_IDLE) {
        prompt = "Start a new calibration for this sweep?";
        detail = "This clears the current calibration.";
        primary = "Begin";
        secondary = "Cancel";
    } else if (step == CAL_COMPLETE) {
        prompt = "Calibration applied";
        detail = "Connect the DUT before tapping Done.";
        primary = "Done";
        secondary = "Save Cal";
    } else if (step == CAL_INTERRUPTED) {
        prompt = "Calibration interrupted";
        detail = "Discard the incomplete calibration.";
        primary = "";
        secondary = "Discard";
    } else {
        prompt = prompts[step - CAL_OPEN];
        detail = step == CAL_APPLY ? "All four standards acquired." :
                 "Tap Acquire once the connection is ready.";
        primary = step == CAL_APPLY ? "Apply" : "Acquire";
        secondary = "Discard";
    }
    if (busy) {
        primary = "Working...";
        secondary = step == CAL_IDLE && !s_cal_wait_reply ? "Cancel" : "Exit app";
        if (sp->cal_pending == CAL_APPLY)
            snprintf(progress, sizeof(progress), "Calculating correction    %lu s",
                     (unsigned long)sp->cal_seconds);
        else if (sp->cal_pending)
            snprintf(progress, sizeof(progress), "Acquiring %s    %lu frames    %lu s",
                     cal_names[sp->cal_pending - CAL_OPEN], (unsigned long)sp->cal_frames,
                     (unsigned long)sp->cal_seconds);
        else
            snprintf(progress, sizeof(progress), "Waiting for instrument    %lu s",
                     s_cal_wait_reply ?
                     (unsigned long)((uint32_t)(rt_tick_get_millisecond() - s_cal_requested_at) / 1000u) : 0ul);
        detail = progress;
    } else if (sp->cal_note[0]) {
        detail = sp->cal_note;
    }
    if (s_notice[0]) detail = s_notice;
    label(x + 22, y + 129, CAL_PANEL_W - 44, LEFT, 20, TEXT, prompt);
    label(x + 22, y + 161, CAL_PANEL_W - 44, LEFT, 16, busy ? GOLD : MUTED, detail);
    if (sp->cal_pending && sp->cal_pending != CAL_APPLY)
        label(x + 22, y + 185, CAL_PANEL_W - 44, LEFT, 16, MUTED,
              sp->cal_slow && !sp->cal_frames ? "No completed sweep. Check the instrument." :
              "Keep the standard connected while the instrument is busy.");
    else if (!busy && step == CAL_COMPLETE)
        label(x + 22, y + 185, CAL_PANEL_W - 44, LEFT, 16, MUTED,
              "Save Cal opens the local calibration slots.");
    label(x + 22, y + 230, 132, LEFT, 18, MUTED, secondary);
    if (*primary) {
        box(x + CAL_PANEL_W - 158, y + CAL_BUTTON_Y, 136, 48, 5, busy ? GRID : CYAN);
        label(x + CAL_PANEL_W - 158, y + 228, 136, CENTER, 18, busy ? MUTED : BG, primary);
    }
}

void calibration_click(int x, int y)
{
    const mini_snap_t *sp = &s_ui_snap;
    if (y < 43 && x >= s_w - 46) {
        s_exit_req = 1;
        return;
    }
    x -= (s_w - CAL_PANEL_W) / 2;
    y -= (s_h - CAL_PANEL_H) / 2;
    if (y < CAL_BUTTON_Y || y >= CAL_BUTTON_Y + 48) return;
    int secondary = x >= 22 && x < 158;
    int primary = x >= CAL_PANEL_W - 158 && x < CAL_PANEL_W - 22;
    if (secondary && sp->cal_step == CAL_IDLE && !s_cal_wait_reply) {
        s_cal_dialog = 0;
        return;
    }
    if (s_cal_wait_reply || sp->cal_busy || sp->cal_pending) {
        if (secondary) s_exit_req = 1;
        return;
    }
    if (!primary && !secondary) return;
    int cmd;
    if (primary) {
        if (sp->cal_step == CAL_INTERRUPTED) return;
        cmd = sp->cal_step == CAL_IDLE ? CMD_CAL_BEGIN :
              sp->cal_step == CAL_COMPLETE ? CMD_CAL_CLOSE : CMD_CAL_STEP;
    } else {
        if (sp->cal_step == CAL_COMPLETE) {
            open_slots(CMD_SAVE_SLOT);
            return;
        }
        cmd = CMD_CAL_CLOSE;
    }
    if (post_request((request_t){cmd, sp->cal_step, 0})) {
        s_cal_wait_reply = 1;
        s_cal_requested_at = rt_tick_get_millisecond();
        s_cal_dismiss = cmd == CMD_CAL_CLOSE;
    }
}

void calibration_reply(const mini_snap_t *next)
{
    if (s_cal_wait_reply && s_ui_snap.cal_reply != next->cal_reply) {
        s_cal_wait_reply = 0;
        if (s_cal_dismiss && next->cal_step == CAL_IDLE) s_cal_dialog = 0;
        s_cal_dismiss = 0;
    }
}
