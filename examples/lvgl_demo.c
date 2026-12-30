/* LVGL widgets, charts and tables. LEFT/RIGHT switch tabs, CTRL counts. Hold CTRL or FN to exit.
 * Build from UserSDK: python tools/sdk.py build ./examples/lvgl_demo.c
 * Copy out/lvgl_demo.elf to the TF card and launch it from the app manager.
 */
#include "os/os_api.h"
#include "lvgl.h"
/* Use the SDK types and fonts without changing instrument settings. */
#include "vna/vna_api.h"

#define CHART_N 64
#define MAX_BTN_MAP 16

enum {
    ACT_NONE = 0,
    ACT_COUNT_INC,     /* Increment counter */
    ACT_TOGGLE_SW,     /* Toggle switch and LED */
    ACT_RESET_UI,      /* Reset demo */
    ACT_CLOSE          /* Close window */
};

static lv_obj_t *s_win = RT_NULL;
static lv_obj_t *s_tabview = RT_NULL;
static lv_obj_t *s_lbl_stat = RT_NULL;
static lv_obj_t *s_lbl_click = RT_NULL;
static lv_obj_t *s_bar = RT_NULL;
static lv_obj_t *s_arc = RT_NULL;
static lv_obj_t *s_led = RT_NULL;
static lv_obj_t *s_sw = RT_NULL;
static lv_obj_t *s_chart = RT_NULL;
static lv_obj_t *s_table = RT_NULL;
static lv_style_t s_style_bg, s_style_hdr, s_style_content;
static lv_style_t s_style_lbl_title, s_style_lbl_text, s_style_lbl_hint;
static lv_style_t s_style_btn, s_style_btn_lbl, s_style_bar_ind;

static struct {
    lv_obj_t *obj;
    int action;
} s_btn_map[MAX_BTN_MAP];
static int s_btn_count = 0;

static lv_chart_series_t *s_ser1 = RT_NULL;
static lv_chart_series_t *s_ser2 = RT_NULL;
static lv_coord_t *s_wave1 = RT_NULL; /* Allocate on the system heap. */
static lv_coord_t *s_wave2 = RT_NULL;

static volatile int s_exit_requested = 0;
static volatile int s_pending_action = ACT_NONE;
static volatile uint32_t s_last_key = 0xFFFFFFFFu;
static int s_key_handler_id = -1;

static int s_click_count = 0;
static int s_sw_state = 0;
static int s_phase = 0;
static lv_coord_t s_bar_val = 0;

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

