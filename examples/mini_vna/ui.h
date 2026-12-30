#ifndef MINI_VNA_UI_H
#define MINI_VNA_UI_H

#include "mini_vna.h"
#include "lv_draw.h"

#define LEFT_EDGE 68
#define RIGHT_EDGE (s_w - 19)
#define TOP_EDGE 108
#define BOTTOM_EDGE (s_h - 124)
#define DOCK_Y (s_h - 54)
#define SMITH_X (s_w / 2)
#define SMITH_Y ((TOP_EDGE + BOTTOM_EDGE) / 2)
#define SMITH_R ((BOTTOM_EDGE - TOP_EDGE) / 2 - 5)

enum {
    BG = 0x0a111a,
    PANEL = 0x111d2a,
    PLOT = 0x070f18,
    GRID = 0x233647,
    RULE = 0x2a4053,
    TEXT = 0xeaf3fa,
    MUTED = 0x91a8bc,
    CYAN = 0x4cdef2,
    GREEN = 0x4fe1af,
    GOLD = 0xffc154,
    PINK = 0xf692c0,
    FOCUS = 0x183c4b,
    RED = 0xff8070
};

enum { LEFT, CENTER, RIGHT };

/* Drawing helpers run only in the LVGL design callback. The key handler
 * queues input for refresh_panel without blocking the acquisition thread. */
#pragma GCC visibility push(hidden)

/* ui.c */
extern int s_w, s_h;
extern lv_area_t clip;
extern char s_notice[96];
void ui_lock(void);
void ui_unlock(void);
int build_ui(void);
void destroy_ui(void);
int mini_vna_key_cb(uint32_t key_id, uint32_t event_id, void *user);
void refresh_panel(uint32_t now, int poll_clock);
void notice(const char *text);
int clamp(int value, int low, int high);
void decimal(char *out, size_t size, float v, int digits);
void mhz_text(char *out, size_t size, uint64_t hz);
void box(int x, int y, int w, int h, int radius, int color);
void line(int x, int y, int x2, int y2, int width, int color);
void label(int x, int cy, int w, int align, int px, int color, const char *text);
void dim_area(const lv_area_t *area, int radius, lv_opa_t opacity);
void invalidate_area(int x1, int y1, int x2, int y2);
void invalidate_status(void);

/* trace.c */
void scale_text(const mini_snap_t *sp, char *buf, size_t size);
void init_smith(void);
void draw_trace(const mini_snap_t *sp);

/* markers.c */
void init_markers(void);
int active_marker_index(void);
int bandwidth_visible(void);
int marker_col(void);
void draw_legend(const mini_snap_t *sp);
void draw_markers(const mini_snap_t *sp);
void detail_text(const mini_snap_t *sp, char *buf, size_t size);
void marker_menu_value(int row, char *buf, const mini_snap_t *sp);
void marker_menu_select(int row);
void select_marker(int which);
void toggle_second_marker(void);
void marker_range(int between, int zoom);
void marker_drag(int x, int y);
int marker_key(uint32_t key_id, uint32_t event_id);
int marker_input_pending(void);
int update_markers(const mini_snap_t *sp, int update, int old_marker[2]);
void invalidate_marker_moves(const mini_snap_t *sp, const int old_marker[2], int input);
void invalidate_marker_data(const mini_snap_t *sp, int first, int last, int axes);
void invalidate_legend(const mini_snap_t *sp);

/* sweep.c */
void open_editor(int mode, int field);
int editor_visible(void);
void draw_editor(void);
void editor_click(int x, int y);
void open_ifbw(void);
int ifbw_visible(void);
void draw_ifbw(const mini_snap_t *sp);
void ifbw_click(int x, int y);
lv_area_t ifbw_bounds(int i);
lv_area_t editor_area(void);

/* calibration.c */
extern volatile int s_cal_dialog;
extern int s_cal_wait_reply;
void calibration_click(int x, int y);
void calibration_reply(const mini_snap_t *next);
void draw_calibration(const mini_snap_t *sp);
lv_area_t cal_area(void);

/* portext.c */
void open_port_dialog(void);
int port_dialog_visible(void);
void port_reply(const mini_snap_t *next);
void draw_port_dialog(const mini_snap_t *sp);
lv_area_t port_area(void);
void port_click(int x, int y);

/* storage.c */
void open_slots(int mode);
void slot_click(int x, int y);
int storage_reply(const mini_snap_t *next);
void draw_slots(void);
lv_area_t slot_area(void);

#pragma GCC visibility pop

#endif /* MINI_VNA_UI_H */
