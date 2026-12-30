/* Marker input, peak tracking, zoom, readouts and cursor drawing. */
#include "ui.h"

#define MARKER_RADIUS 4

static const char *const formats[] = {"Log Mag", "Phase", "VSWR", "Smith Z"};
static const char *const units[] = {"dB", "deg", "", "dB"};

static volatile int s_marker[2], s_active, s_marker_count = VNA_SWEEP_MIN_POINTS;
static volatile int s_find_extreme;
/* Delta reads M2 against M1, so s_delta implies s_second. */
static int s_second, s_delta, s_track;

static int s_bandwidth;
static struct {
    int action, active;
    uint64_t start, stop;
} marker_target;

static const int marker_color[] = {GOLD, PINK};

/* A nonzero target is the requested index plus one. Only the UI commits
 * positions, so a key cannot move a marker halfway through a draw. */
static volatile int s_key_target[2];

void init_markers(void)
{
    s_marker[0] = s_marker_count / 2;
    s_marker[1] = s_marker_count * 3 / 4;
}

int active_marker_index(void)
{
    return s_marker[s_active];
}

int bandwidth_visible(void)
{
    return s_bandwidth;
}

static int marker_from_x(int x, int count)
{
    int span = RIGHT_EDGE - LEFT_EDGE;
    return (clamp(x - LEFT_EDGE, 0, span) * (count - 1) + span / 2) / span;
}

static int closest_sample(const mini_snap_t *sp, int x, int y)
{
    if (sp->count < 2) return -1;
    if (sp->format != SMITH) {
        if (!sp->grid_valid || sp->start_hz == sp->stop_hz) return marker_from_x(x, sp->count);
        if (x <= LEFT_EDGE) return 0;
        if (x >= RIGHT_EDGE) return sp->count - 1;
        int lo = 0, hi = sp->count - 1;
        while (hi - lo > 1) {
            int mid = (lo + hi) / 2;
            if (sample_x(sp, mid) < x)
                lo = mid;
            else
                hi = mid;
        }
        return x - sample_x(sp, lo) < sample_x(sp, hi) - x ? lo : hi;
    }
    int best = -1, distance = 0;
    for (int i = 0; i < sp->count; ++i) {
        if (!has_value(sp, i)) continue;
        int dx = sp->pt[i].x - x, dy = sp->pt[i].y - y;
        int d = dx * dx + dy * dy;
        if (best < 0 || d < distance) {
            best = i;
            distance = d;
        }
    }
    return best;
}

/* The two markers share the same frame. Invalid data never becomes a zero. */
static void marker_text(const mini_snap_t *sp, int i, char *freq, char *value)
{
    strcpy(freq, "--");
    strcpy(value, "--");
    if (sp->grid_valid && i < sp->count) mhz_text(freq, 24, sp->hz[i]);
    if (has_value(sp, i)) decimal(value, 24, sp->value[i], sp->format == PHASE ? 2 : 3);
}

void detail_text(const mini_snap_t *sp, char *buf, size_t size)
{
    int i = s_marker[s_active];
    char a[24], b[24], c[24], d[24];
    if (s_bandwidth) {
        if (!sp->band.valid) {
            snprintf(buf, size, "BW unavailable. Check the threshold and both band edges.");
            return;
        }
        mhz_text(a, sizeof(a), sp->band.edge[0]);
        mhz_text(b, sizeof(b), sp->band.edge[1]);
        mhz_text(c, sizeof(c), sp->band.edge[1] - sp->band.edge[0]);
        snprintf(buf, size, "%s BW  %s MHz     Low  %s MHz     High  %s MHz", sp->ch ? "-3 dB" : "-10 dB", c,
                 a, b);
        return;
    }
    if (s_delta) {
        int m = s_marker[0], n = s_marker[1];
        if (!sp->grid_valid || !has_value(sp, m) || !has_value(sp, n)) {
            snprintf(buf, size, "M2 - M1      Waiting for both marker values");
            return;
        }
        int64_t df = (int64_t)sp->hz[n] - (int64_t)sp->hz[m];
        mhz_text(a, sizeof(a), (uint64_t)(df < 0 ? -df : df));
        float delta = sp->value[n] - sp->value[m];
        if (sp->format == PHASE) {
            if (delta > 180) delta -= 360;
            if (delta < -180) delta += 360;
        }
        decimal(b, sizeof(b), delta, 3);
        snprintf(buf, size, "M2 - M1       %s%s MHz        %s %s", df < 0 ? "-" : "+", a, b,
                 units[sp->format]);
        return;
    }
    if (!has_value(sp, i)) {
        snprintf(buf, size, "Move the marker to a valid sample");
        return;
    }
    float re = sp->xy[i][0], im = sp->xy[i][1], power = re * re + im * im;
    decimal(a, sizeof(a), phase_deg(re, im), 2);
    if (sp->ch) {
        decimal(b, sizeof(b), magnitude_db(power), 3);
        decimal(c, sizeof(c), sqrtf(power), 3);
        snprintf(buf, size, "S21    %s dB       Phase  %s deg       Linear  %s", b, a, c);
    } else {
        float r, x;
        decimal(b, sizeof(b), standing_wave(power), 3);
        if (impedance(re, im, &r, &x)) {
            decimal(c, sizeof(c), r, 2);
            decimal(d, sizeof(d), fabsf(x), 2);
            snprintf(buf, size, "Z  %s %c j%s Ohm       SWR  %s       Phase  %s deg", c, x < 0 ? '-' : '+', d,
                     b, a);
        } else
            snprintf(buf, size, "Z  --       SWR  %s       Phase  %s deg", b, a);
    }
}

