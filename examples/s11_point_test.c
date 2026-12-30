/* Live S11 log magnitude. Press CTRL or tap Start to toggle acquisition. Hold CTRL or FN to exit.
 * Build from UserSDK: python tools/sdk.py build ./examples/s11_point_test.c
 * Copy out/s11_point_test.elf to the TF card and launch it from the app manager.
 */
#include "vna/vna_api.h"
#include "vna/vna_std.h"
#include "os/os_api.h"
#include "lvgl.h"
#include <math.h>
#include <stdio.h>

#define CHART_N        201
#define DB_MIN         (-100)
#define DB_MAX         0

enum {
    ACT_NONE = 0,
    ACT_TOGGLE_RUN = 1,
    ACT_CLOSE = 2
};

static lv_obj_t *s_win = RT_NULL;
static lv_obj_t *s_close_btn = RT_NULL;
static lv_obj_t *s_chart = RT_NULL;
static lv_obj_t *s_btn = RT_NULL;
static lv_obj_t *s_btn_lbl = RT_NULL;
static lv_obj_t *s_lbl_status = RT_NULL;
static lv_obj_t *s_lbl_info = RT_NULL;
static lv_chart_series_t *s_ser = RT_NULL;

static lv_style_t s_style_win_bg;
static lv_style_t s_style_win_hdr;
static lv_style_t s_style_win_cont;
static lv_style_t s_style_btn;
static lv_style_t s_style_btn_lbl;
static lv_style_t s_style_lbl;
static lv_style_t s_style_lbl_dim;

/* Shared callback and UI state */
static volatile int s_acq_en = 0;
static volatile int s_dirty = 0;
static volatile uint32_t s_cb_count = 0;
static volatile int s_points_last = 0;
static lv_coord_t s_live_vals[CHART_N];
static volatile uint8_t s_live_valid[CHART_N];

static vna_sub_t s_point_sub = 0;
static volatile int s_exit_requested = 0;
static volatile int s_pending_action = ACT_NONE;
static int s_key_handler_id = -1;
static int s_cleaned = 0;

static void ui_lock(void)
{
    if (mutex_lvgl != RT_NULL)
        rt_mutex_take(mutex_lvgl, RT_WAITING_FOREVER);
}

static void ui_unlock(void)
{
    if (mutex_lvgl != RT_NULL)
        rt_mutex_release(mutex_lvgl);
}

/* Do not block, print or call LVGL from the acquisition callback. */
static void s11_point_cb(uint32_t index, uint32_t points,
                         float s11_re, float s11_im,
                         float s21_re, float s21_im, void *user)
{
    (void)s21_re;
    (void)s21_im;
    (void)user;

    if (!s_acq_en || points == 0 || index >= points)
        return;

    int slot = (int)(((int64_t)index * CHART_N) / (int64_t)points);
    if (slot < 0)
        slot = 0;
    if (slot >= CHART_N)
        slot = CHART_N - 1;

    /* S11 magnitude in dB = 20 * log10(abs(S11)). */
    float mag2 = s11_re * s11_re + s11_im * s11_im;
    if (mag2 < 1e-12f)
        mag2 = 1e-12f; /* Clamp at -120 dB to avoid log10(0). */

    float db = 10.0f * log10f(mag2);
    int v = (int)(db + (db >= 0.0f ? 0.5f : -0.5f));
    if (v < DB_MIN)
        v = DB_MIN;
    if (v > DB_MAX)
        v = DB_MAX;

    s_live_vals[slot] = (lv_coord_t)v;
    s_live_valid[slot] = 1;
    s_cb_count++;
    s_points_last = (int)points;
    s_dirty = 1;
}

