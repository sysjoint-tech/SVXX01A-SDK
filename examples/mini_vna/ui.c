/* LVGL window, drawing primitives, menus and nonblocking refresh. */
#include "ui.h"

static lv_obj_t *s_win;
int s_w, s_h;
static int s_battery = -1, s_charging;
static char s_clock_str[16] = "--:--:--";

/* All view state except the physical keys is accessed with mutex_lvgl held. */
enum { FREQ_MENU, TRACE_MENU, MARK_MENU, SWEEP_MENU, SAVE_MENU, NO_MENU };
enum { TAB_CAL = NO_MENU, TAB_SINGLE, TAB_RUN };

enum { MENU_WIDTH = 266, ROW_H = 44 };

static int s_menu = NO_MENU;
static const char *const tabs[] = {"Frequency", "Trace", "Markers", "Sweep", "Save/Recall", "Cal", "Single", "Hold"};

static const char *const menu_labels[][8] = {
    {"Start / Stop", "Center / Span", "CW frequency", "Zoom at marker", "Full span", "1 - 100 MHz",
     "100 MHz - 1 GHz"},
    {"Channel", "Log magnitude", "Phase", "VSWR", "Smith Z", "Scale", "Ref up", "Ref down"},
    {"Active marker", "Delta M2 - M1", "Find minimum", "Find maximum", "Tracking", "Marker to center",
     "Span M1 to M2", "Bandwidth"},
    {"Points", "IF bandwidth", "Averaging", "Power", "Refresh", "Port extension", "Host display"},
    {"Save CSV", "Save Calibration", "Recall Calibration"}};

char s_notice[96];
static volatile uint32_t s_notice_at;
static volatile int s_notice_timer;
static int s_last_busy;

void ui_lock(void)
{
    if (mutex_lvgl != RT_NULL) rt_mutex_take(mutex_lvgl, RT_WAITING_FOREVER);
}

void ui_unlock(void)
{
    if (mutex_lvgl != RT_NULL) rt_mutex_release(mutex_lvgl);
}

/* Fixed-point text avoids floating printf and 64-bit length modifiers
 * unavailable in the target's newlib-nano. */
void decimal(char *out, size_t size, float v, int digits)
{
    if (!isfinite(v) || fabsf(v) > 999999.0f) {
        snprintf(out, size, "--");
        return;
    }
    int scale = digits == 3 ? 1000 : digits == 2 ? 100 : digits == 1 ? 10 : 1;
    int n = (int)(fabsf(v) * scale + 0.5f);
    const char *sign = n && v < 0 ? "-" : "";
    if (digits)
        snprintf(out, size, "%s%d.%0*d", sign, n / scale, digits, n % scale);
    else
        snprintf(out, size, "%s%d", sign, n);
}

void mhz_text(char *out, size_t size, uint64_t hz)
{
    snprintf(out, size, "%lu.%06lu", (unsigned long)(hz / MHZ), (unsigned long)(hz % MHZ));
    size_t n = strlen(out);
    while (n && out[n - 1] == '0')
        --n;
    if (n && out[n - 1] == '.') --n;
    out[n] = 0;
}

static int menu_rows(void)
{
    if (s_menu == NO_MENU) return 0;
    if (s_menu == SAVE_MENU) return 3;
    if (s_menu == MARK_MENU) return 8;
    if (s_menu != TRACE_MENU) return 7;
    if (s_ui_snap.format == SMITH || s_ui_snap.format == PHASE) return 5;
    return s_ui_snap.format == LOG_MAG ? 8 : 6;
}

static int menu_x(void)
{
    int x = s_menu * s_w / COUNT(tabs);
    return x + MENU_WIDTH > s_w ? s_w - MENU_WIDTH : x;
}

void notice(const char *text)
{
    snprintf(s_notice, sizeof(s_notice), "%s", text);
    s_notice_at = rt_tick_get_millisecond();
    s_notice_timer = 1;
}

int clamp(int value, int low, int high)
{
    return value < low ? low : value > high ? high : value;
}

