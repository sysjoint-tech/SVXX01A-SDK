/* Mini VNA lifecycle. Build with: python tools/sdk.py build examples/mini_vna */
#include "ui.h"

#define INPUT_POLL_MS 12

/* app_cal_start builds hidden LVGL labels on this thread. A FreeType
 * cache miss can use 16 KiB just for the rasterizer's temporary pool. */
#define WORKER_STACK_BYTES (64u * 1024u)

static rt_thread_t s_worker = RT_NULL;
rt_mq_t s_cmd_mq = RT_NULL;
rt_mutex_t s_snap_mtx = RT_NULL;
rt_sem_t s_worker_exit_sem = RT_NULL;
volatile int s_worker_stop = 0;
volatile int s_exit_req = 0;
volatile int s_busy_cmd = 0; /* Show the current command while it runs. */

static int s_key_handler_id = -1;

static void stop_worker_once(void)
{
    if (!s_worker) return;
    s_worker_stop = 1;
    post_cmd(CMD_NONE);
    /* Never delete a worker while it might be holding a HAL or file lock. */
    while (rt_sem_take(s_worker_exit_sem, rt_tick_from_millisecond(5000)) != RT_EOK)
        rt_kprintf("[mini_vna] Waiting for the worker to exit.\n");
    s_worker = RT_NULL;
}

static void cleanup_ui_and_os(void)
{
    /* Stop the worker before unloading. */
    stop_worker_once();
    stop_subscriptions();
    restore_host_refresh();

    /* Remove the key handler. */
    if (s_key_handler_id >= 0) {
        app_input_remove_key_handler(s_key_handler_id);
        s_key_handler_id = -1;
    }
    if (finish_calibration()) restore_vna_cfg_once();
    destroy_ui();

    /* Release OS objects. */
    if (s_cmd_mq != RT_NULL) {
        rt_mq_delete(s_cmd_mq);
        s_cmd_mq = RT_NULL;
    }
    if (s_snap_mtx != RT_NULL) {
        rt_mutex_delete(s_snap_mtx);
        s_snap_mtx = RT_NULL;
    }
    if (s_worker_exit_sem != RT_NULL) {
        rt_sem_delete(s_worker_exit_sem);
        s_worker_exit_sem = RT_NULL;
    }
}

int module_init(void)
{
    return 0;
}

int main(int argc, char **argv)
{
    uint32_t last_rtc_ms = 0;
    (void)argc;
    (void)argv;

    s_cmd_mq = rt_mq_create("mvmq", sizeof(request_t), 16, RT_IPC_FLAG_FIFO);
    s_snap_mtx = rt_mutex_create("mvmx", RT_IPC_FLAG_FIFO);
    s_worker_exit_sem = rt_sem_create("mvse", 0, RT_IPC_FLAG_FIFO);
    if (s_cmd_mq == RT_NULL || s_snap_mtx == RT_NULL || s_worker_exit_sem == RT_NULL) {
        rt_kprintf("[mini_vna] OS object creation failed.\n");
        return -1;
    }

    if (save_vna_cfg() != 0) return -1;

    if (build_ui() != 0) {
        rt_kprintf("[mini_vna] LVGL window creation failed.\n");
        return -1;
    }

    /* The full-screen view covers the host chart. The Sweep menu can re-enable it.
     * Run at the key task's priority, below the GUI and acquisition tasks. */
    app_chart_set_refresh_enable(0);
    s_worker = rt_thread_create("mvwk", worker_thread_entry, RT_NULL, WORKER_STACK_BYTES, 30, 10);
    if (s_worker == RT_NULL) {
        rt_kprintf("[mini_vna] Worker creation failed.\n");
        return -1;
    }

    if (rt_thread_startup(s_worker) != RT_EOK) {
        rt_thread_delete(s_worker);
        s_worker = RT_NULL;
        rt_kprintf("[mini_vna] Worker startup failed.\n");
        return -1;
    }
    s_key_handler_id = app_input_add_key_handler(mini_vna_key_cb, RT_NULL);
    rt_kprintf("[mini_vna] mvwk stack=%u bytes.\n", (unsigned)WORKER_STACK_BYTES);
    if (s_key_handler_id < 0) rt_kprintf("[mini_vna] Panel keys unavailable. Use touch controls.\n");
    rt_kprintf("[mini_vna] CTRL: single sweep. LEFT/RIGHT: move marker, double-click min/max. FN: toggle "
               "sweep. Hold CTRL/FN to exit.\n");

    last_rtc_ms = rt_tick_get_millisecond() - 1000u; /* Poll the RTC immediately. */
    while (!s_exit_req && !app_elf_stop_requested()) {
        uint32_t now_ms;

        rt_thread_mdelay(INPUT_POLL_MS);
        if (s_exit_req) break;

        now_ms = rt_tick_get_millisecond();
        int poll_clock = (uint32_t)(now_ms - last_rtc_ms) >= 1000u;
        if (poll_clock) last_rtc_ms = now_ms;
        refresh_panel(now_ms, poll_clock);
    }

    s_busy_cmd = 0;
    return 0;
}

void app_exit(void)
{
    s_exit_req = 1;
    s_worker_stop = 1;
    cleanup_ui_and_os();
}
