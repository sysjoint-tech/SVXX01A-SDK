/* Port extension dialog, OPEN capture and the enable switch. */
#include "ui.h"

#define OPEN_FS_PATH "0:/mini_vna/port_open.s1p"

enum { PORT_PANEL_W = 560, PORT_PANEL_H = 265, PORT_BUTTON_Y = 204 };

/* Only the worker publishes results. The UI reads a snapshot. */
static struct {
    int status;
    uint32_t reply;
    char note[88];
} s_port;

static int s_port_dialog, s_port_wait;

/* The worker measures into these buffers and writes the file before the UI
 * ever sees the result, so they need no lock. */
static uint64_t s_open_hz[FRAME_CAP];
static float s_open_s11[FRAME_CAP][2];

static int port_switch(int enable)
{
    ui_lock();
    int rc = app_port_extension_set_enable(enable);
    ui_unlock();
    return rc;
}

/* A calibration in progress must not see a changed correction. */
static int port_busy(void)
{
    vna_state_t state;
    if (vna_get_state(&state) != VNA_OK) return 1;
    return state.cal_busy || cal_pending() || (cal_step() && cal_step() != CAL_COMPLETE);
}

/* Measure the OPEN standard with the switch off, write the capture to a
 * Touchstone file and import it. The firmware has no in-memory import, so
 * the file is the only way to hand the data over. */
static const char *open_capture(void)
{
    vna_state_t state;
    vna_sweep_cfg_t cfg;
    vna_data_info_t frame;
    if (vna_get_state(&state) != VNA_OK || vna_sweep_get_cfg(&cfg) != VNA_OK)
        return "Cannot read the sweep settings.";
    if (cfg.freq_mode == VNA_FREQ_MODE_CW) return "Port extension needs a swept span, not CW.";
    /* The import needs a settled buffer, so a pending single must finish. */
    if (port_busy() || state.single_pending) return "Wait for the instrument to finish.";

    int running = cfg.run_enabled;
    int was_on = app_port_extension_get_enable();
    /* The previous correction must not be mixed into the OPEN measurement. */
    if (was_on) port_switch(0);

    /* Pause first: the buffer must not change while it is read and imported. */
    const char *error = RT_NULL;
    int rc = set_run(0);
    if (rc == VNA_OK) rc = vna_sweep_wait_applied(3000);
    if (rc == VNA_OK) rc = mini_measure_single_once();
    if (rc == VNA_OK) rc = vna_data_copy_snapshot(&frame, s_open_hz, s_open_s11, RT_NULL, FRAME_CAP);
    if (rc == VNA_OK && (vna_get_state(&state) != VNA_OK || !frame_matches(&frame, &state)))
        rc = VNA_ERR_STATE;
    if (rc != VNA_OK) error = "The OPEN measurement failed. Retry.";

    if (!error) {
        int records = save_open_s1p(s_open_hz, s_open_s11, (int)frame.expanded_points);
        if (records == OPEN_WRITE_FAILED) error = "Cannot write the OPEN file. Check the TF card.";
        else if (records < 3) error = "No usable OPEN samples. Check the connection.";
    }
    /* The firmware import needs a paused sweep and no LVGL lock. */
    if (!error && app_port_extension_import_s1p(OPEN_FS_PATH) <= 0)
        error = "The firmware rejected the OPEN file.";
    if (!error && port_switch(1) != 1) error = "Port extension could not be enabled.";

    if (error) {
        /* Keep the previous data and switch, and hand the sweep back. */
        if (was_on) port_switch(1);
        if (running && !s_worker_stop) set_run(1);
        return error;
    }

    /* Recommit the same grid so an uncorrected frame cannot be displayed. */
    vna_sweep_cfg_t now;
    int committed = vna_sweep_get_cfg(&now) == VNA_OK && commit_sweep_cfg(&now, RT_NULL, 0) == VNA_OK;
    if (running && !s_worker_stop) set_run(1);
    snprintf(s_port.note, sizeof(s_port.note), "%s",
             committed ? "OPEN data acquired and port extension enabled."
                       : "OPEN data imported. Press Single to refresh.");
    return RT_NULL;
}

static const char *port_toggle(void)
{
    if (port_busy()) return "Wait for the instrument to finish.";
    int was_on = app_port_extension_get_enable();
    if (!was_on && app_port_extension_get_points() <= 0) return "Acquire an OPEN measurement first.";
    if (port_switch(!was_on) < 0) return "Acquire an OPEN measurement first.";
    /* An identical commit still invalidates a frame without the correction. */
    vna_sweep_cfg_t cfg;
    if (vna_sweep_get_cfg(&cfg) != VNA_OK || commit_sweep_cfg(&cfg, RT_NULL, 0) != VNA_OK)
        return "Port extension changed. Press Single to refresh.";
    return RT_NULL;
}

void port_request(request_t req)
{
    s_port.note[0] = 0;
    const char *error = req.cmd == CMD_PORT_OPEN ? open_capture() : port_toggle();
    s_port.status = error ? PORT_FAILED : req.cmd == CMD_PORT_OPEN ? PORT_ACQUIRED : PORT_TOGGLED;
    if (error) snprintf(s_port.note, sizeof(s_port.note), "%s", error);
    ++s_port.reply;
}

void port_snapshot(mini_snap_t *tmp)
{
    tmp->port_status = s_port.status;
    tmp->port_reply = s_port.reply;
    tmp->port_points = app_port_extension_get_points();
    memcpy(tmp->port_note, s_port.note, sizeof(tmp->port_note));
}

void open_port_dialog(void)
{
    s_notice[0] = 0;
    s_port_dialog = 1;
}