static void menu_value(int row, char *buf, size_t size)
{
    const mini_snap_t *sp = &s_ui_snap;
    buf[0] = 0;
    if (s_menu == FREQ_MENU) {
        if (row < 3) strcpy(buf, "MHz  >");
        if (row == 3) strcpy(buf, "2x");
        if (row == 4) snprintf(buf, size, "%d MHz", (int)(max_hz() / MHZ));
    } else if (s_menu == TRACE_MENU) {
        if (row == 0)
            strcpy(buf, sp->ch ? "S21" : "S11");
        else if (row == sp->format + 1)
            strcpy(buf, "Active");
        else if (row == 4 || row == 3)
            strcpy(buf, "S11");
        else if (row == 5)
            scale_text(sp, buf, size);
        else if (row >= 6) {
            if (sp->scale)
                snprintf(buf, size, "%d dB", sp->ref);
            else
                strcpy(buf, "--");
        }
    } else if (s_menu == MARK_MENU) {
        marker_menu_value(row, buf, sp);
    } else if (s_menu == SWEEP_MENU) {
        switch (row) {
        case 0:
            snprintf(buf, size, "%d", sp->sweep_points);
            break;
        case 1:
            strcpy(buf, IFBW_LABELS[sp->ifbw]);
            break;
        case 2:
            snprintf(buf, size, "%dx", sp->avg);
            break;
        case 3:
            snprintf(buf, size, "-%d dBm", sp->power);
            break;
        case 4:
            strcpy(buf, sp->point_mode ? "Point" : "Frame");
            break;
        case 5:
            strcpy(buf, sp->port_en ? "On" : "Off");
            break;
        case 6:
            strcpy(buf, sp->host_refresh ? "On" : "Off");
            break;
        }
    }
}

/* One LVGL surface with clipped drawing. The plot needs no framebuffer,
 * temporary label objects or per-frame heap allocations. */

static lv_style_t brush;
lv_area_t clip;

void box(int x, int y, int w, int h, int radius, int color)
{
    lv_area_t a = {x, y, x + w - 1, y + h - 1};
    if (a.x2 < clip.x1 || a.x1 > clip.x2 || a.y2 < clip.y1 || a.y1 > clip.y2) return;
    brush.body.main_color = brush.body.grad_color = lv_color_hex(color);
    brush.body.radius = radius;
    lv_draw_rect(&a, &clip, &brush, LV_OPA_COVER);
}

void line(int x, int y, int x2, int y2, int width, int color)
{
    if ((x + width < clip.x1 && x2 + width < clip.x1) ||
        (x - width > clip.x2 && x2 - width > clip.x2) ||
        (y + width < clip.y1 && y2 + width < clip.y1) ||
        (y - width > clip.y2 && y2 - width > clip.y2)) return;
    lv_point_t a = {x, y}, b = {x2, y2};
    brush.line.width = width;
    brush.line.color = lv_color_hex(color);
    lv_draw_line(&a, &b, &clip, &brush, LV_OPA_COVER);
}

void label(int x, int cy, int w, int align, int px, int color, const char *text)
{
    if (!*text || cy + 18 < clip.y1 || cy - 18 > clip.y2) return;
    const lv_font_t *font = px == 10   ? &freetype_font_10
                            : px == 24   ? &freetype_font_24
                            : px == 20 ? &freetype_font_20
                            : px == 18 ? &freetype_font_18
                                       : &freetype_font_16;
    int h = lv_font_get_line_height(font);
    lv_area_t a = {x, cy - h / 2, x + w - 1, cy - h / 2 + h - 1}, mask;
    if (!lv_area_intersect(&mask, &a, &clip)) return;
    brush.text.font = font;
    brush.text.color = lv_color_hex(color);
    lv_txt_flag_t flag = align == RIGHT    ? LV_TXT_FLAG_RIGHT
                         : align == CENTER ? LV_TXT_FLAG_CENTER
                                           : LV_TXT_FLAG_NONE;
    lv_draw_label(&a, &mask, &brush, LV_OPA_COVER, text, flag | LV_TXT_FLAG_EXPAND, RT_NULL,
                  LV_LABEL_TEXT_SEL_OFF, LV_LABEL_TEXT_SEL_OFF, RT_NULL);
}

