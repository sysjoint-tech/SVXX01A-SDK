/* Run three sweeps and inspect data, traces, markers, port extension and calibration. Press any key to finish early.
 * Build from UserSDK: python tools/sdk.py build ./examples/vna_demo.c
 * Copy out/vna_demo.elf to the TF card and launch it from the app manager.
 */
#include "vna/vna_api.h"
#include "vna/vna_std.h"
#include "os/os_api.h"

static volatile int s_stream_point_cnt = 0;
static volatile int s_stream_last_points = 0;
static volatile int s_data_cb_cnt = 0;
static volatile uint32_t s_data_last_seq = 0;
static volatile uint16_t s_data_last_points = 0;
static vna_sub_t s_data_sub = 0;
static vna_sub_t s_point_sub = 0;
static uint64_t s_freq_cache[SWEEP_POINTS + MARKES_MAX];

static volatile int s_exit_requested = 0;
static int s_key_handler_id = -1;
static int s_cfg_saved = 0;
static int s_cfg_restored = 0;
static vna_sweep_cfg_t s_original_cfg;
static float s_s11[SWEEP_POINTS + MARKES_MAX][2];
static float s_s21[SWEEP_POINTS + MARKES_MAX][2];

/* Only set the exit flag in the key handler. */
static int demo_key_handler(uint32_t key_id, uint32_t event_id, void *user)
{
    (void)key_id;
    (void)event_id;
    (void)user;
    s_exit_requested = 1;
    return 1;
}

/* Count points without blocking the acquisition thread. */
static void point_count_cb(uint32_t index, uint32_t points,
                           float s11_re, float s11_im,
                           float s21_re, float s21_im,
                           void *user)
{
    (void)index;
    (void)s11_re;
    (void)s11_im;
    (void)s21_re;
    (void)s21_im;
    (void)user;
    s_stream_point_cnt++;
    s_stream_last_points = (int)points;
}

/* Data pointers are valid only during the callback. */
static void data_frame_cb(const vna_data_span_t *data, void *user)
{
    (void)user;
    if (data == RT_NULL)
        return;
    s_data_cb_cnt++;
    s_data_last_seq = data->seq;
    s_data_last_points = data->points;
}

static int save_and_apply_cfg(void)
{
    vna_sweep_cfg_t cfg;
    int rc = vna_sweep_get_cfg(&s_original_cfg);
    if (rc != VNA_OK)
        return rc;
    cfg = s_original_cfg;
    cfg.freq_mode = VNA_FREQ_MODE_START_STOP;
    cfg.start_hz = 1000000;
    cfg.stop_hz = 100000000;
    cfg.points = 201;
    cfg.avg_factor = 4;
    cfg.run_enabled = 0;
    rc = vna_sweep_set_cfg(&cfg);
    if (rc != VNA_OK)
        return rc;
    s_cfg_saved = 1;
    return vna_sweep_wait_applied(3000);
}

static void restore_cfg_once(void)
{
    if (s_point_sub != 0)
    {
        (void)vna_meas_unsubscribe(s_point_sub);
        s_point_sub = 0;
    }
    if (s_data_sub != 0)
    {
        (void)vna_meas_unsubscribe(s_data_sub);
        s_data_sub = 0;
    }
    if (s_key_handler_id >= 0)
    {
        app_input_remove_key_handler(s_key_handler_id);
        s_key_handler_id = -1;
    }
    if (s_cfg_saved && !s_cfg_restored)
    {
        if (vna_sweep_set_cfg(&s_original_cfg) == VNA_OK &&
            vna_sweep_wait_applied(3000) == VNA_OK)
            s_cfg_restored = 1;
        else
            rt_kprintf("[vna_demo] Could not confirm sweep settings were restored.\n");
    }
}

/* Split a 64-bit frequency into MHz and kHz for printing. */
static void log_freq(const char *tag, uint64_t hz)
{
    int mhz_i = (int)(hz / 1000000ULL);
    int khz_frac = (int)((hz % 1000000ULL) / 1000ULL);
    int khz = (int)(hz / 1000ULL);
    rt_kprintf("[vna_demo] %s = %d.%03d MHz (%d kHz)\n", tag, mhz_i, khz_frac, khz);
}