static void init_styles(void)
{
    lv_style_copy(&s_style_win_bg, &lv_style_plain);
    s_style_win_bg.body.main_color = LV_COLOR_MAKE(0x0b, 0x12, 0x20);
    s_style_win_bg.body.grad_color = LV_COLOR_MAKE(0x0b, 0x12, 0x20);
    s_style_win_bg.body.opa = LV_OPA_COVER;
    s_style_win_bg.body.radius = 8;
    s_style_win_bg.body.border.color = LV_COLOR_MAKE(0x2b, 0x3a, 0x52);
    s_style_win_bg.body.border.width = 1;

    lv_style_copy(&s_style_win_hdr, &lv_style_plain_color);
    s_style_win_hdr.body.main_color = LV_COLOR_MAKE(0x1d, 0x4e, 0x89);
    s_style_win_hdr.body.grad_color = LV_COLOR_MAKE(0x14, 0x36, 0x5d);
    s_style_win_hdr.body.radius = 0;
    s_style_win_hdr.body.padding.top = 4;
    s_style_win_hdr.body.padding.bottom = 4;
    s_style_win_hdr.body.padding.left = 10;
    s_style_win_hdr.body.padding.right = 6;
    s_style_win_hdr.text.color = LV_COLOR_WHITE;
    s_style_win_hdr.text.font = &freetype_font_16;

    lv_style_copy(&s_style_win_cont, &lv_style_plain);
    s_style_win_cont.body.main_color = LV_COLOR_MAKE(0x0b, 0x12, 0x20);
    s_style_win_cont.body.grad_color = LV_COLOR_MAKE(0x0b, 0x12, 0x20);
    s_style_win_cont.body.opa = LV_OPA_COVER;
    s_style_win_cont.body.radius = 0;
    s_style_win_cont.body.padding.left = 6;
    s_style_win_cont.body.padding.right = 6;
    s_style_win_cont.body.padding.top = 4;
    s_style_win_cont.body.padding.bottom = 4;

    lv_style_copy(&s_style_btn, &lv_style_plain_color);
    s_style_btn.body.main_color = LV_COLOR_MAKE(0x0f, 0x76, 0x5e);
    s_style_btn.body.grad_color = LV_COLOR_MAKE(0x0b, 0x59, 0x49);
    s_style_btn.body.radius = 6;
    s_style_btn.body.border.width = 0;

    lv_style_copy(&s_style_btn_lbl, &lv_style_plain);
    s_style_btn_lbl.text.color = LV_COLOR_WHITE;
    s_style_btn_lbl.text.font = &freetype_font_16;

    lv_style_copy(&s_style_lbl, &lv_style_plain);
    s_style_lbl.text.color = LV_COLOR_MAKE(0xe2, 0xe8, 0xf0);
    s_style_lbl.text.font = &freetype_font_16;

    lv_style_copy(&s_style_lbl_dim, &lv_style_plain);
    s_style_lbl_dim.text.color = LV_COLOR_MAKE(0x94, 0xa3, 0xb8);
    s_style_lbl_dim.text.font = &freetype_font_16;
}

static lv_obj_t *make_label(lv_obj_t *parent, lv_coord_t x, lv_coord_t y,
                            const char *text, const lv_style_t *st)
{
    lv_obj_t *l = lv_label_create(parent, RT_NULL);
    if (l != RT_NULL)
    {
        lv_obj_set_pos(l, x, y);
        lv_label_set_text(l, text);
        lv_obj_set_style(l, st);
    }
    return l;
}

static void ui_event_cb(lv_obj_t *obj, lv_event_t event)
{
    if (event != LV_EVENT_CLICKED)
        return;
    if (obj == s_btn)
        s_pending_action = ACT_TOGGLE_RUN;
    else if (obj == s_close_btn)
        s_pending_action = ACT_CLOSE;
}