static void draw_header(const mini_snap_t *sp)
{
    char text[64];
    box(0, 0, s_w, 43, 0, PANEL);
    box(0, 42, s_w, 1, 0, RULE);
    static const int wave[] = {0, 3, 7, 3, 12, -7, 18, 11, 23, -10, 28, 0, 35, 0};
    for (int j = 2; j < COUNT(wave); j += 2)
        line(14 + wave[j - 2], 21 + wave[j - 1], 14 + wave[j], 21 + wave[j + 1], 2, CYAN);
    label(57, 21, 106, LEFT, 20, TEXT, "miniVNA");
    int single = sp->single_pending || s_last_busy == CMD_SINGLE;
    int col = single ? CYAN : sp->sweep_en ? GREEN : GOLD;
    box(164, 17, 9, 9, 5, col);
    label(181, 21, 78, LEFT, 16, col, single ? "SINGLE" : sp->sweep_en ? "RUN" : "HOLD");
    int cal = (sp->cal_status & VNA_CAL_STATUS_APPLIED) != 0;
    label(264, 21, 94, LEFT, 16,
          sp->cal_busy ? GOLD
          : cal        ? GREEN
                       : MUTED,
          sp->cal_busy ? "CAL BUSY"
          : cal        ? "CAL ON"
                       : "CAL OFF");
    snprintf(text, sizeof(text), "%c %c %c %c", sp->cal_status & CALSTAT_OPEN ? 'O' : '-',
             sp->cal_status & CALSTAT_SHORT ? 'S' : '-', sp->cal_status & CALSTAT_LOAD ? 'L' : '-',
             sp->cal_status & CALSTAT_THRU ? 'T' : '-');
    label(357, 21, 75, LEFT, 16, MUTED, text);
    snprintf(text, sizeof(text), "%s  %d%%", sp->point_mode ? "Point" : "Frame", sp->progress);
    label(445, 21, 112, LEFT, 16, MUTED, text);
    label(s_w - 247, 21, 89, RIGHT, 16, MUTED, s_clock_str);
    int bx = s_w - 138;
    box(bx, 14, 30, 15, 3, MUTED);
    box(bx + 30, 18, 3, 7, 1, MUTED);
    box(bx + 2, 16, 26, 11, 1, PANEL);
    if (s_battery > 0)
        box(bx + 3, 17, (24 * s_battery + 99) / 100, 9, 1, s_charging ? CYAN : s_battery < 20 ? RED : GREEN);
    if (s_battery >= 0)
        snprintf(text, sizeof(text), "%s%d%%", s_charging ? "+" : "", s_battery);
    else
        strcpy(text, "--%");
    label(bx + 39, 21, 57, LEFT, 16, TEXT, text);
    line(s_w - 29, 15, s_w - 16, 28, 2, MUTED);
    line(s_w - 29, 28, s_w - 16, 15, 2, MUTED);
}

void dim_area(const lv_area_t *area, int radius, lv_opa_t opacity)
{
    brush.body.main_color = brush.body.grad_color = lv_color_hex(BG);
    brush.body.radius = radius;
    lv_draw_rect(area, &clip, &brush, opacity);
}