static void read_trace_and_marker_summary(int points)
{
    int mid = (points > 0) ? (points / 2) : 0;
    int t;
    int max_idx = SWEEP_POINTS + MARKES_MAX - 1;

    if (points <= 0)
        return;
    if (mid > max_idx)
        mid = max_idx;

    rt_kprintf("---- Trace query (indices 0-%d) ----\n", TRACES_MAX - 1);
    for (t = 0; t < TRACES_MAX; t++)
    {
        char name[40];
        char val_str[64];
        float v;
        name[0] = '\0';
        val_str[0] = '\0';
        if (!app_trace_is_enabled(t))
        {
            rt_kprintf("  trace[%d]: disabled\n", t);
            continue;
        }
        trace_get_name(t, name, (int)sizeof(name));
        app_trace_get_value_string(t, val_str, (int)sizeof(val_str), mid, TRACE_GET_DATA_NOMAL);
        v = app_trace_get_value(t, mid, TRACE_GET_DATA_NOMAL);
        rt_kprintf("  trace[%d] %-12s mid=%d val=%d(x1000) str='%s'\n",
                   t, name, mid, (int)(v * 1000.0f), val_str);
    }

    rt_kprintf("---- Marker query (delta reference = %d) ----\n", app_marker_get_ref());
    {
        int m;
        int shown = 0;
        for (m = 0; m < MARKES_MAX && shown < 4; m++)
        {
            uint64_t mf = 0;
            int m_idx = 0;
            int rc_f = app_marker_get_frequency(m, &mf);
            int rc_i = app_marker_get_index(m, &m_idx);
            if (rc_f == 1 && rc_i == 1)
            {
                float mv = 0.0f;
                app_marker_get_trace_value(m, 0, TRACE_GET_DATA_NOMAL, &mv);
                rt_kprintf("  marker[%d]: idx=%d, freq_kHz=%d, tr0_val_x1000=%d\n",
                           m, m_idx, (int)(mf / 1000ULL), (int)(mv * 1000.0f));
                shown++;
            }
        }
        if (shown == 0)
            rt_kprintf("  No marker with a valid frequency.\n");
    }

    rt_kprintf("---- Port extension ----\n");
    rt_kprintf("  port_ext enable=%d, points=%d\n",
               app_port_extension_get_enable(), app_port_extension_get_points());
}

static void demo_cal_file_parse(int argc, char **argv)
{
    const char *path = (argc > 0 && argv != RT_NULL && argv[0] != RT_NULL && argv[0][0] != '\0')
                       ? argv[0] : "/user/cal.cal";
    uint64_t start_hz = 0, stop_hz = 0;
    uint16_t pts = 0;
    uint8_t st = cal_file_parse((char *)path, &start_hz, &stop_hz, &pts);

    rt_kprintf("---- Read calibration file (%s) ----\n", path);
    rt_kprintf("  status=%u (%s)\n", (unsigned int)st,
               (st == 0) ? "Success" :
               (st == 1) ? "Incompatible version or magic" :
               (st == 2) ? "Incomplete data or missing argument" : "File open/read failed");
    if (st == 0)
    {
        log_freq("cal start", start_hz);
        log_freq("cal stop", stop_hz);
        rt_kprintf("  cal points=%u, current user_cal_stata=0x%x\n",
                   (unsigned int)pts, (unsigned int)user_cal_stata);
    }
    else
    {
        rt_kprintf("  current user_cal_stata=0x%x (parsing does not change settings)\n", (unsigned int)user_cal_stata);
    }
}

