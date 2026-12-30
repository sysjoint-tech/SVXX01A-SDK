#include "vna_sdk.h"

/* MSH diagnostics only. Keep application behavior independent of logging. */
#ifdef APP_DEBUG_LOG
#define APP_LOG(...) rt_kprintf(__VA_ARGS__)
#else
#define APP_LOG(...) ((void)0)
#endif

static lv_obj_t *s_win = RT_NULL;
static volatile int s_exit_requested = 0;

/* Request exit on any long press. */
static int on_key(uint32_t key_id, uint32_t event_id, void *user)
{
    (void)key_id;
    (void)user;
    if (event_id == APP_KEY_EVENT_LONG)   /* long press */
    {
        s_exit_requested = 1;
        return 1;        /* Nonzero consumes the event. */
    }
    return 0;
}

static int s_key_handler;

static void on_close(lv_obj_t *btn, lv_event_t event)
{
    (void)btn;
    if (event == LV_EVENT_CLICKED)
        s_exit_requested = 1;
}

int main(int argc, char **argv)
{
    lv_obj_t *label = RT_NULL;
    lv_obj_t *close_btn = RT_NULL;
    (void)argc;
    (void)argv;
    s_key_handler = app_input_add_key_handler(on_key, RT_NULL);
    if (s_key_handler <= 0)
    {
        APP_LOG("Key registration failed: %d\n", s_key_handler);
        return -1;
    }

    if (rt_mutex_take(mutex_lvgl, RT_WAITING_FOREVER) != RT_EOK)
        return -1;
    s_win = lv_win_create(lv_scr_act(), RT_NULL);
    if (s_win)
    {
        lv_obj_set_size(s_win, 320, 120);
        lv_obj_align(s_win, RT_NULL, LV_ALIGN_CENTER, 0, 0);
        lv_win_set_title(s_win, "My First App");
        close_btn = lv_win_add_btn(s_win, LV_SYMBOL_CLOSE);
        if (close_btn)
            lv_obj_set_event_cb(close_btn, on_close);
        label = lv_label_create(lv_win_get_content(s_win), RT_NULL);
        if (label)
        {
            lv_label_set_text(label, "Hello, VNA SDK!");
            lv_obj_align(label, RT_NULL, LV_ALIGN_CENTER, 0, 0);
        }
    }
    rt_mutex_release(mutex_lvgl);
    if (!label || !close_btn)
        return -1;

    APP_LOG("Hello VNA SDK!\n");
    while (!s_exit_requested && !app_elf_stop_requested())
        rt_thread_mdelay(50);
    return 0;
}

void app_exit(void)
{
    if (s_key_handler > 0)
    {
        app_input_remove_key_handler(s_key_handler);
        s_key_handler = 0;
    }
    if (s_win)
    {
        rt_mutex_take(mutex_lvgl, RT_WAITING_FOREVER);
        lv_obj_del(s_win);
        s_win = RT_NULL;
        rt_mutex_release(mutex_lvgl);
    }
    APP_LOG("Bye.\n");
}