static void draw_footer(const mini_snap_t *sp)
{
    char start[24], stop[24], text[144];
    int y = BOTTOM_EDGE + 21;
    mhz_text(start, sizeof(start), sp->start_hz);
    mhz_text(stop, sizeof(stop), sp->stop_hz);
    snprintf(text, sizeof(text), "Start  %s MHz", start);
    label(LEFT_EDGE, y, 222, LEFT, 16, TEXT, text);
    snprintf(text, sizeof(text), "Stop  %s MHz", stop);
    label(RIGHT_EDGE - 221, y, 222, RIGHT, 16, TEXT, text);
    mhz_text(start, sizeof(start), sp->stop_hz - sp->start_hz);
    snprintf(text, sizeof(text), "Span  %s MHz", start);
    label(LEFT_EDGE + 224, y, RIGHT_EDGE - LEFT_EDGE - 448, CENTER, 16, MUTED,
          sp->start_hz == sp->stop_hz ? "CW" : text);
    box(16, DOCK_Y - 33, s_w - 32, 1, 0, GRID);
    if (s_exit_req)
        strcpy(text, "Restoring settings...");
    else if (s_notice[0])
        strcpy(text, s_notice);
    else if (s_last_busy)
        snprintf(text, sizeof(text), "%s ...", cmd_name(s_last_busy));
    else if (sp->msg[0])
        strcpy(text, sp->msg);
    else
        detail_text(sp, text, sizeof(text));
    label(16, DOCK_Y - 16, s_w - 181, LEFT, 16, s_notice[0] ? GOLD : TEXT, text);
    snprintf(text, sizeof(text), "%s%s", sp->port_en ? "EXT   " : "",
             sp->host_refresh ? "Host on" : "Host off");
    label(s_w - 160, DOCK_Y - 16, 140, RIGHT, 16, MUTED, text);
    box(0, DOCK_Y, s_w, 54, 0, PANEL);
    box(0, DOCK_Y, s_w, 1, 0, RULE);
    for (int i = 0; i < COUNT(tabs); ++i) {
        int x = s_w * i / COUNT(tabs), w = s_w * (i + 1) / COUNT(tabs) - x;
        int open = (i < NO_MENU && s_menu == i) || (i == TAB_CAL && s_cal_dialog);
        int color = open ? CYAN : i == TAB_RUN ? (sp->sweep_en ? GOLD : GREEN) : TEXT;
        if (open) {
            box(x, DOCK_Y, w, 54, 0, FOCUS);
            box(x, DOCK_Y, w, 3, 0, CYAN);
        }
        if (i == SAVE_MENU || i == TAB_SINGLE) box(x, DOCK_Y + 15, 1, 24, 0, RULE);
        label(x, DOCK_Y + 27, w, CENTER, i == SAVE_MENU ? 16 : 18, color,
              i == TAB_RUN && !sp->sweep_en ? "Run" : tabs[i]);
    }
}

static bool design_cb(lv_obj_t *obj, const lv_area_t *mask, lv_design_mode_t mode)
{
    (void)obj;
    if (mode == LV_DESIGN_COVER_CHK) return true;
    if (mode != LV_DESIGN_DRAW_MAIN) return true;
    clip = *mask;
    box(0, 0, s_w, s_h, 0, BG);
    const mini_snap_t *sp = &s_ui_snap;
    if (clip.y1 < 43) draw_header(sp);
    if (clip.y1 < 100 && clip.y2 >= 43) draw_legend(sp);
    if ((clip.y2 >= TOP_EDGE && clip.y1 <= BOTTOM_EDGE) ||
        (clip.x1 < LEFT_EDGE && clip.y2 >= TOP_EDGE - 14 && clip.y1 <= BOTTOM_EDGE + 14))
        draw_trace(sp);
    if (clip.y2 > BOTTOM_EDGE) draw_footer(sp);
    if (s_menu != NO_MENU || editor_visible() || ifbw_visible() || port_dialog_visible() ||
        s_cal_dialog || s_slot_mode) {
        int modal = editor_visible() || ifbw_visible() || port_dialog_visible() || s_cal_dialog || s_slot_mode;
        lv_area_t shade = {0, s_slot_mode ? 0 : 43, s_w - 1, modal ? s_h - 1 : DOCK_Y - 1};
        dim_area(&shade, 0, modal ? LV_OPA_70 : LV_OPA_40);
    }
    if (s_slot_mode) {
        draw_slots();
        return true;
    }
    if (s_menu != NO_MENU) {
        int x = menu_x(), n = menu_rows(), y = DOCK_Y - n * ROW_H;
        box(x, y - 3, MENU_WIDTH, n * ROW_H + 3, 0, RULE);
        box(x + 1, y, MENU_WIDTH - 2, n * ROW_H, 0, PANEL);
        for (int i = 0; i < n; ++i) {
            char text[32];
            menu_value(i, text, sizeof(text));
            int active = s_menu == TRACE_MENU && i == sp->format + 1;
            if (active) box(x + 1, y, MENU_WIDTH - 2, ROW_H, 0, FOCUS);
            label(x + 15, y + 22, s_menu == SAVE_MENU ? MENU_WIDTH - 30 : 142,
                  LEFT, 16, active ? CYAN : TEXT, menu_labels[s_menu][i]);
            label(x + 157, y + 22, MENU_WIDTH - 172, RIGHT, 16, CYAN, text);
            y += ROW_H;
            box(x + 15, y - 1, MENU_WIDTH - 30, 1, 0, RULE);
        }
    }
    if (editor_visible()) draw_editor();
    if (ifbw_visible()) draw_ifbw(sp);
    if (port_dialog_visible()) draw_port_dialog(sp);
    if (s_cal_dialog) draw_calibration(sp);
    return true;
}