static void init_styles(void)
{
    lv_style_copy(&s_style_bg, &lv_style_plain);
    s_style_bg.body.main_color = LV_COLOR_MAKE(0x0f, 0x17, 0x2a);
    s_style_bg.body.grad_color = LV_COLOR_MAKE(0x0f, 0x17, 0x2a);
    s_style_bg.body.opa = LV_OPA_COVER;
    s_style_bg.body.radius = 8;
    s_style_bg.body.border.color = LV_COLOR_MAKE(0x33, 0x41, 0x55);
    s_style_bg.body.border.width = 1;
    s_style_bg.body.padding.left = 0;
    s_style_bg.body.padding.right = 0;
    s_style_bg.body.padding.top = 0;
    s_style_bg.body.padding.bottom = 0;
    s_style_bg.body.padding.inner = 0;

    lv_style_copy(&s_style_hdr, &lv_style_plain_color);
    s_style_hdr.body.main_color = LV_COLOR_MAKE(0x1e, 0x29, 0x3b);
    s_style_hdr.body.grad_color = LV_COLOR_MAKE(0x0f, 0x6e, 0x8c);
    s_style_hdr.body.radius = 0;
    s_style_hdr.body.padding.top = 4;
    s_style_hdr.body.padding.bottom = 4;
    s_style_hdr.body.padding.left = 10;
    s_style_hdr.body.padding.right = 6;
    s_style_hdr.text.color = LV_COLOR_WHITE;
    s_style_hdr.text.font = &freetype_font_24;

    lv_style_copy(&s_style_content, &lv_style_plain);
    s_style_content.body.main_color = LV_COLOR_MAKE(0x0f, 0x17, 0x2a);
    s_style_content.body.grad_color = LV_COLOR_MAKE(0x0f, 0x17, 0x2a);
    s_style_content.body.opa = LV_OPA_COVER;
    s_style_content.body.radius = 0;
    s_style_content.body.padding.left = 4;
    s_style_content.body.padding.right = 4;
    s_style_content.body.padding.top = 4;
    s_style_content.body.padding.bottom = 4;
    s_style_content.body.padding.inner = 2;

    lv_style_copy(&s_style_lbl_title, &lv_style_plain);
    s_style_lbl_title.text.color = LV_COLOR_WHITE;
    s_style_lbl_title.text.font = &freetype_font_24;

    lv_style_copy(&s_style_lbl_text, &lv_style_plain);
    s_style_lbl_text.text.color = LV_COLOR_MAKE(0xe2, 0xe8, 0xf0);
    s_style_lbl_text.text.font = &freetype_font_16;

    lv_style_copy(&s_style_lbl_hint, &lv_style_plain);
    s_style_lbl_hint.text.color = LV_COLOR_MAKE(0x94, 0xa3, 0xb8);
    s_style_lbl_hint.text.font = &freetype_font_16;

    lv_style_copy(&s_style_btn, &lv_style_plain_color);
    s_style_btn.body.main_color = LV_COLOR_MAKE(0x0f, 0x6e, 0x8c);
    s_style_btn.body.grad_color = LV_COLOR_MAKE(0x15, 0x5e, 0x75);
    s_style_btn.body.radius = 6;
    s_style_btn.body.border.width = 0;
    s_style_btn.body.padding.left = 0;
    s_style_btn.body.padding.right = 0;
    s_style_btn.body.padding.top = 0;
    s_style_btn.body.padding.bottom = 0;

    lv_style_copy(&s_style_btn_lbl, &lv_style_plain);
    s_style_btn_lbl.text.color = LV_COLOR_WHITE;
    s_style_btn_lbl.text.font = &freetype_font_16;

    lv_style_copy(&s_style_bar_ind, &lv_style_plain_color);
    s_style_bar_ind.body.main_color = LV_COLOR_MAKE(0x22, 0xd3, 0xee);
    s_style_bar_ind.body.grad_color = LV_COLOR_MAKE(0x0e, 0xa5, 0xe9);
    s_style_bar_ind.body.radius = 6;
}

/* Create a button and register its action. */
static lv_obj_t *make_btn(lv_obj_t *parent, int x, int y, int w, int h, const char *text, int action)
{
    lv_obj_t *b = lv_btn_create(parent, RT_NULL);
    lv_obj_t *lbl;
    if (b == RT_NULL)
        return RT_NULL;
    lv_obj_set_size(b, w, h);
    lv_obj_set_pos(b, x, y);
    lv_obj_set_style(b, &s_style_btn);

    lbl = lv_label_create(b, RT_NULL);
    if (lbl != RT_NULL)
    {
        lv_label_set_text(lbl, text);
        lv_obj_set_style(lbl, &s_style_btn_lbl);
        lv_obj_align(lbl, b, LV_ALIGN_CENTER, 0, 0);
    }
    if (s_btn_count < MAX_BTN_MAP)
    {
        s_btn_map[s_btn_count].obj = b;
        s_btn_map[s_btn_count].action = action;
        s_btn_count++;
    }
    return b;
}

/* Record the action here and update widgets in the main loop. */
static void btn_event_cb(lv_obj_t *obj, lv_event_t event)
{
    int i;
    if (event != LV_EVENT_CLICKED)
        return;
    for (i = 0; i < s_btn_count; i++)
    {
        if (s_btn_map[i].obj == obj)
        {
            s_pending_action = s_btn_map[i].action;
            return;
        }
    }
}

