/* Sweep configuration, host settings and the frequency editor. */
#include "ui.h"

/* Restore original settings on exit. */
static int s_cfg_saved = 0;
static int s_cfg_restored = 0;
static vna_sweep_cfg_t s_original_cfg;
static int s_old_port_en = 0;

static int s_model_max_mhz = 4400;
static vna_caps_t s_caps;

static int s_old_host_refresh;

const char *const IFBW_LABELS[VNA_IFBW_COUNT] = {"12.5kHz", "6.25kHz", "3.12kHz", "1kHz",
                                                        "300Hz",   "100Hz",   "30Hz"};

int save_vna_cfg(void)
{
    char model[16];
    model[0] = '\0';
    get_moudle_name(model);
    if (strcmp(model, "SV6301A") == 0)
        s_model_max_mhz = 6300;
    else
        s_model_max_mhz = 4400;

    if (vna_get_caps(&s_caps) != VNA_OK || vna_sweep_get_cfg(&s_original_cfg) != VNA_OK) return -1;
    s_old_host_refresh = app_chart_get_refresh_enable();
    s_old_port_en = app_port_extension_get_enable();
    s_cfg_saved = 1;
    s_cfg_restored = 0;
    return 0;
}

/* Input is always MHz. A fractional digit beyond Hz is not silently rounded. */
static int parse_mhz(const char *p, uint64_t *hz)
{
    uint64_t whole = 0;
    unsigned fraction = 0, place = MHZ;
    int dot = 0, digits = 0;
    for (; *p; ++p) {
        if (*p == '.' && !dot) {
            dot = 1;
            continue;
        }
        if (*p < '0' || *p > '9') return 0;
        ++digits;
        if (dot) {
            if (place == 1) return 0;
            place /= 10;
            fraction += (*p - '0') * place;
        } else {
            whole = whole * 10 + (*p - '0');
            if (whole > 6300) return 0;
        }
    }
    *hz = whole * MHZ + fraction;
    return digits != 0;
}

uint64_t max_hz(void)
{
    return (uint64_t)s_model_max_mhz * MHZ;
}

/* Convert both fields at once. Reject, rather than shift, an out-of-band
 * request. Odd spans retain their last Hz at the high end. */
static int resolve_range(request_t req, uint64_t *start, uint64_t *stop)
{
    if (req.a < MIN_HZ || req.a > max_hz() || req.b > max_hz()) return 0;
    if (req.cmd == CMD_CW) {
        *start = *stop = req.a;
        return 1;
    }
    if (req.cmd == CMD_CENTER) {
        if (req.b < 1000 || req.a < MIN_HZ + req.b / 2) return 0;
        *start = req.a - req.b / 2;
        *stop = *start + req.b;
    } else {
        *start = req.a;
        *stop = req.b;
    }
    return *stop <= max_hz() && *stop >= *start + 1000;
}

/* A run/pause change increments cfg_gen even though the samples remain valid.
 * Only accept earlier generations across our own consecutive run switches. */
static uint32_t s_run_first, s_run_last;

int same_measurement(uint32_t gen, uint32_t current)
{
    return gen == current ||
           (current == s_run_last && (uint32_t)(current - gen) <= (uint32_t)(current - s_run_first));
}

int set_run(int enable)
{
    vna_state_t before, after;
    int rc = vna_get_state(&before);
    if (rc != VNA_OK || before.running == (uint32_t)enable) return rc;
    rc = vna_sweep_set_run(enable);
    if (rc == VNA_OK && vna_get_state(&after) == VNA_OK && after.cfg_gen == before.cfg_gen + 1u &&
        after.running == (uint32_t)enable) {
        if (s_run_last != before.cfg_gen) s_run_first = before.cfg_gen;
        s_run_last = after.cfg_gen;
    }
    return rc;
}

int same_sweep_settings(const vna_sweep_cfg_t *a, const vna_sweep_cfg_t *b)
{
    return a->freq_mode == b->freq_mode && a->start_hz == b->start_hz &&
           a->stop_hz == b->stop_hz && a->points == b->points &&
           a->ifbw_index == b->ifbw_index && a->avg_factor == b->avg_factor &&
           a->atten_index == b->atten_index;
}

