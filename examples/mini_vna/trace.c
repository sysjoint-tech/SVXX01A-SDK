/* RF calculations, axis scaling, trace preparation and clipped plot drawing. */
#include "ui.h"

#define Z0 50.0f

const int db_steps[] = {0, 10, 5, 2, 1};

float magnitude_db(float power)
{
    return power <= 1e-12f ? -120.0f : 10.0f * log10f(power);
}

float standing_wave(float power)
{
    if (power < 0 || !(power < 1.0f)) return NAN;
    float rho = sqrtf(power);
    return rho < 1 ? (1 + rho) / (1 - rho) : NAN;
}

float phase_deg(float re, float im)
{
    return re == 0 && im == 0 ? NAN : atan2f(im, re) * 57.29577951f;
}

int impedance(float re, float im, float *r, float *x)
{
    float d = (1 - re) * (1 - re) + im * im;
    if (!(d > 1e-12f)) return 0;
    *r = Z0 * (1 - re * re - im * im) / d;
    *x = Z0 * (2 * im) / d;
    return isfinite(*r) && isfinite(*x);
}

static float nice_step(float required)
{
    float step = 0.1f;
    while (10 * step < required)
        step *= 10;
    if (required <= step) return step;
    if (required <= 2 * step) return 2 * step;
    return required <= 5 * step ? 5 * step : 10 * step;
}

static void set_axis(mini_snap_t *sp, float low, float high)
{
    if (sp->format == SMITH) return;
    if (sp->format == PHASE) {
        sp->axis_min = -180;
        sp->axis_max = 180;
    } else if (sp->format == VSWR) {
        sp->axis_min = 1;
        sp->axis_max = 1 + 8 * (sp->scale ? 0.5f : nice_step((high - 1) / 7.5f));
    } else if (sp->scale) {
        sp->axis_max = sp->ref;
        sp->axis_min = sp->ref - 8 * db_steps[sp->scale];
    } else {
        float step = nice_step((high - low) / 6);
        sp->axis_max = (floorf((high + low) / (2 * step) + 0.5f) + 4) * step;
        sp->axis_min = sp->axis_max - step * 8;
    }
}

static int x_at(int i, int count)
{
    return LEFT_EDGE + (i * (RIGHT_EDGE - LEFT_EDGE) + (count - 1) / 2) / (count - 1);
}

/* Host markers insert nonuniform samples into the expanded frequency grid. */
int sample_x(const mini_snap_t *sp, int i)
{
    uint64_t span = sp->stop_hz - sp->start_hz;
    if (!sp->grid_valid || !span || sp->hz[i] < sp->start_hz || sp->hz[i] > sp->stop_hz)
        return x_at(i, sp->count);
    return LEFT_EDGE + (int)(((sp->hz[i] - sp->start_hz) * (RIGHT_EDGE - LEFT_EDGE) + span / 2) / span);
}

static int y_at(const mini_snap_t *sp, float value)
{
    if (value >= sp->axis_max) return TOP_EDGE;
    if (value <= sp->axis_min) return BOTTOM_EDGE;
    return TOP_EDGE +
           (int)((sp->axis_max - value) * (BOTTOM_EDGE - TOP_EDGE) / (sp->axis_max - sp->axis_min) + 0.5f);
}

/* Keep the full frame so a narrow feature between two screen pixels still
 * participates in the trace, peak search, and exact marker readout. */
void prepare_trace(mini_snap_t *sp, const mini_snap_t *prev)
{
    /* Only this worker publishes s_latest. Reuse the last point results
     * between batches, including the 64-bit frequency-to-pixel conversion. */
    int reuse = sp->point_mode && prev->point_mode && sp->count == prev->count &&
                sp->ch == prev->ch && sp->format == prev->format &&
                sp->grid_valid == prev->grid_valid && sp->start_hz == prev->start_hz &&
                sp->stop_hz == prev->stop_hz;
    float low = 0, high = 0;
    for (int i = 0; i < sp->count; ++i) {
        float re = sp->xy[i][0], im = sp->xy[i][1];
        if (reuse && (!sp->grid_valid || sp->hz[i] == prev->hz[i]) &&
            !memcmp(sp->xy[i], prev->xy[i], sizeof(sp->xy[i]))) {
            sp->pt[i] = prev->pt[i];
            if (sp->pt[i].x < 0) continue;
            sp->value[i] = prev->value[i];
        } else {
            float power = re * re + im * im;
            sp->pt[i].x = -1;
            if (!isfinite(power)) continue;
            float v = sp->format == PHASE  ? phase_deg(re, im)
                      : sp->format == VSWR ? standing_wave(power)
                                           : magnitude_db(power);
            if (!isfinite(v)) continue;
            if (sp->format == SMITH) {
                /* Do not project active/out-of-circle samples onto the unit circle. */
                if (power > 1.000001f) continue;
                sp->pt[i].x = (int)(SMITH_X + SMITH_R * re + 0.5f);
                sp->pt[i].y = (int)(SMITH_Y - SMITH_R * im + 0.5f);
            } else {
                sp->pt[i].x = sample_x(sp, i);
            }
            sp->value[i] = v;
        }
        float v = sp->value[i];
        if (!sp->valid || v < low) low = v;
        if (!sp->valid || v > high) high = v;
        sp->valid = 1;
    }
    set_axis(sp, low, high);
    if (sp->format == SMITH) return;
    int same_axis = reuse && sp->axis_min == prev->axis_min && sp->axis_max == prev->axis_max;
    for (int i = 0; i < sp->count; ++i) {
        if (sp->pt[i].x < 0) continue;
        sp->pt[i].y = same_axis && prev->pt[i].x >= 0 && sp->value[i] == prev->value[i]
                          ? prev->pt[i].y : y_at(sp, sp->value[i]);
    }
}