static void select_menu_item(int row)
{
    int page = s_menu;
    s_menu = NO_MENU;
    if (page == SAVE_MENU) {
        if (row == 0) post_cmd(CMD_SAVE_CSV);
        else open_slots(row == 1 ? CMD_SAVE_SLOT : CMD_RECALL_SLOT);
    } else if (page == FREQ_MENU) {
        if (row < 3)
            open_editor(row == 0 ? CMD_RANGE : row == 1 ? CMD_CENTER : CMD_CW, 0);
        else if (row == 3)
            marker_range(0, 1);
        else
            post_cmd(CMD_PRESET_FULL + row - 4);
    } else if (page == TRACE_MENU) {
        if (!row)
            post_cmd(CMD_CH_NEXT);
        else if (row <= 4)
            post_request((request_t){CMD_FORMAT, row - 1, 0});
        else {
            s_menu = page;
            if (row == 5)
                post_cmd(CMD_SCALE);
            else if (s_ui_snap.scale)
                post_request((request_t){CMD_REF, row == 6, 0});
            else {
                s_menu = NO_MENU;
                notice("Choose a fixed dB/div scale first");
            }
        }
    } else if (page == MARK_MENU) {
        marker_menu_select(row);
    } else if (page == SWEEP_MENU) {
        if (row == 0 || row == 2 || row == 3)
            open_editor(row == 0 ? CMD_POINTS : row == 2 ? CMD_AVG : CMD_POWER, 0);
        else if (row == 1)
            open_ifbw();
        else if (row == 5)
            open_port_dialog();
        else
            post_cmd(row == 4 ? CMD_POINT_MODE : CMD_HOST_REFRESH);
    }
}

static void click_at(int x, int y)
{
    if (s_slot_mode) {
        slot_click(x, y);
        return;
    }
    if (s_cal_dialog) {
        calibration_click(x, y);
        return;
    }
    if (ifbw_visible()) {
        ifbw_click(x, y);
        return;
    }
    if (port_dialog_visible()) {
        port_click(x, y);
        return;
    }
    if (editor_visible()) {
        editor_click(x, y);
        return;
    }
    if (y < 43 && x >= s_w - 46) {
        s_exit_req = 1;
        return;
    }
    if (y >= DOCK_Y) {
        int item = ((x + 1) * COUNT(tabs) - 1) / s_w;
        if (item < NO_MENU)
            s_menu = s_menu == item ? NO_MENU : item;
        else {
            s_menu = NO_MENU;
            if (item == TAB_CAL) {
                s_notice[0] = 0;
                s_cal_dialog = 1;
            } else
                post_cmd(item == TAB_SINGLE ? CMD_SINGLE : CMD_SWEEP_TOGGLE);
        }
    } else if (s_menu != NO_MENU) {
        int top = DOCK_Y - menu_rows() * ROW_H;
        if (x >= menu_x() && x < menu_x() + MENU_WIDTH && y >= top)
            select_menu_item((y - top) / ROW_H);
        else
            s_menu = NO_MENU;
    } else if (y >= 43 && y < TOP_EDGE) {
        if (x < marker_col())
            s_menu = TRACE_MENU;
        else if (x >= (marker_col() + s_w) / 2)
            toggle_second_marker();
        else
            select_marker(0);
    } else if (y > BOTTOM_EDGE && y < DOCK_Y - 33) {
        open_editor(x > s_w / 3 && x < 2 * s_w / 3 ? CMD_CENTER : CMD_RANGE, x >= 2 * s_w / 3);
    }
}

void invalidate_area(int x1, int y1, int x2, int y2)
{
    lv_area_t area = {x1, y1, x2, y2};
    lv_inv_area(RT_NULL, &area);
}

void invalidate_status(void)
{
    invalidate_area(0, DOCK_Y - 33, s_w - 1, DOCK_Y - 1);
}