static lv_obj_t *make_label(lv_obj_t *parent, int x, int y, const char *text, const lv_style_t *st)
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

static int build_ui(void)
{
    int hor = lv_disp_get_hor_res(lv_disp_get_default());
    int ver = lv_disp_get_ver_res(lv_disp_get_default());
    int w = (hor < 560) ? (hor - 20) : 560;
    int h = (ver < 420) ? (ver - 20) : 420;
    lv_obj_t *content = RT_NULL;
    lv_obj_t *close_btn = RT_NULL;
    lv_obj_t *tab0 = RT_NULL;
    lv_obj_t *tab1 = RT_NULL;
    lv_obj_t *tab2 = RT_NULL;
    lv_obj_t *btn = RT_NULL;

    s_wave1 = (lv_coord_t *)rt_malloc(CHART_N * sizeof(lv_coord_t));
    s_wave2 = (lv_coord_t *)rt_malloc(CHART_N * sizeof(lv_coord_t));
    if (s_wave1 == RT_NULL || s_wave2 == RT_NULL)
        return -1;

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
    lv_win_set_title(s_win, "LVGL Widgets and Charts");
    lv_win_set_btn_size(s_win, 30);
    lv_win_set_style(s_win, LV_WIN_STYLE_BG, &s_style_bg);
    lv_win_set_style(s_win, LV_WIN_STYLE_HEADER, &s_style_hdr);
    lv_win_set_style(s_win, LV_WIN_STYLE_CONTENT, &s_style_content);
    lv_win_set_drag(s_win, true); /* Drag by the title bar. */

    close_btn = lv_win_add_btn(s_win, LV_SYMBOL_CLOSE);
    if (close_btn != RT_NULL)
        lv_obj_set_event_cb(close_btn, btn_event_cb);
    if (close_btn != RT_NULL && s_btn_count < MAX_BTN_MAP)
    {
        s_btn_map[s_btn_count].obj = close_btn;
        s_btn_map[s_btn_count].action = ACT_CLOSE;
        s_btn_count++;
    }

    content = lv_win_get_content(s_win);
    if (content == RT_NULL)
    {
        ui_unlock();
        return -1;
    }

    /* ASCII titles work with the default font. */
    s_tabview = lv_tabview_create(content, RT_NULL);
    if (s_tabview == RT_NULL)
    {
        ui_unlock();
        return -1;
    }
    lv_obj_set_size(s_tabview, w - 24, h - 60);
    lv_obj_set_pos(s_tabview, 0, 0);

    tab0 = lv_tabview_add_tab(s_tabview, "Widgets");
    tab1 = lv_tabview_add_tab(s_tabview, "Chart");
    tab2 = lv_tabview_add_tab(s_tabview, "Table");
    if (tab0 == RT_NULL || tab1 == RT_NULL || tab2 == RT_NULL)
    {
        ui_unlock();
        return -1;
    }

    /* Widgets tab */
    make_label(tab0, 8, 6, "Widgets: progress, arc, buttons, switch and LED", &s_style_lbl_text);

    s_bar = lv_bar_create(tab0, RT_NULL);
    if (s_bar != RT_NULL)
    {
        lv_obj_set_size(s_bar, w - 100, 20);
        lv_obj_set_pos(s_bar, 8, 40);
        lv_bar_set_range(s_bar, 0, 100);
        lv_bar_set_style(s_bar, LV_BAR_STYLE_INDIC, &s_style_bar_ind);
        lv_bar_set_value(s_bar, 0, LV_ANIM_OFF);
    }

    s_arc = lv_arc_create(tab0, RT_NULL);
    if (s_arc != RT_NULL)
    {
        lv_obj_set_pos(s_arc, 12, 70);
        lv_arc_set_angles(s_arc, 0, 120);
    }

    btn = make_btn(tab0, 130, 78, 110, 40, "Count +1", ACT_COUNT_INC);
    if (btn != RT_NULL)
        lv_obj_set_event_cb(btn, btn_event_cb);
    btn = make_btn(tab0, 250, 78, 110, 40, "Toggle", ACT_TOGGLE_SW);
    if (btn != RT_NULL)
        lv_obj_set_event_cb(btn, btn_event_cb);
    btn = make_btn(tab0, 370, 78, 110, 40, "Reset", ACT_RESET_UI);
    if (btn != RT_NULL)
        lv_obj_set_event_cb(btn, btn_event_cb);

    s_sw = lv_sw_create(tab0, RT_NULL);
    if (s_sw != RT_NULL)
    {
        lv_obj_set_size(s_sw, 64, 32);
        lv_obj_set_pos(s_sw, 135, 140);
        lv_sw_off(s_sw, LV_ANIM_OFF);
    }

    s_led = lv_led_create(tab0, RT_NULL);
    if (s_led != RT_NULL)
    {
        lv_obj_set_size(s_led, 28, 28);
        lv_obj_set_pos(s_led, 225, 142);
        lv_led_off(s_led);
    }

    s_lbl_click = make_label(tab0, 8, 190, "Clicks: 0    Switch: Off", &s_style_lbl_text);
    s_lbl_stat = make_label(tab0, 8, 222, "LEFT/RIGHT: tabs    CTRL: count", &s_style_lbl_hint);

    /* Chart tab: two sine waves */
    make_label(tab1, 8, 4, "Two sine waves, updated every 100 ms", &s_style_lbl_text);
    s_chart = lv_chart_create(tab1, RT_NULL);
    if (s_chart != RT_NULL)
    {
        lv_obj_set_size(s_chart, w - 80, h - 150);
        lv_obj_set_pos(s_chart, 8, 34);
        lv_chart_set_type(s_chart, LV_CHART_TYPE_LINE);
        lv_chart_set_point_count(s_chart, CHART_N);
        lv_chart_set_range(s_chart, 0, 100);
        lv_chart_set_div_line_count(s_chart, 3, 5);
        s_ser1 = lv_chart_add_series(s_chart, LV_COLOR_MAKE(0x38, 0xbd, 0xf8));
        s_ser2 = lv_chart_add_series(s_chart, LV_COLOR_MAKE(0xf4, 0x72, 0xb6));
    }

    /* Table tab: ASCII cells */
    s_table = lv_table_create(tab2, RT_NULL);
    if (s_table != RT_NULL)
    {
        lv_obj_set_size(s_table, w - 60, h - 120);
        lv_obj_set_pos(s_table, 8, 10);
        lv_table_set_row_cnt(s_table, 6);
        lv_table_set_col_cnt(s_table, 3);
        lv_table_set_col_width(s_table, 0, 100);
        lv_table_set_col_width(s_table, 1, 130);
        lv_table_set_col_width(s_table, 2, 160);
        lv_table_set_cell_value(s_table, 0, 0, "Index");
        lv_table_set_cell_value(s_table, 0, 1, "Item");
        lv_table_set_cell_value(s_table, 0, 2, "Value");
        lv_table_set_cell_value(s_table, 1, 0, "1");
        lv_table_set_cell_value(s_table, 1, 1, "Clicks");
        lv_table_set_cell_value(s_table, 2, 0, "2");
        lv_table_set_cell_value(s_table, 2, 1, "SW state");
        lv_table_set_cell_value(s_table, 3, 0, "3");
        lv_table_set_cell_value(s_table, 3, 1, "Bar value");
        lv_table_set_cell_value(s_table, 4, 0, "4");
        lv_table_set_cell_value(s_table, 4, 1, "Heap used");
        lv_table_set_cell_value(s_table, 5, 0, "5");
        lv_table_set_cell_value(s_table, 5, 1, "Tick");
    }

    ui_unlock();
    return 0;
}