int find_extreme(const mini_snap_t *sp, int direction)
{
    int best = -1;
    for (int i = 0; i < sp->count; ++i) {
        if (sp->pt[i].x < 0) continue;
        if (best < 0 || (direction < 0 ? sp->value[i] < sp->value[best] : sp->value[i] > sp->value[best]))
            best = i;
    }
    return best;
}

/* The contiguous matched band around the S11 dip, or the passband around
 * the S21 peak. Do not bridge missing data or assume an edge at the limit. */
bandwidth_t measure_band(const mini_snap_t *sp)
{
    bandwidth_t band = {0};
    if (!sp->valid || sp->format != LOG_MAG || !sp->grid_valid || sp->point_mode ||
        sp->start_hz >= sp->stop_hz)
        return band;
    int sign = sp->ch ? 1 : -1;
    int peak = find_extreme(sp, sign);
    if (peak < 0) return band;
    band.threshold = sp->ch ? sp->value[peak] - 3.0f : -10.0f;
    if (sign * (sp->value[peak] - band.threshold) <= 0) return band;
    for (int side = 0; side < 2; ++side) {
        int step = side ? 1 : -1;
        int i = peak;
        for (;;) {
            int j = i + step;
            if (j < 0 || j >= sp->count || sp->pt[j].x < 0) return band;
            if (sign * (sp->value[j] - band.threshold) <= 0) {
                int lo = side ? i : j, hi = lo + 1;
                if (sp->hz[hi] <= sp->hz[lo]) return band;
                double f = ((double)band.threshold - sp->value[lo]) / ((double)sp->value[hi] - sp->value[lo]);
                band.edge[side] = sp->hz[lo] + (uint64_t)(f * (sp->hz[hi] - sp->hz[lo]) + 0.5);
                break;
            }
            i = j;
        }
    }
    band.valid = band.edge[1] > band.edge[0];
    return band;
}

int has_value(const mini_snap_t *sp, int i)
{
    return i >= 0 && i < sp->count && sp->pt[i].x >= 0;
}

void scale_text(const mini_snap_t *sp, char *buf, size_t size)
{
    if (sp->format == SMITH)
        snprintf(buf, size, "Z0 50 Ohm");
    else if (sp->format == PHASE)
        snprintf(buf, size, "45 deg/div");
    else if (!sp->scale)
        snprintf(buf, size, "Auto");
    else if (sp->format == VSWR)
        snprintf(buf, size, "0.5 /div");
    else
        snprintf(buf, size, "%d dB/div", db_steps[sp->scale]);
}

static void draw_grid(const mini_snap_t *sp)
{
    int w = RIGHT_EDGE - LEFT_EDGE, h = BOTTOM_EDGE - TOP_EDGE;
    box(LEFT_EDGE, TOP_EDGE, w + 1, h + 1, 0, PLOT);
    for (int i = 0; i <= 10; ++i)
        box(LEFT_EDGE + w * i / 10, TOP_EDGE, 1, h + 1, 0, i % 5 ? GRID : RULE);
    for (int i = 0; i <= 8; ++i) {
        int y = TOP_EDGE + (h * i + 4) / 8;
        float v = sp->axis_max - (sp->axis_max - sp->axis_min) * i / 8;
        box(LEFT_EDGE, y, w + 1, 1, 0, fabsf(v) < 0.001f ? 0x3c566c : GRID);
        if (clip.x1 >= LEFT_EDGE) continue;
        char text[24];
        decimal(text, sizeof(text), v, sp->axis_max - sp->axis_min < 8 ? 1 : 0);
        if (sp->format == VSWR && sp->axis_max > 10001 && i < 8) strcpy(text, ">10k");
        label(1, y, 58, RIGHT, 16, MUTED, text);
    }
}

/* Normalized Smith grid. Sample constant-r and constant-x contours once
 * at startup, using Gamma = (z - 1)/(z + 1). */