/* A tap can only change these layers, and moving a menu or a dialog also
 * moves the shade that dims everything behind it. */
enum { LAYER_EDITOR = 16, LAYER_IFBW = 32, LAYER_PORT = 64, LAYER_CAL = 128, LAYER_SLOT = 256 };

static int layer_state(void)
{
    return s_menu | (editor_visible() ? LAYER_EDITOR : 0) | (ifbw_visible() ? LAYER_IFBW : 0) |
           (port_dialog_visible() ? LAYER_PORT : 0) | (s_cal_dialog ? LAYER_CAL : 0) |
           (s_slot_mode ? LAYER_SLOT : 0);
}

static void invalidate_menu(void)
{
    int x = menu_x(), y = DOCK_Y - menu_rows() * ROW_H;
    invalidate_area(x, y - 3, x + MENU_WIDTH - 1, DOCK_Y - 1);
}

/* Controls act on press, so a tap needs one sampled touch and answers without
 * waiting for the release. Only the rows a tap can change are invalidated:
 * a keypad digit no longer waits behind a full window redraw. */
static void act_on_press(int x, int y)
{
    char notice_before[sizeof(s_notice)];
    int layers = layer_state(), exiting = s_exit_req;
    memcpy(notice_before, s_notice, sizeof(s_notice));
    click_at(x, y);
    int notice_changed = memcmp(notice_before, s_notice, sizeof(s_notice)) != 0;
    lv_area_t area;
    if (s_exit_req && !exiting) {
        invalidate_status();
    } else if (layer_state() != layers) {
        /* Only the file picker dims the header. */
        if ((layer_state() | layers) & LAYER_SLOT)
            lv_obj_invalidate(s_win);
        else
            invalidate_area(0, 43, s_w - 1, s_h - 1);
    } else if (editor_visible()) {
        area = editor_area();
        invalidate_area(area.x1, area.y1, area.x2, area.y2);
    } else if (port_dialog_visible()) {
        area = port_area();
        invalidate_area(area.x1, area.y1, area.x2, area.y2);
    } else if (s_cal_dialog) {
        area = cal_area();
        invalidate_area(area.x1, area.y1, area.x2, area.y2);
    } else if (s_slot_mode) {
        area = slot_area();
        invalidate_area(area.x1, area.y1, area.x2, area.y2);
    } else if (notice_changed) {
        invalidate_status();
    } else if (s_menu == NO_MENU && y >= 43 && y < TOP_EDGE) {
        invalidate_legend(&s_ui_snap);
    }
}

static void panel_event(lv_obj_t *obj, lv_event_t event)
{
    static int dragging;
    (void)obj;
    if (event != LV_EVENT_PRESSED && event != LV_EVENT_PRESSING && event != LV_EVENT_CLICKED &&
        event != LV_EVENT_PRESS_LOST)
        return;
    if (event == LV_EVENT_PRESS_LOST) {
        dragging = 0;
        return;
    }
    lv_indev_t *input = lv_indev_get_act();
    if (!input || lv_indev_get_type(input) != LV_INDEV_TYPE_POINTER) return;
    lv_point_t p;
    lv_indev_get_point(input, &p);
    int x = clamp(p.x, 0, s_w - 1), y = clamp(p.y, 0, s_h - 1);
    if (event == LV_EVENT_PRESSED) {
        dragging = !editor_visible() && !ifbw_visible() && !port_dialog_visible() && !s_cal_dialog &&
                   !s_slot_mode && s_menu == NO_MENU && y >= TOP_EDGE && y <= BOTTOM_EDGE;
        if (dragging)
            marker_drag(x, y);
        else
            act_on_press(x, y);
    } else if (dragging) {
        marker_drag(x, y);
        if (event == LV_EVENT_CLICKED) dragging = 0;
    }
}