/* Consume panel events without blocking. */
static int lv_key_handler(uint32_t key_id, uint32_t event_id, void *user)
{
    (void)user;
    if (event_id == APP_KEY_EVENT_LONG && (key_id == APP_KEY_CTRL || key_id == APP_KEY_FN))
    {
        s_exit_requested = 1;
        return 1;
    }
    if (event_id == APP_KEY_EVENT_CLICK && (key_id == APP_KEY_CTRL || key_id == APP_KEY_LEFT || key_id == APP_KEY_RIGHT))
    {
        s_last_key = key_id;
        if (key_id == APP_KEY_CTRL)
            s_pending_action = ACT_COUNT_INC;
        else
            s_pending_action = (key_id == APP_KEY_LEFT) ? 100 : 101; /* 100: previous tab, 101: next tab */
        return 1;
    }
    return 0;
}

static void apply_action(int act)
{
    char buf[96];

    if (act == ACT_NONE)
        return;

    ui_lock();
    switch (act)
    {
    case ACT_CLOSE:
        s_exit_requested = 1;
        break;
    case ACT_COUNT_INC:
        s_click_count++;
        break;
    case ACT_TOGGLE_SW:
        s_sw_state = !s_sw_state;
        if (s_sw != RT_NULL)
        {
            if (s_sw_state)
                lv_sw_on(s_sw, LV_ANIM_OFF);
            else
                lv_sw_off(s_sw, LV_ANIM_OFF);
        }
        if (s_led != RT_NULL)
        {
            if (s_sw_state)
                lv_led_on(s_led);
            else
                lv_led_off(s_led);
        }
        break;
    case ACT_RESET_UI:
        s_click_count = 0;
        s_sw_state = 0;
        s_bar_val = 0;
        if (s_sw != RT_NULL)
            lv_sw_off(s_sw, LV_ANIM_OFF);
        if (s_led != RT_NULL)
            lv_led_off(s_led);
        break;
    case 100: /* Previous tab */
        if (s_tabview != RT_NULL)
        {
            uint16_t cur = lv_tabview_get_tab_act(s_tabview);
            uint16_t cnt = lv_tabview_get_tab_count(s_tabview);
            uint16_t nxt = (cur == 0) ? (cnt - 1) : (uint16_t)(cur - 1);
            lv_tabview_set_tab_act(s_tabview, nxt, LV_ANIM_ON);
        }
        break;
    case 101: /* Next tab */
        if (s_tabview != RT_NULL)
        {
            uint16_t cur = lv_tabview_get_tab_act(s_tabview);
            uint16_t cnt = lv_tabview_get_tab_count(s_tabview);
            uint16_t nxt = (uint16_t)((cur + 1) % cnt);
            lv_tabview_set_tab_act(s_tabview, nxt, LV_ANIM_ON);
        }
        break;
    default:
        break;
    }

    if (s_lbl_click != RT_NULL)
    {
        snprintf(buf, sizeof(buf), "Clicks: %d    Switch: %s", s_click_count, s_sw_state ? "On" : "Off");
        lv_label_set_text(s_lbl_click, buf);
    }
    if (s_lbl_stat != RT_NULL && s_last_key != 0xFFFFFFFFu)
    {
        snprintf(buf, sizeof(buf), "Last key: %u (LEFT=1 RIGHT=2 CTRL=0)", (unsigned int)s_last_key);
        lv_label_set_text(s_lbl_stat, buf);
    }
    ui_unlock();
}

