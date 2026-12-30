/* HAL callbacks, complete and incremental frames, and worker command dispatch. */
#include "mini_vna.h"

#define POINT_BATCH 5u
#define POINT_MAX_WAIT_MS 240u

#define SINGLE_TIMEOUT_MS 60000u

/* Rotate three buffers. The worker never writes to the displayed buffer.
 * s_latest aliases either the displayed frame or a pending replacement. */
static mini_snap_t s_frames[3];
mini_snap_t *s_display = &s_frames[0], *s_latest = &s_frames[0];
static mini_snap_t *s_scratch = &s_frames[1], *s_spare = &s_frames[2];
volatile int s_snapshot_pending;

volatile int s_queue_full;

static int s_ch_sel, s_format, s_scale, s_ref;

static vna_sub_t s_point_sub, s_grid_sub;

/* The point callback indexes the base grid, without host marker insertions. */
static struct {
    uint64_t hz[VNA_SWEEP_MAX_POINTS];
    uint32_t generation, points;
} s_grid;

static void grid_cb(const vna_data_span_t *frame, void *user)
{
    (void)user;
    if (!frame->freq_hz || frame->points < VNA_SWEEP_MIN_POINTS ||
        frame->points > VNA_SWEEP_MAX_POINTS) return;
    memcpy(s_grid.hz, frame->freq_hz, frame->points * sizeof(s_grid.hz[0]));
    s_grid.generation = frame->cfg_gen;
    s_grid.points = frame->points;
}

static void release_grid(void)
{
    if (s_grid_sub) {
        vna_meas_unsubscribe(s_grid_sub);
        s_grid_sub = 0;
    }
}

/* Acquisition writes only bounded samples. The worker copies them before doing math. */
typedef struct {
    float xy[2][VNA_SWEEP_MAX_POINTS][2];
    uint32_t tag[VNA_SWEEP_MAX_POINTS], epoch, points, received;
    uint32_t updates, completed;
} point_trace_t;
static point_trace_t s_live;
static uint32_t s_seen_updates, s_seen_completed;

static void point_cb(uint32_t i, uint32_t n, float r11, float j11, float r21, float j21, void *user)
{
    (void)user;
    if (n < VNA_SWEEP_MIN_POINTS || n > VNA_SWEEP_MAX_POINTS || i >= n) return;
    if (s_live.points != n) {
        ++s_live.epoch;
        s_live.points = n;
    }
    /* Batch redraws, never samples. Preserve both channels at every index. */
    s_live.received = i + 1;
    s_live.xy[0][i][0] = r11;
    s_live.xy[0][i][1] = j11;
    s_live.xy[1][i][0] = r21;
    s_live.xy[1][i][1] = j21;
    s_live.tag[i] = s_live.epoch;
    ++s_live.updates;
    if (i + 1 == n) ++s_live.completed;
}

void reset_live(void)
{
    rt_enter_critical();
    s_live.points = s_live.received = 0;
    rt_exit_critical();
}

void stop_subscriptions(void)
{
    if (s_point_sub) {
        vna_meas_unsubscribe(s_point_sub);
        s_point_sub = 0;
    }
    release_grid();
}

void reset_acquisition(void)
{
    reset_live();
    s_grid.points = 0;
}

int post_request(request_t request)
{
    if (!s_cmd_mq || (s_exit_req && request.cmd != CMD_NONE)) return 0;
    if (rt_mq_send(s_cmd_mq, &request, sizeof(request)) == RT_EOK) return 1;
    s_queue_full = 1;
    return 0;
}

void post_cmd(int cmd)
{
    post_request((request_t){cmd, 0, 0});
}