int marker_col(void)
{
    return s_w * 35 / 100;
}

void draw_legend(const mini_snap_t *sp)
{
    char text[80], freq[24], value[24];
    int width = marker_col(), slot = (s_w - width) / 2, color = sp->ch ? GREEN : CYAN;
    box(16, 55, 4, 36, 2, color);
    label(29, 62, 50, LEFT, 20, color, sp->ch ? "S21" : "S11");
    label(82, 62, 99, LEFT, 18, TEXT, formats[sp->format]);
    scale_text(sp, text, sizeof(text));
    label(177, 62, width - 184, LEFT, 16, MUTED, text);
    snprintf(text, sizeof(text), "%d pts   %s   %dx   -%d dBm", sp->sweep_points, IFBW_LABELS[sp->ifbw],
             sp->avg, sp->power);
    label(29, 86, width - 34, LEFT, 16, MUTED, text);
    for (int k = 0; k < 2; ++k) {
        int x = width + k * slot;
        box(x, 54, 1, 40, 0, RULE);
        if (k && !s_second) {
            label(x + 18, 73, slot - 26, LEFT, 18, MUTED, "+  Add marker M2");
            continue;
        }
        int active = k == s_active;
        if (active) box(x + 12, 57, 36, 30, 5, marker_color[k]);
        label(x + 12, 72, 36, CENTER, 16, active ? BG : marker_color[k], k ? "M2" : "M1");
        marker_text(sp, s_marker[k], freq, value);
        if (sp->point_mode && s_marker[k] < sp->count)
            snprintf(text, sizeof(text), "#%d  %s MHz", s_marker[k] + 1, freq);
        else
            snprintf(text, sizeof(text), "%s MHz", freq);
        label(x + 58, 62, slot - 62, LEFT, 16, MUTED, text);
        snprintf(text, sizeof(text), "%s %s%s", value, units[sp->format],
                 active && s_track ? (s_track < 0 ? "  MIN" : "  MAX") : "");
        label(x + 58, 85, slot - 62, LEFT, 20, marker_color[k], text);
    }
}

void draw_markers(const mini_snap_t *sp)
{
    int smith = sp->format == SMITH;
    /* Inactive cursor first. Clamp only the glyph, never the sample index. */
    for (int t = 0; t < 2; ++t) {
        int k = t ? s_active : !s_active;
        if (k && !s_second) continue;
        int m = s_marker[k], col = marker_color[k];
        if (m >= sp->count) continue;
        int x = smith ? sp->pt[m].x : sample_x(sp, m);
        if (!smith) {
            for (int y = TOP_EDGE; y < BOTTOM_EDGE; y += 9)
                box(x, y, 1, 5, 0, col);
        }
        if (!has_value(sp, m)) continue;
        int r = MARKER_RADIUS + 1;
        x = clamp(x, LEFT_EDGE + r, RIGHT_EDGE - r);
        int y = clamp(sp->pt[m].y, TOP_EDGE + r, BOTTOM_EDGE - r);
        box(x - r, y - r, 2 * r + 1, 2 * r + 1, r, BG);
        box(x - r + 1, y - r + 1, 2 * r - 1, 2 * r - 1, r, col);
        if (k != s_active) box(x - 2, y - 2, 5, 5, 3, BG);
        int tx = x + 34 > RIGHT_EDGE ? x - 32 : x + 9;
        label(tx, y < TOP_EDGE + 22 ? y + 14 : y - 13, 24, LEFT, 16, col, k ? "M2" : "M1");
    }
}

void select_marker(int which)
{
    if (which) s_second = 1;
    s_bandwidth = 0;
    s_active = which;
    s_track = 0;
}