static void periodic_refresh(void)
{
    char cell[32];
    rt_size_t total = 0, used = 0, max_used = 0;
    int i;
    double t;

    s_phase = (s_phase + 4) % 360;
    s_bar_val = (lv_coord_t)((s_bar_val + 2) % 101);

    t = s_phase * 0.01745329252; /* Convert degrees to radians. */
    for (i = 0; i < CHART_N; i++)
    {
        double rad = (double)i * 6.0 * 0.01745329252 + t;
        int v1 = (int)(50.0 + 45.0 * sin(rad));
        int v2 = (int)(50.0 + 35.0 * sin(rad * 1.5 + 1.0));
        if (v1 < 0) v1 = 0;
        if (v1 > 100) v1 = 100;
        if (v2 < 0) v2 = 0;
        if (v2 > 100) v2 = 100;
        s_wave1[i] = (lv_coord_t)v1;
        s_wave2[i] = (lv_coord_t)v2;
    }

    rt_memory_info(&total, &used, &max_used);

    ui_lock();
    if (s_bar != RT_NULL)
        lv_bar_set_value(s_bar, s_bar_val, LV_ANIM_OFF);
    if (s_arc != RT_NULL)
        lv_arc_set_angles(s_arc, 0, (uint16_t)(5 + (int)s_bar_val * 3));
    if (s_chart != RT_NULL && s_ser1 != RT_NULL && s_ser2 != RT_NULL)
    {
        lv_chart_set_points(s_chart, s_ser1, s_wave1);
        lv_chart_set_points(s_chart, s_ser2, s_wave2);
    }
    if (s_table != RT_NULL)
    {
        snprintf(cell, sizeof(cell), "%d", s_click_count);
        lv_table_set_cell_value(s_table, 1, 2, cell);
        snprintf(cell, sizeof(cell), "%d", s_sw_state);
        lv_table_set_cell_value(s_table, 2, 2, cell);
        snprintf(cell, sizeof(cell), "%d", (int)s_bar_val);
        lv_table_set_cell_value(s_table, 3, 2, cell);
        snprintf(cell, sizeof(cell), "%u", (unsigned int)used);
        lv_table_set_cell_value(s_table, 4, 2, cell);
        snprintf(cell, sizeof(cell), "%u", (unsigned int)rt_tick_get());
        lv_table_set_cell_value(s_table, 5, 2, cell);
    }
    ui_unlock();
}