const char *cmd_name(int cmd)
{
    switch (cmd) {
    case CMD_SINGLE:
        return "Single";
    case CMD_PRESET_FULL:
        return "Full span";
    case CMD_PRESET_LOW:
        return "1-100 MHz";
    case CMD_PRESET_HIGH:
        return "100 MHz-1 GHz";
    case CMD_POINTS:
        return "Points";
    case CMD_IFBW:
        return "IFBW";
    case CMD_AVG:
        return "Average";
    case CMD_POWER:
        return "Power";
    case CMD_CH_NEXT:
        return "Channel";
    case CMD_SWEEP_TOGGLE:
        return "Sweep";
    case CMD_SAVE_CSV:
        return "Save CSV";
    case CMD_HOST_REFRESH:
        return "Host refresh";
    case CMD_POINT_MODE:
        return "Refresh mode";
    case CMD_PORT_EXT:
        return "Port extension";
    case CMD_PORT_OPEN:
        return "OPEN capture";
    case CMD_RANGE:
        return "Start / Stop";
    case CMD_CENTER:
        return "Center / Span";
    case CMD_CW:
        return "CW";
    case CMD_FORMAT:
        return "Format";
    case CMD_CAL_BEGIN:
    case CMD_CAL_STEP:
    case CMD_LIST_SLOTS:
    case CMD_SAVE_SLOT:
    case CMD_RECALL_SLOT:
    case CMD_CAL_CLOSE:
        return "Calibration";
    default:
        return "Command";
    }
}

int frame_matches(const vna_data_info_t *frame, const vna_state_t *state)
{
    return frame->points >= VNA_SWEEP_MIN_POINTS && frame->points == state->points &&
           frame->expanded_points >= frame->points && frame->expanded_points <= SWEEP_POINTS + MARKES_MAX &&
           frame->start_hz == state->start_hz && frame->stop_hz == state->stop_hz &&
           same_measurement(frame->cfg_gen, state->cfg_gen);
}

void sync_live(uint32_t gen)
{
    static uint32_t previous_gen;
    if (s_point_sub && !same_measurement(previous_gen, gen)) reset_live();
    previous_gen = gen;
}

static uint32_t s_last_collect_ms;