/* Edit one consistent copy. Changing the port correction also starts a new
 * generation so an uncorrected frame cannot pass the display/export checks. */
int change_setting(request_t req, char *note, size_t size)
{
    int cmd = req.cmd;
    vna_sweep_cfg_t cfg;
    int rc = vna_sweep_get_cfg(&cfg);
    if (rc != VNA_OK) return rc;
    switch (cmd) {
    case CMD_RANGE:
    case CMD_CENTER:
    case CMD_CW:
        if (!resolve_range(req, &cfg.start_hz, &cfg.stop_hz)) return VNA_ERR_RANGE;
        cfg.freq_mode = cmd == CMD_CW       ? VNA_FREQ_MODE_CW
                        : cmd == CMD_CENTER ? VNA_FREQ_MODE_CENTER_SPAN
                                            : VNA_FREQ_MODE_START_STOP;
        snprintf(note, size, "%s updated", cmd_name(cmd));
        break;
    case CMD_PRESET_FULL:
    case CMD_PRESET_LOW:
    case CMD_PRESET_HIGH:
        cfg.freq_mode = VNA_FREQ_MODE_START_STOP;
        cfg.start_hz = cmd == CMD_PRESET_FULL ? 50000u : cmd == CMD_PRESET_LOW ? 1000000u : 100000000u;
        cfg.stop_hz = cmd == CMD_PRESET_FULL  ? (uint64_t)s_model_max_mhz * 1000000u
                      : cmd == CMD_PRESET_LOW ? 100000000u
                                              : 1000000000u;
        snprintf(note, size, "%s selected", cmd_name(cmd));
        break;
    case CMD_POINTS:
        if (req.a < VNA_SWEEP_MIN_POINTS || req.a > VNA_SWEEP_MAX_POINTS) return VNA_ERR_RANGE;
        cfg.points = (uint16_t)req.a;
        snprintf(note, size, "Sweep points: %d", cfg.points);
        break;
    case CMD_IFBW:
        if (req.a >= VNA_IFBW_COUNT) return VNA_ERR_RANGE;
        cfg.ifbw_index = (uint8_t)req.a;
        snprintf(note, size, "IFBW  %s", IFBW_LABELS[cfg.ifbw_index]);
        break;
    case CMD_AVG:
        if (req.a < (uint64_t)VNA_AVG_MIN || req.a > (uint64_t)VNA_AVG_MAX) return VNA_ERR_RANGE;
        cfg.avg_factor = (int32_t)req.a;
        snprintf(note, size, "Averages: %d", (int)cfg.avg_factor);
        break;
    case CMD_POWER:
        if (req.a < s_caps.atten_min || req.a > s_caps.atten_max) return VNA_ERR_RANGE;
        cfg.atten_index = (int32_t)req.a;
        snprintf(note, size, "Power: -%d dBm", (int)cfg.atten_index);
        break;
    default:
        return VNA_ERR_PARAM;
    }
    return commit_sweep_cfg(&cfg, note, size);
}

/* Commit one edited copy. Even an identical commit invalidates the last
 * frame. A paused sweep triggers one measurement so the next frame matches. */
int commit_sweep_cfg(vna_sweep_cfg_t *cfg, char *note, size_t size)
{
    int rc = vna_sweep_set_cfg(cfg);
    if (rc != VNA_OK) {
        if (note) note[0] = 0;
        return rc;
    }
    if (cfg->run_enabled) return VNA_OK;

    /* Reset the point buffer before triggering, never after the first points. */
    rc = vna_sweep_wait_applied(3000);
    vna_state_t state;
    if (rc == VNA_OK) rc = vna_get_state(&state);
    if (rc == VNA_OK && !s_worker_stop) {
        sync_live(state.cfg_gen);
        rc = vna_meas_trigger_single();
    }
    if (rc != VNA_OK && note) snprintf(note, size, "Setting submitted. Retry Single (rc=%d).", rc);
    return rc;
}