static void cleanup_ui(void)
{
    if (s_key_handler_id >= 0)
    {
        app_input_remove_key_handler(s_key_handler_id);
        s_key_handler_id = -1;
    }
    /* Remove only this application's handler. */

    ui_lock();
    if (s_win != RT_NULL)
    {
        lv_obj_del(s_win); /* Deleting the window also deletes its children. */
        s_win = RT_NULL;
    }
    s_tabview = s_chart = s_table = s_bar = s_arc = s_led = s_sw = RT_NULL;
    s_lbl_stat = s_lbl_click = RT_NULL;
    s_ser1 = s_ser2 = RT_NULL;
    s_btn_count = 0;
    ui_unlock();

    if (s_wave1 != RT_NULL)
    {
        rt_free(s_wave1);
        s_wave1 = RT_NULL;
    }
    if (s_wave2 != RT_NULL)
    {
        rt_free(s_wave2);
        s_wave2 = RT_NULL;
    }
}

int module_init(void)
{
    return 0;
}

int main(int argc, char **argv)
{
    (void)argc;
    (void)argv;

    s_key_handler_id = app_input_add_key_handler(lv_key_handler, RT_NULL);
    if (build_ui() != 0)
    {
        rt_kprintf("[lvgl_demo] UI creation failed\n");
        return -1;
    }

    rt_kprintf("[lvgl_demo] Started. VNA settings are unchanged.\n");
    while (!s_exit_requested && !app_elf_stop_requested())
    {
        int act;
        /* Release mutex_lvgl before sleeping. */
        rt_thread_mdelay(100);

        act = s_pending_action;
        if (act != ACT_NONE)
        {
            s_pending_action = ACT_NONE;
            apply_action(act);
        }
        if (!s_exit_requested)
            periodic_refresh();
    }

    rt_kprintf("[lvgl_demo] Closing the window.\n");
    return 0;
}

void app_exit(void)
{
    s_exit_requested = 1;
    cleanup_ui();
}