static void demo_measure_round(int round_no)
{
    int trc, wrc;
    int points;
    int mid;
    int max_idx = SWEEP_POINTS + MARKES_MAX - 1;
    char status_buf[64];
    uint16_t points_now = 0;
    uint64_t start_hz = 0, stop_hz = 0;
    int running = 0;
    vna_data_info_t dinfo;
    vna_state_t before;

    s_stream_point_cnt = 0;
    s_stream_last_points = 0;
    s_data_cb_cnt = 0;
    s_data_last_seq = 0;
    s_data_last_points = 0;

    rt_kprintf("\n[vna_demo] === Sweep %d ===\n", round_no);
    if (vna_get_state(&before) != VNA_OK || before.running ||
        before.applied_cfg_gen != before.cfg_gen)
    {
        rt_kprintf("  Configuration still changing. Skipping this sweep.\n");
        return;
    }
    trc = vna_meas_trigger_single();
    if (trc != VNA_OK)
    {
        rt_kprintf("[vna_demo] vna_meas_trigger_single failed: %d\n", trc);
        return;
    }

    wrc = vna_meas_wait_data(s_data_sub, 3000);
    (void)vna_sweep_get_points(&points_now);
    points = (int)points_now;
    rt_kprintf("  trigger rc=%d, wait_data rc=%d%s, data_cb=%d(seq=%u,points=%u), points=%d, streamed_cb_count=%d (last_points=%d)\n",
               trc, wrc, (wrc == VNA_ERR_TIMEOUT) ? "(TIMEOUT)" : "",
               s_data_cb_cnt, (unsigned int)s_data_last_seq, (unsigned int)s_data_last_points,
               points, s_stream_point_cnt, s_stream_last_points);
    if (wrc != VNA_OK || points <= 0)
        return;

    if (vna_data_copy_snapshot(&dinfo, s_freq_cache, s_s11, s_s21,
                               SWEEP_POINTS + MARKES_MAX) != VNA_OK ||
        dinfo.data_seq == before.data_seq || dinfo.cfg_gen != before.cfg_gen)
    {
        rt_kprintf("  No new frame for this configuration.\n");
        return;
    }
    points = dinfo.points;
    mid = (int)dinfo.expanded_points / 2;
    if (mid > max_idx)
        mid = max_idx;

    start_hz = dinfo.start_hz;
    stop_hz = dinfo.stop_hz;
    log_freq("sweep start", start_hz);
    log_freq("sweep stop", stop_hz);
    rt_kprintf("  data_info: seq=%u, cfg_gen=%u, points=%u, expanded_points=%u, measured_points=%u\n",
               (unsigned int)dinfo.data_seq, (unsigned int)dinfo.cfg_gen,
               (unsigned int)dinfo.points, (unsigned int)dinfo.expanded_points,
               (unsigned int)dinfo.measured_points);

    log_freq("data freq[mid]", s_freq_cache[mid]);
    rt_kprintf("  S11[mid] raw x1000: %d, %d\n",
               (int)(s_s11[mid][0] * 1000.0f), (int)(s_s11[mid][1] * 1000.0f));
    rt_kprintf("  S21[mid] raw x1000: %d, %d\n",
               (int)(s_s21[mid][0] * 1000.0f), (int)(s_s21[mid][1] * 1000.0f));

    app_trace_get_value_string(0, status_buf, (int)sizeof(status_buf), mid, TRACE_GET_DATA_NOMAL);
    (void)vna_sweep_get_run(&running);
    rt_kprintf("  trace[0] formatted string @mid: '%s', vna_sweep_get_run=%d\n",
               status_buf, running);
    read_trace_and_marker_summary(points);
}

int module_init(void)
{
    return 0;
}

int main(int argc, char **argv)
{
    char model[16];
    int r;
    int atten = 0;
    uint32_t deadline_ms;

    model[0] = '\0';
    get_moudle_name(model);
    rt_kprintf("\n========== vna_demo: sweeps, data, calibration and traces ==========\n");
    (void)vna_sweep_get_atten(&atten);
    rt_kprintf("[vna_demo] Model get_moudle_name='%s', vna_sweep_get_atten=%d (-%d dBm)\n",
               model, atten, atten);

    demo_cal_file_parse(argc, argv);

    s_key_handler_id = app_input_add_key_handler(demo_key_handler, RT_NULL);
    if (save_and_apply_cfg() != VNA_OK)
    {
        rt_kprintf("[vna_demo] Could not confirm pause and sweep settings.\n");
        return -1;
    }
    if (vna_meas_subscribe_data(data_frame_cb, RT_NULL, 0, &s_data_sub) != VNA_OK)
    {
        rt_kprintf("[vna_demo] vna_meas_subscribe_data failed\n");
        return -1;
    }
    if (vna_meas_subscribe_point(point_count_cb, RT_NULL, &s_point_sub) != VNA_OK)
    {
        rt_kprintf("[vna_demo] vna_meas_subscribe_point failed\n");
        return -1;
    }
    for (r = 1; r <= 3; r++)
    {
        if (s_exit_requested || app_elf_stop_requested())
        {
            rt_kprintf("[vna_demo] Panel key detected. Ending measurements.\n");
            break;
        }
        demo_measure_round(r);
        rt_thread_mdelay(200);
    }

    /* Wait up to three seconds for a panel key. */
    rt_kprintf("[vna_demo] Waiting up to 3 seconds. Press any key to exit.\n");
    deadline_ms = rt_tick_get_millisecond() + 3000u;
    while (!s_exit_requested && !app_elf_stop_requested() && !((int32_t)(rt_tick_get_millisecond() - deadline_ms) >= 0))
    {
        rt_thread_mdelay(50);
    }
    if (s_exit_requested)
        rt_kprintf("[vna_demo] Panel key detected. Done.\n");

    return 0;
}

void app_exit(void)
{
    restore_cfg_once();
    rt_kprintf("[vna_demo] app_exit: checking restored settings.\n");
}