int port_dialog_visible(void)
{
    return s_port_dialog;
}

/* A button press can change any line of the dialog. */
lv_area_t port_area(void)
{
    int x = (s_w - PORT_PANEL_W) / 2, y = (s_h - PORT_PANEL_H) / 2;
    return (lv_area_t){x - 1, y - 1, x + PORT_PANEL_W, y + PORT_PANEL_H};
}

void port_reply(const mini_snap_t *next)
{
    if (s_port_wait && s_ui_snap.port_reply != next->port_reply) s_port_wait = 0;
}

void draw_port_dialog(const mini_snap_t *sp)
{
    char start[24], stop[24], text[96];
    int x = (s_w - PORT_PANEL_W) / 2, y = (s_h - PORT_PANEL_H) / 2;
    int busy = s_port_wait;
    int has_data = sp->port_points > 0;
    int cw = sp->start_hz == sp->stop_hz;
    int calibrated = (sp->cal_status & VNA_CAL_STATUS_APPLIED) != 0;
    box(x - 1, y - 1, PORT_PANEL_W + 2, PORT_PANEL_H + 2, 10, RULE);
    box(x, y, PORT_PANEL_W, PORT_PANEL_H, 10, PANEL);
    label(x + 22, y + 30, 220, LEFT, 20, TEXT, "Port Extension");
    mhz_text(start, sizeof(start), sp->start_hz);
    mhz_text(stop, sizeof(stop), sp->stop_hz);
    snprintf(text, sizeof(text), "%s - %s MHz", start, stop);
    label(x + 247, y + 30, PORT_PANEL_W - 269, RIGHT, 16, MUTED, text);
    snprintf(text, sizeof(text), "Switch %s    OPEN points %d", sp->port_en ? "on" : "off", sp->port_points);
    label(x + 22, y + 75, PORT_PANEL_W - 44, LEFT, 16, sp->port_en ? CYAN : MUTED, text);
    box(x + 22, y + 91, PORT_PANEL_W - 44, 1, 0, RULE);

    const char *prompt, *detail, *hint;
    int detail_color = MUTED;
    if (busy) {
        prompt = "Working...";
        detail = "Measuring the OPEN standard and importing the file.";
        detail_color = GOLD;
    } else if (sp->port_status == PORT_FAILED && sp->port_note[0]) {
        prompt = "Port extension needs attention";
        detail = sp->port_note;
        detail_color = RED;
    } else if (sp->port_status == PORT_ACQUIRED && sp->port_note[0]) {
        prompt = "OPEN data acquired";
        detail = sp->port_note;
        detail_color = GREEN;
    } else if (!has_data) {
        prompt = "No OPEN data yet";
        detail = "The switch stays off until OPEN data is acquired.";
    } else {
        prompt = sp->port_en ? "Port extension is on" : "Port extension is off";
        detail = "Acquire refreshes the OPEN data for this sweep.";
    }
    if (!busy && s_notice[0]) detail = s_notice;
    hint = busy ? "Keep the OPEN standard connected."
                : cw ? "Port extension needs a swept span, not CW."
                : !calibrated ? "The correction applies only after a calibration."
                              : "Connect the OPEN standard to port 1, then tap Acquire.";
    label(x + 22, y + 129, PORT_PANEL_W - 44, LEFT, 20, TEXT, prompt);
    label(x + 22, y + 161, PORT_PANEL_W - 44, LEFT, 16, detail_color, detail);
    label(x + 22, y + 185, PORT_PANEL_W - 44, LEFT, 16, MUTED, hint);

    int can_toggle = !busy && has_data;
    int can_acquire = !busy && !cw;
    label(x + 22, y + 230, 132, LEFT, 18, MUTED, busy ? "Exit app" : "Cancel");
    box(x + 172, y + PORT_BUTTON_Y, 170, 48, 5, can_toggle && sp->port_en ? FOCUS : GRID);
    label(x + 172, y + 228, 170, CENTER, 18, can_toggle ? (sp->port_en ? CYAN : TEXT) : MUTED,
          sp->port_en ? "Disable" : "Enable");
    box(x + PORT_PANEL_W - 158, y + PORT_BUTTON_Y, 136, 48, 5, can_acquire ? CYAN : GRID);
    label(x + PORT_PANEL_W - 158, y + 228, 136, CENTER, 18, can_acquire ? BG : MUTED,
          busy ? "Working..." : "Acquire");
}

void port_click(int x, int y)
{
    const mini_snap_t *sp = &s_ui_snap;
    if (y < 43 && x >= s_w - 46) {
        s_exit_req = 1;
        return;
    }
    x -= (s_w - PORT_PANEL_W) / 2;
    y -= (s_h - PORT_PANEL_H) / 2;
    if (y < PORT_BUTTON_Y || y >= PORT_BUTTON_Y + 48) return;
    int cancel = x >= 22 && x < 158;
    int toggle = x >= 172 && x < 342;
    int acquire = x >= PORT_PANEL_W - 158 && x < PORT_PANEL_W - 22;
    if (s_port_wait) {
        if (cancel) s_exit_req = 1;
        return;
    }
    if (cancel) {
        s_port_dialog = 0;
        return;
    }
    int cmd;
    if (acquire) {
        if (sp->start_hz == sp->stop_hz) return;
        cmd = CMD_PORT_OPEN;
    } else if (toggle) {
        if (sp->port_points <= 0) return;
        cmd = CMD_PORT_EXT;
    } else
        return;
    if (post_request((request_t){cmd, 0, 0})) s_port_wait = 1;
}