#define SMITH_STEPS 64
static lv_point_t smith_lines[16][SMITH_STEPS + 1];
void init_smith(void)
{
    static const float levels[] = {0, 0.2f, 0.5f, 1, 2, 5};
    for (int j = 0; j < COUNT(smith_lines); ++j) {
        for (int k = 0; k <= SMITH_STEPS; ++k) {
            float re = 1, im = 0;
            if (j < 6) {
                float angle = k * (6.283185307f / SMITH_STEPS);
                re = (levels[j] + cosf(angle)) / (1 + levels[j]);
                im = sinf(angle) / (1 + levels[j]);
            } else if (k < SMITH_STEPS) {
                float x = levels[1 + (j - 6) / 2] * (j % 2 ? -1 : 1);
                float r1 = (float)SMITH_STEPS / (SMITH_STEPS - k);
                float d = r1 * r1 + x * x;
                re = 1 - 2 * r1 / d;
                im = 2 * x / d;
            }
            smith_lines[j][k] =
                (lv_point_t){(int)(SMITH_X + re * SMITH_R + 0.5f), (int)(SMITH_Y - im * SMITH_R + 0.5f)};
        }
    }
}

static void draw_smith(const mini_snap_t *sp)
{
    int r = SMITH_R, x = SMITH_X, y = SMITH_Y;
    box(x - r, y - r, 2 * r + 1, 2 * r + 1, r, PLOT);
    for (int j = 0; j < COUNT(smith_lines); ++j) {
        lv_point_t *p = smith_lines[j];
        for (int k = 1; k <= SMITH_STEPS; ++k)
            line(p[k - 1].x, p[k - 1].y, p[k].x, p[k].y, 1, j ? 0x304458 : 0x607d93);
    }
    line(x - r, y, x + r, y, 1, 0x607d93);
    label(x - r - 82, y, 74, RIGHT, 16, MUTED, "Short");
    label(x + r + 8, y, 65, LEFT, 16, MUTED, "Open");
    label(20, y - 40, 160, LEFT, 16, MUTED, "Resistance");
    label(20, y + 20, 160, LEFT, 16, MUTED, "Reactance");
    label(s_w - 150, y - 40, 134, LEFT, 16, MUTED, "VSWR");
    label(s_w - 150, y + 20, 134, LEFT, 16, MUTED, "Phase");
    float resistance = NAN, reactance = NAN, swr = NAN, phase = NAN;
    int m = active_marker_index();
    if (has_value(sp, m)) {
        float a = sp->xy[m][0], b = sp->xy[m][1];
        impedance(a, b, &resistance, &reactance);
        swr = standing_wave(a * a + b * b);
        phase = phase_deg(a, b);
    }
    float metrics[] = {resistance, reactance, swr, phase};
    static const char *const unit[] = {"Ohm", "Ohm", "", "deg"};
    for (int j = 0; j < 4; ++j) {
        char val[24], text[40];
        decimal(val, sizeof(val), metrics[j], 2);
        snprintf(text, sizeof(text), "%s %s", val, unit[j]);
        label(j < 2 ? 20 : s_w - 150, y - 14 + 60 * (j % 2), 142, LEFT, 20, TEXT, text);
    }
}

void draw_trace(const mini_snap_t *sp)
{
    int smith = sp->format == SMITH;
    if (smith)
        draw_smith(sp);
    else
        draw_grid(sp);
    lv_area_t mask = clip;
    lv_area_t bounds = {LEFT_EDGE, TOP_EDGE, RIGHT_EDGE, BOTTOM_EDGE};
    if (!lv_area_intersect(&clip, &mask, &bounds)) {
        clip = mask;
        return;
    }
    int color = sp->ch ? GREEN : CYAN;
    if (bandwidth_visible() && sp->band.valid && sp->band.threshold >= sp->axis_min &&
        sp->band.threshold <= sp->axis_max) {
        int y = y_at(sp, sp->band.threshold);
        uint64_t span = sp->stop_hz - sp->start_hz;
        int edge[2];
        for (int i = 0; i < 2; ++i) {
            edge[i] = LEFT_EDGE +
                      (int)(((sp->band.edge[i] - sp->start_hz) * (RIGHT_EDGE - LEFT_EDGE) + span / 2) / span);
            box(edge[i] - 1, y - 6, 3, 13, 0, GREEN);
        }
        line(edge[0], y, edge[1], y, 2, GREEN);
    }
    for (int i = 0; i < sp->count; ++i) {
        if (!has_value(sp, i)) continue;
        lv_point_t p = sp->pt[i];
        if (i == 0 || !has_value(sp, i - 1) ||
            (sp->format == PHASE && fabsf(sp->value[i] - sp->value[i - 1]) > 180)) {
            box(p.x, p.y, 2, 2, 0, color);
            continue;
        }
        lv_point_t q = sp->pt[i - 1];
        if (p.x != q.x || p.y != q.y) line(q.x, q.y, p.x, p.y, 2, color);
    }
    draw_markers(sp);
    clip = mask;
}