/* The M2 slot in the legend is its own toggle: add, select, then remove. */
void toggle_second_marker(void)
{
    if (!s_second || !s_active) {
        select_marker(1);
        return;
    }
    /* Delta cannot outlive M2, and a queued key move has no marker left. */
    s_second = 0;
    s_delta = 0;
    s_key_target[1] = 0;
    select_marker(0);
}

/* Delta is a mode of its own. It adds M2 when the legend has not, and
 * switching it off leaves M2 in place. */
static void toggle_delta(void)
{
    if (s_delta) {
        s_delta = 0;
        return;
    }
    if (!s_second) select_marker(1);
    s_delta = 1;
}

void marker_range(int between, int zoom)
{
    const mini_snap_t *sp = &s_ui_snap;
    int m = s_marker[s_active];
    if (!sp->grid_valid || !has_value(sp, m)) {
        notice("Wait for a valid marker frequency");
        return;
    }
    uint64_t a = sp->hz[m], b;
    if (between) {
        int other = s_marker[!s_active];
        if (!s_second || !has_value(sp, other)) {
            notice("Set M1 and M2 first");
            return;
        }
        b = sp->hz[other];
        if (a > b) {
            uint64_t t = a;
            a = b;
            b = t;
        }
    } else {
        uint64_t span = (sp->stop_hz - sp->start_hz) / (zoom ? 2 : 1);
        if (span < 1000 || a < MIN_HZ + span / 2 || a - span / 2 + span > max_hz()) {
            notice("Cannot center this span here. Set a smaller span.");
            return;
        }
        a -= span / 2;
        b = a + span;
    }
    if (b - a < 1000) {
        notice("Minimum span is 1 kHz");
        return;
    }
    if (post_request((request_t){CMD_RANGE, a, b})) {
        s_track = 0;
        marker_target.action = between ? 2 : 1;
        marker_target.active = s_active;
        marker_target.start = a;
        marker_target.stop = b;
    }
}

void marker_menu_value(int row, char *buf, const mini_snap_t *sp)
{
    if (row == 0) strcpy(buf, s_active ? "M2" : "M1");
    if (row == 1) strcpy(buf, s_delta ? "On" : "Off");
    if (row == 4) strcpy(buf, s_track < 0 ? "Min" : s_track > 0 ? "Max" : "Off");
    if (row == 7) strcpy(buf, s_bandwidth ? "On" : sp->ch ? "-3 dB" : "-10 dB");
}

void marker_menu_select(int row)
{
    switch (row) {
    case 0:
        select_marker(!s_active);
        break;
    case 1:
        toggle_delta();
        break;
    case 2:
    case 3:
        s_track = 0;
        s_find_extreme = row == 2 ? -1 : 1;
        break;
    case 4:
        s_track = s_track == 0 ? -1 : s_track < 0 ? 1 : 0;
        if (s_track) {
            int best = find_extreme(&s_ui_snap, s_track);
            if (best >= 0) s_marker[s_active] = best;
        }
        break;
    case 5:
        marker_range(0, 0);
        break;
    case 6:
        marker_range(1, 0);
        break;
    case 7:
        if (s_ui_snap.format != LOG_MAG || s_ui_snap.point_mode)
            notice("Bandwidth needs Log Mag and Frame refresh");
        else
            s_bandwidth = !s_bandwidth;
        break;
    }
}

static void invalidate_readouts(void)
{
    invalidate_area(marker_col(), 43, s_w - 1, TOP_EDGE - 1);
    invalidate_status();
}

/* Include the dotted cursor and its label on either side of the glyph. */
static void invalidate_cursor(const mini_snap_t *sp, int index)
{
    if (index < 0 || index >= sp->count) return;
    int x = sample_x(sp, index);
    invalidate_area(clamp(x - 40, LEFT_EDGE, RIGHT_EDGE), TOP_EDGE,
                    clamp(x + 40, LEFT_EDGE, RIGHT_EDGE), BOTTOM_EDGE);
}

/* A legend tap can add, remove or activate a marker: both slots, both
 * cursors and the detail line. */
void invalidate_legend(const mini_snap_t *sp)
{
    invalidate_area(marker_col(), 43, s_w - 1, TOP_EDGE - 1);
    invalidate_status();
    if (sp->format == SMITH) {
        invalidate_area(0, TOP_EDGE, s_w - 1, BOTTOM_EDGE);
        return;
    }
    invalidate_cursor(sp, s_marker[0]);
    invalidate_cursor(sp, s_marker[1]);
}