/* Never block the panel key callback. */
int mini_vna_key_cb(uint32_t key_id, uint32_t event_id, void *user)
{
    (void)user;
    if (event_id == APP_KEY_EVENT_LONG && (key_id == APP_KEY_CTRL || key_id == APP_KEY_FN)) {
        s_exit_req = 1;
        return 1;
    }
    if (s_cal_dialog || s_slot_mode || ifbw_visible() || port_dialog_visible()) return key_id < APP_KEY_COUNT;
    if (key_id == APP_KEY_LEFT || key_id == APP_KEY_RIGHT) return marker_key(key_id, event_id);
    if (event_id == APP_KEY_EVENT_CLICK) {
        if (key_id == APP_KEY_CTRL) post_cmd(CMD_SINGLE);
        if (key_id == APP_KEY_FN) post_cmd(CMD_SWEEP_TOGGLE);
    }
    return (key_id < APP_KEY_COUNT) ? 1 : 0; /* Consume panel keys to avoid host shortcuts. */
}

int build_ui(void)
{
    ui_lock();
    s_w = lv_disp_get_hor_res(lv_disp_get_default());
    s_h = lv_disp_get_ver_res(lv_disp_get_default());
    if (s_w < 800 || s_h < 480) {
        ui_unlock();
        return -1;
    }
    s_win = lv_obj_create(lv_scr_act(), RT_NULL);
    if (!s_win) {
        ui_unlock();
        return -1;
    }
    lv_style_copy(&brush, &lv_style_plain);
    brush.body.border.width = brush.body.shadow.width = 0;
    brush.body.opa = brush.text.opa = brush.line.opa = LV_OPA_COVER;
    brush.text.letter_space = brush.text.line_space = 0;
    init_markers();
    lv_obj_set_size(s_win, s_w, s_h);
    lv_obj_set_pos(s_win, 0, 0);
    lv_obj_set_click(s_win, true);
    /* Keep the gesture on this window even when the pointer crosses another
     * object, so a tap cannot be stolen between press and release. */
    lv_obj_set_protect(s_win, LV_PROTECT_PRESS_LOST);
    lv_obj_set_drag(s_win, false);
    lv_obj_set_design_cb(s_win, design_cb);
    lv_obj_set_event_cb(s_win, panel_event);
    ui_unlock();
    init_smith();
    return 0;
}

void destroy_ui(void)
{
    ui_lock();
    if (s_win != RT_NULL) {
        lv_obj_del(s_win);
        s_win = RT_NULL;
    }
    ui_unlock();
}

/* Compare immutable snapshots outside the GUI lock. Only redraw neighbouring
 * line segments when the axes and frequency grid are unchanged. */
typedef struct {
    int first, last, axes, progress;
} point_damage_t;

static int point_damage(const mini_snap_t *a, const mini_snap_t *b, point_damage_t *damage)
{
    if (!a->point_mode || !b->point_mode || a->count < 2 || a->count != b->count ||
        a->ch != b->ch || a->format != b->format || a->scale != b->scale || a->ref != b->ref ||
        a->grid_valid != b->grid_valid || a->start_hz != b->start_hz || a->stop_hz != b->stop_hz ||
        a->sweep_en != b->sweep_en || a->single_pending != b->single_pending ||
        a->power != b->power || a->avg != b->avg || a->ifbw != b->ifbw ||
        a->port_en != b->port_en || a->host_refresh != b->host_refresh ||
        a->port_points != b->port_points || a->port_status != b->port_status ||
        a->port_reply != b->port_reply || strcmp(a->port_note, b->port_note) ||
        a->cal_status != b->cal_status || a->cal_reply != b->cal_reply ||
        a->cal_busy || b->cal_busy || a->cal_step || b->cal_step || strcmp(a->msg, b->msg) ||
        (a->grid_valid && memcmp(a->hz, b->hz, a->count * sizeof(a->hz[0]))))
        return 0;
    damage->progress = a->progress != b->progress;
    damage->axes = a->axis_min != b->axis_min || a->axis_max != b->axis_max;
    damage->first = a->count;
    damage->last = -1;
    for (int i = 0; i < a->count; ++i) {
        if (memcmp(a->xy[i], b->xy[i], sizeof(a->xy[i])) == 0) continue;
        if (damage->last < 0) damage->first = i;
        damage->last = i;
    }
    return 1;
}