/* The worker never hands the UI pointers into a live firmware buffer. */
static void collect_snapshot(const char *msg_text)
{
    static uint32_t message_time, seq;
    static char message[116];
    mini_snap_t *tmp = s_scratch;
    vna_state_t state = {0};
    vna_sweep_cfg_t cfg = {0};
    vna_data_info_t frame;
    int live = s_point_sub != 0;
    int ready = vna_sweep_get_cfg(&cfg) == VNA_OK && vna_get_state(&state) == VNA_OK &&
                cfg.start_hz == state.start_hz && cfg.stop_hz == state.stop_hz &&
                cfg.points == state.points && cfg.run_enabled == state.running;
    if (ready) sync_live(state.cfg_gen);
    if (ready) cal_poll(&state, &cfg);

    rt_memset(tmp, 0, sizeof(*tmp));
    storage_snapshot(&tmp->files);
    tmp->point_mode = live;
    tmp->host_refresh = app_chart_get_refresh_enable();
    tmp->sweep_points = cfg.points;
    tmp->start_hz = cfg.start_hz;
    tmp->stop_hz = cfg.stop_hz;
    tmp->sweep_en = cfg.run_enabled;
    tmp->single_pending = state.single_pending;
    tmp->power = cfg.atten_index;
    tmp->avg = cfg.avg_factor;
    tmp->ifbw = cfg.ifbw_index < VNA_IFBW_COUNT ? cfg.ifbw_index : VNA_IFBW_MIN;
    tmp->port_en = app_port_extension_get_enable();
    tmp->cal_status = state.cal_status;
    tmp->cal_busy = state.cal_busy;
    cal_snapshot(tmp, &state);
    port_snapshot(tmp);
    tmp->ch = s_ch_sel;
    tmp->format = s_format;
    tmp->scale = s_scale;
    tmp->ref = s_ref;

    /* Calibration frames contain standards, not the connected DUT. */
    ready = ready && !cal_step() && !state.cal_busy;
    if (ready && live) {
        static uint32_t tags[VNA_SWEEP_MAX_POINTS];
        rt_enter_critical();
        s_seen_updates = s_live.updates;
        s_seen_completed = s_live.completed;
        uint32_t epoch = s_live.epoch;
        if (s_live.points && s_live.points == cfg.points) {
            tmp->count = s_live.points;
            tmp->progress = s_live.received * 100 / s_live.points;
            memcpy(tmp->xy, s_live.xy[tmp->ch], tmp->count * sizeof(tmp->xy[0]));
            memcpy(tags, s_live.tag, tmp->count * sizeof(tags[0]));
        }
        if (tmp->count && s_grid.points == cfg.points && same_measurement(s_grid.generation, state.cfg_gen)) {
            memcpy(tmp->hz, s_grid.hz, tmp->count * sizeof(tmp->hz[0]));
            tmp->grid_valid = 1;
        }
        rt_exit_critical();
        if (tmp->count) {
            for (int k = 0; k < tmp->count; ++k)
                if (tags[k] != epoch) tmp->xy[k][0] = NAN;
            /* A published grid with inserted host markers is not the point grid. */
            if (!tmp->grid_valid &&
                vna_data_copy_snapshot(&frame, tmp->hz, RT_NULL, RT_NULL, FRAME_CAP) == VNA_OK &&
                frame_matches(&frame, &state) && frame.expanded_points == frame.points) {
                tmp->grid_valid = 1;
            }
        } else if (!cfg.run_enabled)
            live = 0;
    }
    if (ready && !live) {
        int rc = vna_data_copy_snapshot(&frame, tmp->hz, tmp->ch ? RT_NULL : tmp->xy,
                                        tmp->ch ? tmp->xy : RT_NULL, FRAME_CAP);
        tmp->grid_valid = rc == VNA_OK && frame_matches(&frame, &state) &&
                          (!tmp->point_mode || frame.expanded_points == frame.points) && tmp->hz[0] == cfg.start_hz &&
                          tmp->hz[frame.expanded_points - 1] == cfg.stop_hz;
        if (tmp->grid_valid) {
            tmp->count = frame.expanded_points;
            tmp->progress = 100;
        }
    }
    prepare_trace(tmp, s_latest);
    tmp->band = measure_band(tmp);

    uint32_t now = rt_tick_get_millisecond();
    s_last_collect_ms = now;
    if (msg_text) {
        snprintf(message, sizeof(message), "%s", msg_text);
        message_time = now;
    } else if ((uint32_t)(now - message_time) >= STATUS_MS)
        message[0] = 0;
    if (cal_step() || state.cal_busy)
        msg_text = "Calibration in progress";
    else if (!ready)
        msg_text = "Cannot read sweep settings";
    else if (message[0])
        msg_text = message;
    else if (!tmp->count)
        msg_text = cfg.run_enabled || state.single_pending ? "Waiting for data..."
                                                           : "No current data. Press Single to measure.";
    else if (!tmp->valid)
        msg_text = "No valid samples for this format";
    if (msg_text) snprintf(tmp->msg, sizeof(tmp->msg), "%s", msg_text);

    if (rt_mutex_take(s_snap_mtx, RT_WAITING_FOREVER) == RT_EOK) {
        tmp->seq = seq;
        if (!seq || memcmp(s_latest, tmp, sizeof(*tmp))) {
            tmp->seq = ++seq;
            s_scratch = s_snapshot_pending ? s_latest : s_spare;
            s_latest = tmp;
            s_snapshot_pending = 1;
        }
        rt_mutex_release(s_snap_mtx);
    }
}

/* Coalesce periodic work only. Commands, the end of a sweep and calibration
 * bypass batching. The timeout also picks up idle status/grid changes. */