void restore_vna_cfg_once(void)
{
    if (!s_cfg_saved || s_cfg_restored) return;
    ui_lock();
    int port_changed = app_port_extension_get_enable() != s_old_port_en;
    int port_failed = port_changed && app_port_extension_set_enable(s_old_port_en) < 0;
    ui_unlock();
    if (port_failed) rt_kprintf("[mini_vna] Could not restore port extension.\n");
    /* Even an identical HAL commit invalidates the last frame on reopen. */
    vna_sweep_cfg_t current;
    if (!port_changed && vna_sweep_get_cfg(&current) == VNA_OK &&
        current.run_enabled == s_original_cfg.run_enabled &&
        same_sweep_settings(&current, &s_original_cfg)) {
        s_cfg_restored = 1;
        return;
    }
    if (vna_sweep_set_cfg(&s_original_cfg) == VNA_OK && vna_sweep_wait_applied(3000) == VNA_OK)
        s_cfg_restored = 1;
    else
        rt_kprintf("[mini_vna] Could not confirm sweep settings were restored.\n");
}

int initial_run_enabled(void)
{
    return s_original_cfg.run_enabled;
}

void restore_host_refresh(void)
{
    if (s_cfg_saved) app_chart_set_refresh_enable(s_old_host_refresh);
}

enum { EDIT_W = 478, EDIT_H = 366, KEY_W = 114, KEY_H = 62, KEY_COLS = 4 };

static struct {
    int mode, field, replace;
    char text[2][14];
    const char *error;
    char message[64];
} edit;

static int edit_is_freq(void)
{
    return edit.mode == CMD_RANGE || edit.mode == CMD_CENTER || edit.mode == CMD_CW;
}

/* Whole numbers only. Six digits stay far below every range limit. */
static int parse_count(const char *p, uint64_t *value)
{
    uint64_t v = 0;
    int digits = 0;
    for (; *p; ++p) {
        if (*p < '0' || *p > '9' || ++digits > 6) return 0;
        v = v * 10 + (uint64_t)(*p - '0');
    }
    *value = v;
    return digits != 0;
}

/* Zero means the editor is not holding a whole-number setting. */
static int setting_range(uint64_t *low, uint64_t *high)
{
    if (edit.mode == CMD_POINTS) {
        *low = VNA_SWEEP_MIN_POINTS;
        *high = VNA_SWEEP_MAX_POINTS;
    } else if (edit.mode == CMD_AVG) {
        *low = VNA_AVG_MIN;
        *high = VNA_AVG_MAX;
    } else if (edit.mode == CMD_POWER) {
        *low = s_caps.atten_min;
        *high = s_caps.atten_max;
    } else
        return 0;
    return 1;
}

/* The front panel and touch driver feed the same UI state. */
static const char *const edit_keys[] = {"7", "8", "9", "Back", "4", "5", "6",      "Clear",
                                        "1", "2", "3", "Next", ".", "0", "Cancel", "Apply"};

void draw_editor(void)
{
    int x = (s_w - EDIT_W) / 2, y = (s_h - EDIT_H) / 2;
    box(x - 1, y - 1, EDIT_W + 2, EDIT_H + 2, 10, RULE);
    box(x, y, EDIT_W, EDIT_H, 10, PANEL);
    int freq = edit_is_freq();
    int count = freq && edit.mode != CMD_CW ? 2 : 1;
    char name[32], value[16], hint[64];
    for (int i = 0; i < count; ++i) {
        int w = EDIT_W / count, left = x + i * w;
        if (freq)
            snprintf(name, sizeof(name), "%s   /   MHz",
                     edit.mode == CMD_CW ? "CW"
                     : edit.mode == CMD_RANGE ? (i ? "Stop" : "Start")
                                             : (i ? "Span" : "Center"));
        else
            strcpy(name, edit.mode == CMD_POINTS ? "Points" : edit.mode == CMD_AVG ? "Averages" : "Power   /   dBm");
        label(left + 18, y + 21, w - 36, LEFT, 16, i == edit.field ? CYAN : MUTED, name);
        snprintf(value, sizeof(value), "%s%s", !freq && edit.mode == CMD_POWER ? "-" : "",
                 edit.text[i][0] ? edit.text[i] : "_");
        label(left + 18, y + 52, w - 36, LEFT, 24, TEXT, value);
        box(left + 14, y + 74, w - 28, 2, 0, i == edit.field ? CYAN : RULE);
    }
    uint64_t low, high;
    if (setting_range(&low, &high))
        snprintf(hint, sizeof(hint), "Enter %lu - %lu", (unsigned long)low, (unsigned long)high);
    else
        strcpy(hint, "Enter MHz   /   Up to 6 decimal places");
    label(x + 15, y + 94, EDIT_W - 30, LEFT, 16, edit.error ? RED : MUTED, edit.error ? edit.error : hint);
    for (int id = 0; id < COUNT(edit_keys); ++id) {
        int left = x + 11 + (id % KEY_COLS) * KEY_W, top = y + 112 + (id / KEY_COLS) * KEY_H;
        box(left, top, KEY_W - 5, KEY_H - 5, 5, id == 15 ? CYAN : id % 4 == 3 ? FOCUS : GRID);
        label(left, top + (KEY_H - 5) / 2, KEY_W - 5, CENTER, 20, id == 15 ? BG : TEXT,
              (id == 11 && count == 1) || (id == 12 && !freq) ? "" : edit_keys[id]);
    }
}