static int build_ui(void)
{
    int hor = lv_disp_get_hor_res(lv_disp_get_default());
    int ver = lv_disp_get_ver_res(lv_disp_get_default());
    int w = (hor - 24 < 680) ? (hor - 24) : 680;
    int h = (ver - 24 < 440) ? (ver - 24) : 440;
    lv_obj_t *content;

    ui_lock();
    init_styles();

    s_win = lv_win_create(lv_scr_act(), RT_NULL);
    if (s_win == RT_NULL)
    {
        ui_unlock();
        return -1;
    }
    lv_obj_set_size(s_win, w, h);
    lv_obj_align(s_win, RT_NULL, LV_ALIGN_CENTER, 0, 0);
    lv_win_set_title(s_win, "S11 Log Magnitude");
    lv_win_set_btn_size(s_win, 28);
    lv_win_set_style(s_win, LV_WIN_STYLE_BG, &s_style_win_bg);
    lv_win_set_style(s_win, LV_WIN_STYLE_HEADER, &s_style_win_hdr);
    lv_win_set_style(s_win, LV_WIN_STYLE_CONTENT, &s_style_win_cont);
    lv_win_set_drag(s_win, true);

    s_close_btn = lv_win_add_btn(s_win, LV_SYMBOL_CLOSE);
    if (s_close_btn != RT_NULL)
        lv_obj_set_event_cb(s_close_btn, ui_event_cb);

    content = lv_win_get_content(s_win);
    if (content == RT_NULL)
    {
        ui_unlock();
        return -1;
    }

    /* Chart: -100 to 0 dB, 20 dB per division. */
    s_chart = lv_chart_create(content, RT_NULL);
    if (s_chart != RT_NULL)
    {
        lv_obj_set_size(s_chart, w - 44, h - 128);
        lv_obj_set_pos(s_chart, 2, 0);
        lv_chart_set_type(s_chart, LV_CHART_TYPE_LINE);
        lv_chart_set_point_count(s_chart, CHART_N);
        lv_chart_set_range(s_chart, DB_MIN, DB_MAX);
        lv_chart_set_div_line_count(s_chart, 4, 4);
        s_ser = lv_chart_add_series(s_chart, LV_COLOR_MAKE(0x38, 0xbd, 0xf8));
    }

    /* Start button */
    s_btn = lv_btn_create(content, RT_NULL);
    if (s_btn != RT_NULL)
    {
        lv_obj_set_size(s_btn, 164, 38);
        lv_obj_set_pos(s_btn, 2, h - 118);
        lv_obj_set_style(s_btn, &s_style_btn);
        lv_obj_set_event_cb(s_btn, ui_event_cb);

        s_btn_lbl = lv_label_create(s_btn, RT_NULL);
        if (s_btn_lbl != RT_NULL)
        {
            lv_label_set_text(s_btn_lbl, "Start");
            lv_obj_set_style(s_btn_lbl, &s_style_btn_lbl);
            lv_obj_align(s_btn_lbl, s_btn, LV_ALIGN_CENTER, 0, 0);
        }
    }

    s_lbl_status = make_label(content, 176, h - 111, "Idle. Press CTRL or tap Start.", &s_style_lbl);
    s_lbl_info = make_label(content, 2, h - 66,
                            "S11: -100 to 0 dB. CTRL: start/stop. Hold CTRL to exit.",
                            &s_style_lbl_dim);

    ui_unlock();
    return (s_chart != RT_NULL && s_btn != RT_NULL) ? 0 : -1;
}

/* Start and stop from the application thread. */
static int s_resume_pause;
static int s_chart_was_enabled = -1;

static void restore_scan(void)
{
    if (s_chart_was_enabled >= 0)
    {
        app_chart_set_refresh_enable(s_chart_was_enabled);
        s_chart_was_enabled = -1;
    }
    if (s_resume_pause)
    {
        if (vna_sweep_set_run(0) == VNA_OK && vna_sweep_wait_applied(3000) == VNA_OK)
            s_resume_pause = 0;
        else
            rt_kprintf("[s11_test] failed to confirm pause\n");
    }
}

static void start_acquisition(void)
{
    for (int i = 0; i < CHART_N; i++)
    {
        s_live_valid[i] = 0;
        s_live_vals[i] = LV_CHART_POINT_DEF;
    }
    s_cb_count = 0;
    s_dirty = 1;

    {
        int running = 0;
        if (vna_sweep_get_run(&running) != VNA_OK)
            return;
        if (!running)
        {
            if (vna_sweep_set_run(1) != VNA_OK)
                return;
            s_resume_pause = 1;
        }
    }

    s_chart_was_enabled = app_chart_get_refresh_enable();
    app_chart_set_refresh_enable(0);

    if (s_point_sub == 0 &&
        vna_meas_subscribe_point(s11_point_cb, RT_NULL, &s_point_sub) != VNA_OK)
    {
        s_point_sub = 0;
        restore_scan();
        rt_kprintf("[s11_test] subscribe point failed\n");
        return;
    }
    s_acq_en = 1;

    ui_lock();
    if (s_btn_lbl != RT_NULL)
        lv_label_set_text(s_btn_lbl, "Stop");
    if (s_lbl_status != RT_NULL)
        lv_label_set_text(s_lbl_status, "Acquiring...");
    ui_unlock();

    rt_kprintf("[s11_test] start acquisition\n");
}