static void collect_periodic(void)
{
    /* Keep sampling, but freeze the chart behind the file picker. */
    if (s_slot_mode) return;
    if (s_point_sub && !cal_step() &&
        (uint32_t)(rt_tick_get_millisecond() - s_last_collect_ms) < POINT_MAX_WAIT_MS) {
        rt_enter_critical();
        int wait = s_live.updates - s_seen_updates < POINT_BATCH &&
                   s_live.completed == s_seen_completed;
        rt_exit_critical();
        if (wait) return;
    }
    collect_snapshot(RT_NULL);
}

/* The HAL resets the caller's frame notification on an accepted trigger.
 * Reuse the point-mode grid subscription instead of consuming another slot.
 * A single sweep always ends in Hold; only open_capture() restores its own. */
int mini_measure_single_once(void)
{
    vna_state_t before;
    vna_data_info_t frame;
    vna_sub_t sub = s_grid_sub;
    int running;
    int rc = vna_sweep_get_run(&running);
    if (rc != VNA_OK) return rc;
    if (running) rc = set_run(0);
    if (rc == VNA_OK) rc = vna_sweep_wait_applied(3000);
    if (rc == VNA_OK && !sub) rc = vna_meas_subscribe_data(grid_cb, RT_NULL, 0, &sub);
    if (rc == VNA_OK) rc = vna_get_state(&before);
    if (rc == VNA_OK && (before.running || before.applied_cfg_gen != before.cfg_gen)) rc = VNA_ERR_BUSY;
    if (rc == VNA_OK) rc = s_worker_stop ? VNA_ERR_STATE : vna_meas_trigger_single();
    if (rc == VNA_OK) {
        uint32_t start = rt_tick_get_millisecond();
        while (!s_worker_stop) {
            rc = vna_meas_wait_data(sub, 40);
            if (rc != VNA_ERR_TIMEOUT) break;
            if ((uint32_t)(rt_tick_get_millisecond() - start) >= SINGLE_TIMEOUT_MS) break;
            vna_state_t state;
            rc = vna_get_state(&state);
            if (rc != VNA_OK || !state.single_pending) break;
            if (s_point_sub) collect_periodic();
        }
        if (s_worker_stop) rc = VNA_ERR_STATE;
        if (rc == VNA_OK) rc = vna_data_get_info(&frame);
        if (rc == VNA_OK && (frame.data_seq == before.data_seq || frame.cfg_gen != before.cfg_gen ||
                             !frame_matches(&frame, &before)))
            rc = VNA_ERR_STATE;
    }
    if (sub && sub != s_grid_sub) vna_meas_unsubscribe(sub);
    /* A single sweep leaves the instrument in Hold, whatever it was before. */
    return rc;
}