static void invalidate_points(const mini_snap_t *sp, const point_damage_t *damage)
{
    if (damage->progress) invalidate_area(445, 0, 556, 42);
    if (damage->axes) {
        invalidate_area(0, 43, s_w - 1, BOTTOM_EDGE + 14);
    } else if (damage->last >= 0) {
        if (sp->format == SMITH) {
            invalidate_area(0, TOP_EDGE, s_w - 1, BOTTOM_EDGE);
        } else {
            int lo = damage->first ? damage->first - 1 : 0;
            int hi = damage->last + 1 < sp->count ? damage->last + 1 : sp->count - 1;
            invalidate_area(clamp(sample_x(sp, lo) - 3, LEFT_EDGE, RIGHT_EDGE), TOP_EDGE,
                            clamp(sample_x(sp, hi) + 3, LEFT_EDGE, RIGHT_EDGE), BOTTOM_EDGE);
        }
    }
    invalidate_marker_data(sp, damage->first, damage->last, damage->axes);
}

void refresh_panel(uint32_t now, int poll_clock)
{
    static rtc_data_t rv;
    static int charging, battery, rtc_ok, clock_pending;
    char notice_before[sizeof(s_notice)];
    memcpy(notice_before, s_notice, sizeof(s_notice));
    if (poll_clock) {
        battery = app_battery_get(&charging);
        rtc_ok = app_rtc_get(&rv) == 0;
        clock_pending = 1;
    }
    poll_clock = clock_pending;
    if (!poll_clock && !s_snapshot_pending && !marker_input_pending() && !s_queue_full && s_last_busy == s_busy_cmd &&
        !(s_notice_timer && (int32_t)(now - s_notice_at) >= (int32_t)STATUS_MS))
        return;

    point_damage_t damage = {0};
    int update = s_snapshot_pending && rt_mutex_take(s_snap_mtx, 0) == RT_EOK;
    int partial = update && !s_slot_mode && point_damage(s_display, s_latest, &damage);
    if (mutex_lvgl != RT_NULL && rt_mutex_take(mutex_lvgl, 0) != RT_EOK) {
        if (update) rt_mutex_release(s_snap_mtx);
        return; /* Leave all input, clock and data notifications pending. */
    }
    if (poll_clock) {
        clock_pending = 0;
        s_battery = battery;
        s_charging = charging;
        if (rtc_ok)
            snprintf(s_clock_str, sizeof(s_clock_str), "%02u:%02u:%02u", (unsigned)rv.houres,
                     (unsigned)rv.minute, (unsigned)rv.sec);
    }
    int busy = s_busy_cmd;
    int busy_changed = s_last_busy != busy;
    int slot_reply = 0;
    s_last_busy = busy;
    if (update) {
        slot_reply = storage_reply(s_latest);
        calibration_reply(s_latest);
        port_reply(s_latest);
        commit_snapshot();
    }
    const mini_snap_t *sp = &s_ui_snap;
    int old_marker[2];
    int input = update_markers(sp, update, old_marker);
    rt_enter_critical();
    int full = s_queue_full;
    s_queue_full = 0;
    rt_exit_critical();
    if (full) notice("Queue full. Please retry.");
    /* A touch event can post a notice after this tick was sampled. */
    if (s_notice_timer && (int32_t)(now - s_notice_at) >= (int32_t)STATUS_MS) {
        s_notice[0] = 0;
        s_notice_timer = 0;
    }
    int notice_changed = memcmp(notice_before, s_notice, sizeof(s_notice)) != 0;
    lv_area_t area;
    if (s_slot_mode) {
        if (slot_reply) lv_obj_invalidate(s_win);
    } else if (update && !partial) {
        lv_obj_invalidate(s_win); /* New data or geometry: redraw every row. */
    } else {
        if (busy_changed || poll_clock) invalidate_area(0, 0, s_w - 1, 42);
        if (busy_changed || notice_changed) invalidate_status();
        if (notice_changed && port_dialog_visible()) {
            area = port_area();
            invalidate_area(area.x1, area.y1, area.x2, area.y2);
        }
        if ((notice_changed || (poll_clock && s_cal_wait_reply)) && s_cal_dialog) {
            area = cal_area();
            invalidate_area(area.x1, area.y1, area.x2, area.y2);
        }
        if (partial) invalidate_points(sp, &damage);
        invalidate_marker_moves(sp, old_marker, input);
        if (input && s_menu != NO_MENU) invalidate_menu();
    }
    ui_unlock();
}