static void stop_acquisition(void)
{
    s_acq_en = 0;
    if (s_point_sub != 0)
    {
        (void)vna_meas_unsubscribe(s_point_sub);
        s_point_sub = 0;
    }
    restore_scan();

    ui_lock();
    if (s_btn_lbl != RT_NULL)
        lv_label_set_text(s_btn_lbl, "Start");
    if (s_lbl_status != RT_NULL)
        lv_label_set_text(s_lbl_status, "Stopped");
    ui_unlock();

    rt_kprintf("[s11_test] stop acquisition\n");
}

static void refresh_chart_from_points(void)
{
    lv_coord_t tmp[CHART_N];
    char buf[96];
    uint32_t cnt;

    /* Prepare data before locking LVGL. */
    for (int i = 0; i < CHART_N; i++)
        tmp[i] = s_live_valid[i] ? s_live_vals[i] : (lv_coord_t)LV_CHART_POINT_DEF;

    cnt = s_cb_count;

    ui_lock();
    if (s_chart != RT_NULL && s_ser != RT_NULL)
        lv_chart_set_points(s_chart, s_ser, tmp);
    if (s_lbl_status != RT_NULL)
    {
        snprintf(buf, sizeof(buf), "Acquiring    Points: %d    Received: %u",
                 s_points_last, (unsigned int)cnt);
        lv_label_set_text(s_lbl_status, buf);
    }
    ui_unlock();

    s_dirty = 0;
}

static int key_handler(uint32_t key_id, uint32_t event_id, void *user)
{
    (void)user;
    if (event_id == APP_KEY_EVENT_LONG && (key_id == APP_KEY_CTRL || key_id == APP_KEY_FN))
    {
        s_exit_requested = 1;
        return 1;
    }
    if (event_id == APP_KEY_EVENT_CLICK && key_id == APP_KEY_CTRL)
    {
        s_pending_action = ACT_TOGGLE_RUN;
        return 1;
    }
    return 0;
}

static void cleanup_all(void)
{
    if (s_cleaned)
        return;
    s_cleaned = 1;

    s_acq_en = 0;
    if (s_point_sub != 0)
    {
        (void)vna_meas_unsubscribe(s_point_sub);
        s_point_sub = 0;
    }
    restore_scan();

    if (s_key_handler_id >= 0)
    {
        app_input_remove_key_handler(s_key_handler_id);
        s_key_handler_id = -1;
    }

    ui_lock();
    if (s_win != RT_NULL)
    {
        lv_obj_del(s_win);
        s_win = RT_NULL;
    }
    s_chart = RT_NULL;
    s_btn = RT_NULL;
    s_btn_lbl = RT_NULL;
    s_close_btn = RT_NULL;
    s_lbl_status = RT_NULL;
    s_lbl_info = RT_NULL;
    s_ser = RT_NULL;
    ui_unlock();
}

int module_init(void)
{
    return 0;
}

int main(int argc, char **argv)
{
    (void)argc;
    (void)argv;

    s_key_handler_id = app_input_add_key_handler(key_handler, RT_NULL);
    if (build_ui() != 0)
    {
        rt_kprintf("[s11_test] build UI failed\n");
        return -1;
    }

    rt_kprintf("[s11_test] started, click button to acquire S11 logmag\n");

    uint32_t last_stat_tick = 0;
    while (!s_exit_requested && !app_elf_stop_requested())
    {
        rt_thread_mdelay(40);

        int act = s_pending_action;
        if (act != ACT_NONE)
        {
            s_pending_action = ACT_NONE;
            if (act == ACT_CLOSE)
            {
                s_exit_requested = 1;
                break;
            }
            else if (act == ACT_TOGGLE_RUN)
            {
                if (s_acq_en)
                    stop_acquisition();
                else
                    start_acquisition();
            }
        }

        if (s_acq_en && s_dirty)
        {
            refresh_chart_from_points();
        }
        else if (s_acq_en)
        {
            uint32_t now = rt_tick_get_millisecond();
            if ((uint32_t)(now - last_stat_tick) >= 500u)
            {
                last_stat_tick = now;
                char buf[96];
                snprintf(buf, sizeof(buf), "Waiting for points    Received: %u", (unsigned int)s_cb_count);
                ui_lock();
                if (s_lbl_status != RT_NULL)
                    lv_label_set_text(s_lbl_status, buf);
                ui_unlock();
            }
        }
    }

    rt_kprintf("[s11_test] exit cleanly\n");
    return 0;
}

void app_exit(void)
{
    s_exit_requested = 1;
    s_acq_en = 0;
    cleanup_all();
}