static void invalidate_move(const mini_snap_t *sp, int from, int to)
{
    invalidate_readouts();
    if (sp->format == SMITH) {
        invalidate_area(0, TOP_EDGE, s_w - 1, BOTTOM_EDGE);
    } else {
        invalidate_cursor(sp, from);
        if (from != to) invalidate_cursor(sp, to);
    }
}

void marker_drag(int x, int y)
{
    int m = closest_sample(&s_ui_snap, x, y);
    int old = s_marker[s_active];
    if (m >= 0 && (s_track || old != m || s_key_target[s_active])) {
        s_track = 0;
        s_key_target[s_active] = 0;
        s_marker[s_active] = m;
        invalidate_move(&s_ui_snap, old, m);
    }
}

int marker_key(uint32_t key_id, uint32_t event_id)
{
    /* LONG repeats every driver tick. Traverse a full span in about 3 s. */
    static uint32_t last_repeat;
    static uint32_t last_key;
    if (event_id > APP_KEY_EVENT_LONG) return 1;
    if (event_id == APP_KEY_EVENT_DOUBLE) {
        s_key_target[s_active] = 0;
        s_find_extreme = key_id == APP_KEY_LEFT ? -1 : 1;
        return 1;
    }
    if (event_id == APP_KEY_EVENT_LONG) {
        uint32_t now = rt_tick_get_millisecond();
        if (last_key == key_id && (uint32_t)(now - last_repeat) < 60u) return 1;
        last_repeat = now;
        last_key = key_id;
    } else {
        last_key = 0;
    }
    rt_enter_critical();
    int step = event_id == APP_KEY_EVENT_LONG ? (s_marker_count + 48) / 50 : 1;
    int k = s_active;
    int current = s_key_target[k] ? s_key_target[k] - 1 : s_marker[k];
    int next = current + (key_id == APP_KEY_LEFT ? -step : step);
    s_key_target[k] = clamp(next, 0, s_marker_count - 1) + 1;
    rt_exit_critical();
    return 1;
}

int marker_input_pending(void)
{
    return s_key_target[0] || s_key_target[1] || s_find_extreme;
}

int update_markers(const mini_snap_t *sp, int update, int old_marker[2])
{
    old_marker[0] = s_marker[0];
    old_marker[1] = s_marker[1];
    rt_enter_critical();
    int direction = s_find_extreme, manual = s_key_target[0] || s_key_target[1];
    s_find_extreme = 0;
    for (int k = 0; k < 2; ++k) {
        if (s_key_target[k]) s_marker[k] = s_key_target[k] - 1;
        s_key_target[k] = 0;
    }
    if (sp->count >= 2 && sp->count != s_marker_count) {
        int old = s_marker_count - 1;
        for (int k = 0; k < 2; ++k)
            s_marker[k] = (s_marker[k] * (sp->count - 1) + old / 2) / old;
        s_marker_count = sp->count;
    }
    rt_exit_critical();
    if (sp->format != LOG_MAG || sp->point_mode) s_bandwidth = 0;
    if (marker_target.action && sp->count && marker_target.start == sp->start_hz &&
        marker_target.stop == sp->stop_hz) {
        int k = marker_target.active;
        if (marker_target.action == 1) {
            uint64_t center = sp->start_hz + (sp->stop_hz - sp->start_hz) / 2;
            int i = sp->count / 2;
            if (sp->grid_valid) {
                i = 0;
                while (i + 1 < sp->count && sp->hz[i] + sp->hz[i + 1] < 2 * center)
                    ++i;
            }
            s_marker[k] = i;
        } else {
            int left = s_marker[0] < s_marker[1] ? 0 : 1;
            s_marker[left] = 0;
            s_marker[!left] = sp->count - 1;
        }
        marker_target.action = 0;
    }
    if (manual || direction) s_track = 0;
    if (direction || (s_track && update)) {
        int best = find_extreme(sp, direction ? direction : s_track);
        if (best >= 0)
            s_marker[s_active] = best;
        else if (direction)
            notice("No valid samples");
    }
    return manual || direction;
}

void invalidate_marker_moves(const mini_snap_t *sp, const int old_marker[2], int input)
{
    for (int k = 0; k < 2; ++k)
        if (old_marker[k] != s_marker[k] || (k == s_active && input))
            invalidate_move(sp, old_marker[k], s_marker[k]);
}

void invalidate_marker_data(const mini_snap_t *sp, int first, int last, int axes)
{
    for (int k = 0; k <= s_second; ++k) {
        int m = s_marker[k];
        if (m >= first && m <= last) {
            invalidate_readouts();
            if (!axes && sp->format != SMITH) invalidate_cursor(sp, m);
        }
    }
}