void open_editor(int mode, int field)
{
    const mini_snap_t *sp = &s_ui_snap;
    edit.mode = mode;
    edit.replace = 1;
    edit.field = field;
    edit.error = RT_NULL;
    if (mode == CMD_POINTS)
        snprintf(edit.text[0], sizeof(edit.text[0]), "%d", sp->sweep_points);
    else if (mode == CMD_AVG)
        snprintf(edit.text[0], sizeof(edit.text[0]), "%d", sp->avg);
    else if (mode == CMD_POWER)
        snprintf(edit.text[0], sizeof(edit.text[0]), "%d", sp->power);
    else {
        uint64_t span = sp->stop_hz - sp->start_hz, center = sp->start_hz + span / 2;
        mhz_text(edit.text[0], sizeof(edit.text[0]), mode == CMD_RANGE ? sp->start_hz : center);
        mhz_text(edit.text[1], sizeof(edit.text[1]), mode == CMD_RANGE ? sp->stop_hz : span);
    }
}

void editor_click(int x, int y)
{
    x -= (s_w - EDIT_W) / 2;
    y -= (s_h - EDIT_H) / 2;
    if (x < 0 || x >= EDIT_W || y < 0 || y >= EDIT_H) return;
    if (y < 78) {
        edit.field = edit_is_freq() && edit.mode != CMD_CW && x >= EDIT_W / 2;
        edit.replace = 1;
        edit.error = RT_NULL;
        return;
    }
    x -= 11;
    y -= 112;
    if (x < 0 || x >= KEY_W * KEY_COLS || y < 0 || x % KEY_W >= KEY_W - 5 || y % KEY_H >= KEY_H - 5) return;
    int id = (y / KEY_H) * KEY_COLS + x / KEY_W;
    if (id >= COUNT(edit_keys)) return;
    char *s = edit.text[edit.field];
    size_t len = strlen(s);
    edit.error = RT_NULL;
    switch (id) {
    case 3:
        if (len) s[len - 1] = 0;
        edit.replace = 0;
        break;
    case 7:
        s[0] = 0;
        edit.replace = 0;
        break;
    case 11:
        if (edit_is_freq() && edit.mode != CMD_CW) {
            edit.field ^= 1;
            edit.replace = 1;
        }
        break;
    case 14:
        edit.mode = 0;
        break;
    case 15: {
        request_t req = {edit.mode, 0, 0};
        uint64_t start, stop, low, high;
        if (setting_range(&low, &high)) {
            if (!parse_count(edit.text[0], &req.a) || req.a < low || req.a > high) {
                snprintf(edit.message, sizeof(edit.message), "Enter a whole number from %lu to %lu.",
                         (unsigned long)low, (unsigned long)high);
                edit.error = edit.message;
            } else if (post_request(req))
                edit.mode = 0;
            else
                edit.error = "Queue full. Retry Apply.";
        } else if (!parse_mhz(edit.text[0], &req.a) || (edit.mode != CMD_CW && !parse_mhz(edit.text[1], &req.b))) {
            edit.error = "Invalid MHz value. Check the decimal places.";
        } else if (!resolve_range(req, &start, &stop)) {
            edit.error = s_model_max_mhz == 6300 ? "0.05 - 6300 MHz. Minimum span 0.001 MHz."
                                                 : "0.05 - 4400 MHz. Minimum span 0.001 MHz.";
        } else if (post_request(req))
            edit.mode = 0;
        else
            edit.error = "Queue full. Retry Apply.";
        break;
    }
    default: {
        char digit = edit_keys[id][0];
        if (edit.replace) {
            len = 0;
            s[0] = 0;
            edit.replace = 0;
        }
        if (digit == '.' && (!edit_is_freq() || strchr(s, '.'))) break;
        if (len + 1 < sizeof(edit.text[0])) {
            s[len] = digit;
            s[len + 1] = 0;
        }
        break;
    }
    }
}

