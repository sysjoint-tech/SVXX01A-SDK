#ifndef MINI_VNA_H
#define MINI_VNA_H

#include "vna_sdk.h"

#define FRAME_CAP (SWEEP_POINTS + MARKES_MAX)
#define STATUS_MS 2500u

enum { SLOT_COLS = 6, SLOT_ROWS = 3, SLOT_COUNT = SLOT_COLS * SLOT_ROWS };

#define MIN_HZ 50000u
#define MHZ 1000000u

#define COUNT(a) ((int)(sizeof(a) / sizeof((a)[0])))

enum {
    CMD_NONE,
    CMD_SINGLE,
    CMD_PRESET_FULL,
    CMD_PRESET_LOW,
    CMD_PRESET_HIGH,
    CMD_POINTS,
    CMD_IFBW,
    CMD_AVG,
    CMD_POWER,
    CMD_CH_NEXT,
    CMD_SWEEP_TOGGLE,
    CMD_SAVE_CSV,
    CMD_LIST_SLOTS,
    CMD_SAVE_SLOT,
    CMD_RECALL_SLOT,
    CMD_HOST_REFRESH,
    CMD_POINT_MODE,
    CMD_PORT_EXT,
    CMD_PORT_OPEN,
    CMD_RANGE,
    CMD_CENTER,
    CMD_CW,
    CMD_FORMAT,
    CMD_SCALE,
    CMD_REF,
    CMD_CAL_BEGIN,
    CMD_CAL_STEP,
    CMD_CAL_CLOSE
};
enum { CAL_IDLE, CAL_OPEN, CAL_SHORT, CAL_LOAD, CAL_THRU, CAL_APPLY, CAL_COMPLETE, CAL_INTERRUPTED };

enum { LOG_MAG, PHASE, VSWR, SMITH };

/* Frequencies travel with the command, so a second edit cannot change a
 * queued request. Never hold the UI lock while waiting for acquisition. */
typedef struct {
    int cmd;
    uint64_t a, b;
} request_t;

typedef struct {
    uint64_t edge[2];
    float threshold;
    int valid;
} bandwidth_t;

typedef struct {
    uint64_t start, stop;
    uint16_t points;
    int occupied, valid;
} cal_slot_t;

typedef struct {
    cal_slot_t slots[SLOT_COUNT];
    uint32_t reply;
    int done, confirm;
    char message[80];
} slot_result_t;

/* The worker publishes a complete snapshot. Its buffers stay valid until
 * the UI swaps frames while holding both the snapshot and LVGL locks. */
typedef struct {
    uint32_t seq;
    slot_result_t files;
    int count, valid, grid_valid, ch, format, scale, ref;
    float axis_min, axis_max;
    uint64_t hz[FRAME_CAP];
    float xy[FRAME_CAP][2], value[FRAME_CAP];
    lv_point_t pt[FRAME_CAP]; /* screen coordinates, x < 0 means missing */
    bandwidth_t band;
    int sweep_points;
    uint64_t start_hz, stop_hz;
    int sweep_en, single_pending, power, avg, ifbw, port_en;
    int port_points, port_status;
    uint32_t port_reply;
    char port_note[88];
    uint32_t cal_status, cal_busy;
    int cal_step, cal_pending, cal_slow;
    uint32_t cal_reply, cal_seconds, cal_frames;
    char cal_note[88];
    int point_mode, host_refresh, progress;
    char msg[116];
} mini_snap_t;

/* Keep internal module interfaces out of the dynamic symbol table. */
#pragma GCC visibility push(hidden)

/* main.c */
extern rt_mq_t s_cmd_mq;
extern rt_mutex_t s_snap_mtx;
extern rt_sem_t s_worker_exit_sem;
extern volatile int s_worker_stop, s_exit_req, s_busy_cmd;

/* acquisition.c */
extern volatile int s_queue_full, s_snapshot_pending;
extern mini_snap_t *s_display, *s_latest;
#define s_ui_snap (*s_display)
int post_request(request_t request);
void post_cmd(int cmd);
const char *cmd_name(int cmd);
void worker_thread_entry(void *parameter);
void stop_subscriptions(void);
void reset_acquisition(void);
void reset_live(void);
void sync_live(uint32_t gen);
int frame_matches(const vna_data_info_t *frame, const vna_state_t *state);
void commit_snapshot(void);
int mini_measure_single_once(void);

/* sweep.c */
extern const char *const IFBW_LABELS[VNA_IFBW_COUNT];
int save_vna_cfg(void);
void restore_vna_cfg_once(void);
void restore_host_refresh(void);
int initial_run_enabled(void);
uint64_t max_hz(void);
int same_measurement(uint32_t gen, uint32_t current);
int set_run(int enable);
int same_sweep_settings(const vna_sweep_cfg_t *a, const vna_sweep_cfg_t *b);
int change_setting(request_t req, char *note, size_t size);
int commit_sweep_cfg(vna_sweep_cfg_t *cfg, char *note, size_t size);

/* calibration.c */
void cal_poll(const vna_state_t *state, const vna_sweep_cfg_t *cfg);
void cal_snapshot(mini_snap_t *tmp, const vna_state_t *state);
int cal_step(void);
int cal_pending(void);
void cal_request(request_t req);
int cal_same_sweep(const vna_sweep_cfg_t *cfg);
int finish_calibration(void);

/* storage.c. The worker skips periodic redraws while the picker is open. */
extern volatile int s_slot_mode;
void storage_request(request_t req);
void storage_snapshot(slot_result_t *out);
int save_csv(char *note, size_t size);
/* save_open_s1p() returns the records written, or one of these. */
#define OPEN_WRITE_FAILED (-1)
#define OPEN_TOO_FEW (-2)
int save_open_s1p(const uint64_t *hz, const float (*s11)[2], int count);

/* portext.c */
enum { PORT_IDLE, PORT_ACQUIRED, PORT_TOGGLED, PORT_FAILED };
void port_request(request_t req);
void port_snapshot(mini_snap_t *tmp);
void open_port_dialog(void);
int port_dialog_visible(void);
void port_reply(const mini_snap_t *next);
void draw_port_dialog(const mini_snap_t *sp);
void port_click(int x, int y);

/* trace.c */
extern const int db_steps[5];
void prepare_trace(mini_snap_t *sp, const mini_snap_t *prev);
bandwidth_t measure_band(const mini_snap_t *sp);
int find_extreme(const mini_snap_t *sp, int direction);
float magnitude_db(float power);
float standing_wave(float power);
float phase_deg(float re, float im);
int impedance(float re, float im, float *r, float *x);
int has_value(const mini_snap_t *sp, int i);
int sample_x(const mini_snap_t *sp, int i);

#pragma GCC visibility pop

#endif /* MINI_VNA_H */