static void exec_cmd(request_t req)
{
    int cmd = req.cmd;
    char note[110] = "";
    int rc = VNA_OK;
    if (cmd == CMD_LIST_SLOTS || cmd == CMD_SAVE_SLOT || cmd == CMD_RECALL_SLOT) {
        storage_request(req);
        collect_snapshot(RT_NULL);
        return;
    }
    if (cmd >= CMD_CAL_BEGIN && cmd <= CMD_CAL_CLOSE) {
        cal_request(req);
        collect_snapshot(RT_NULL);
        return;
    }
    if (cmd == CMD_PORT_EXT || cmd == CMD_PORT_OPEN) {
        port_request(req);
        collect_snapshot(RT_NULL);
        return;
    }
    if (cal_step()) return;
    switch (cmd) {
    case CMD_HOST_REFRESH:
        rc = app_chart_set_refresh_enable(!app_chart_get_refresh_enable());
        if (rc == VNA_OK)
            snprintf(note, sizeof(note), "Host display %s",
                     app_chart_get_refresh_enable() ? "enabled" : "paused");
        break;
    case CMD_POINT_MODE:
        if (s_point_sub) {
            rc = vna_meas_unsubscribe(s_point_sub);
            if (rc == VNA_OK) {
                s_point_sub = 0;
                release_grid();
            }
        } else {
            reset_acquisition();
            rc = vna_meas_subscribe_data(grid_cb, RT_NULL, 0, &s_grid_sub);
            if (rc == VNA_OK) {
                rc = vna_meas_subscribe_point(point_cb, RT_NULL, &s_point_sub);
                if (rc != VNA_OK) release_grid();
            }
        }
        if (rc == VNA_OK) snprintf(note, sizeof(note), "%s mode", s_point_sub ? "Point" : "Frame");
        break;
    case CMD_SINGLE:
        rc = mini_measure_single_once();
        if (rc == VNA_OK)
            snprintf(note, sizeof(note), "Single sweep complete");
        else if (rc == VNA_ERR_TIMEOUT)
            snprintf(note, sizeof(note), "Single sweep timed out");
        break;
    case CMD_CH_NEXT:
        s_ch_sel ^= 1;
        if (s_ch_sel && (s_format == VSWR || s_format == SMITH)) {
            s_format = LOG_MAG;
            s_scale = 0;
        }
        break;
    case CMD_FORMAT:
        if (req.a > SMITH) return;
        s_format = (int)req.a;
        if (s_format == VSWR || s_format == SMITH) s_ch_sel = 0;
        s_scale = 0;
        s_ref = 0;
        break;
    case CMD_SCALE:
        if (s_format == LOG_MAG) s_scale = (s_scale + 1) % COUNT(db_steps);
        if (s_format == VSWR) s_scale ^= 1;
        break;
    case CMD_REF:
        if (s_format == LOG_MAG && s_scale) {
            int next = s_ref + (req.a ? 1 : -1) * db_steps[s_scale];
            if (next >= -120 && next <= 40) s_ref = next;
        }
        break;
    case CMD_SWEEP_TOGGLE: {
        int running;
        rc = vna_sweep_get_run(&running);
        if (rc == VNA_OK) rc = set_run(!running);
        if (rc == VNA_OK) snprintf(note, sizeof(note), "Sweep %s", running ? "paused" : "running");
        break;
    }
    case CMD_SAVE_CSV:
        rc = save_csv(note, sizeof(note));
        break;
    default:
        rc = change_setting(req, note, sizeof(note));
        break;
    }
    if (rc != VNA_OK && !note[0]) snprintf(note, sizeof(note), "%s failed (rc=%d)", cmd_name(cmd), rc);
    collect_snapshot(note);
}

void worker_thread_entry(void *parameter)
{
    rt_tick_t last_refresh = 0;
    rt_sem_t exit_sem = s_worker_exit_sem;
    (void)parameter;

    /* Accept IFBW changes without waiting for a slow first sweep. */
    int rc = VNA_OK;
    if (!initial_run_enabled()) {
        rc = vna_sweep_wait_applied(3000);
        if (rc == VNA_OK && !s_worker_stop) rc = vna_meas_trigger_single();
    }
    collect_snapshot(rc == VNA_OK ? "Mini VNA ready" : "Initial sweep request failed. Please retry.");

    while (!s_worker_stop) {
        request_t req = {0};
        rt_ssize_t n =
            rt_mq_recv(s_cmd_mq, &req, sizeof(req), rt_tick_from_millisecond(s_point_sub ? 40 : 60));
        if (s_worker_stop) break;

        if (n == (rt_ssize_t)sizeof(req) && req.cmd != CMD_NONE) {
            s_busy_cmd = req.cmd;
            exec_cmd(req);
            s_busy_cmd = 0;
            last_refresh = rt_tick_get();
        } else if ((rt_tick_t)(rt_tick_get() - last_refresh) >=
                   rt_tick_from_millisecond(s_point_sub ? 40 : 120)) {
            collect_periodic();
            last_refresh = rt_tick_get();
        }
    }

    /* Signal completion before exiting. */
    if (exit_sem != RT_NULL) rt_sem_release(exit_sem);
}

void commit_snapshot(void)
{
    /* The UI holds both the snapshot and LVGL locks here. */
    s_spare = s_display;
    s_display = s_latest;
    s_snapshot_pending = 0;
    rt_mutex_release(s_snap_mtx);
}