int editor_visible(void)
{
    return edit.mode != 0;
}

/* A key press can only change the fields above the keypad. */
lv_area_t editor_area(void)
{
    int x = (s_w - EDIT_W) / 2, y = (s_h - EDIT_H) / 2;
    return (lv_area_t){x - 1, y - 1, x + EDIT_W, y + 111};
}
/* IF bandwidth chooser. One tap selects a band and closes; tapping the
 * active band only closes. Clicks outside the panel are ignored. */
enum { IFBW_PANEL_W = 700, IFBW_PANEL_H = 196, IFBW_TILE_W = 88, IFBW_TILE_H = 60, IFBW_TILE_GAP = 6, IFBW_TILE_Y = 62 };

static int s_ifbw_dialog;

lv_area_t ifbw_bounds(int i)
{
    int x = (s_w - IFBW_PANEL_W) / 2 + 22 + i * (IFBW_TILE_W + IFBW_TILE_GAP);
    int y = (s_h - IFBW_PANEL_H) / 2 + IFBW_TILE_Y;
    return (lv_area_t){x, y, x + IFBW_TILE_W - 1, y + IFBW_TILE_H - 1};
}

void open_ifbw(void)
{
    s_ifbw_dialog = 1;
}

int ifbw_visible(void)
{
    return s_ifbw_dialog;
}

void draw_ifbw(const mini_snap_t *sp)
{
    int x = (s_w - IFBW_PANEL_W) / 2, y = (s_h - IFBW_PANEL_H) / 2;
    box(x - 1, y - 1, IFBW_PANEL_W + 2, IFBW_PANEL_H + 2, 10, RULE);
    box(x, y, IFBW_PANEL_W, IFBW_PANEL_H, 10, PANEL);
    label(x + 22, y + 30, 300, LEFT, 20, TEXT, "IF Bandwidth");
    label(x + IFBW_PANEL_W - 124, y + 30, 102, RIGHT, 18, CYAN, "Cancel");
    for (int i = 0; i < (int)VNA_IFBW_COUNT; ++i) {
        lv_area_t a = ifbw_bounds(i);
        int active = sp->ifbw == i;
        box(a.x1, a.y1, IFBW_TILE_W, IFBW_TILE_H, 5, active ? FOCUS : GRID);
        label(a.x1, a.y1 + IFBW_TILE_H / 2, IFBW_TILE_W, CENTER, 18, active ? CYAN : TEXT, IFBW_LABELS[i]);
        if (active) box(a.x1, a.y2 - 1, IFBW_TILE_W, 2, 0, CYAN);
    }
    label(x + 22, y + 162, IFBW_PANEL_W - 44, LEFT, 16, MUTED,
          "A narrower bandwidth lowers the noise floor and slows the sweep.");
}

void ifbw_click(int x, int y)
{
    int left = (s_w - IFBW_PANEL_W) / 2, top = (s_h - IFBW_PANEL_H) / 2;
    if (x >= left + IFBW_PANEL_W - 124 && x < left + IFBW_PANEL_W - 22 && y >= top && y < top + 56) {
        s_ifbw_dialog = 0;
        return;
    }
    for (int i = 0; i < (int)VNA_IFBW_COUNT; ++i) {
        lv_area_t a = ifbw_bounds(i);
        if (x < a.x1 || x > a.x2 || y < a.y1 || y > a.y2) continue;
        /* The worker validates the index again before it reaches the HAL. */
        if (i == s_ui_snap.ifbw || post_request((request_t){CMD_IFBW, (uint64_t)i, 0})) s_ifbw_dialog = 0;
        return;
    }
}

