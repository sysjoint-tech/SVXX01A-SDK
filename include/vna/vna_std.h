#ifndef VNA_STD_H
#define VNA_STD_H

/*
 * VNA HAL standard API (vna_* naming, scheme A).
 * Public header for firmware GUI adapters and user ELF modules.
 * Only depends on <stdint.h>/<stddef.h>; must not include RT-Thread, LVGL
 * or any firmware-internal header.
 */

#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* -------------------------------------------------------------------------- */
/* Shared constants                                                            */
/* -------------------------------------------------------------------------- */

#define VNA_API_VERSION             0x00010001u
#define VNA_SWEEP_CFG_VERSION       1u

#define VNA_SWEEP_MIN_POINTS        101u
#define VNA_SWEEP_MAX_POINTS        1001u
#define VNA_TRACES_MAX              4u
#define VNA_MARKERS_MAX             8u

#define VNA_IFBW_MIN                0u
#define VNA_IFBW_MAX                6u
#define VNA_IFBW_COUNT              7u
/* IF bandwidth settings. Lower indices select wider bandwidths. */
#define VNA_IFBW_12_5KHZ            0u
#define VNA_IFBW_6_25KHZ            1u
#define VNA_IFBW_3_12KHZ            2u
#define VNA_IFBW_1KHZ               3u
#define VNA_IFBW_300HZ              4u
#define VNA_IFBW_100HZ              5u
#define VNA_IFBW_30HZ               6u
#define VNA_AVG_MIN                 1
#define VNA_AVG_MAX                 25

/* Attenuator settings match the legacy assert_attenuation_values list and depend on the device model. */
#define VNA_ATTEN_MIN_SV4401A       12
#define VNA_ATTEN_MAX_SV4401A       42
#define VNA_ATTEN_MIN_SV6301A       10
#define VNA_ATTEN_MAX_SV6301A       40

/* Frequency operations (values match the legacy ST_* constants) */
#define VNA_FREQ_START              0u
#define VNA_FREQ_STOP               1u
#define VNA_FREQ_CENTER             2u
#define VNA_FREQ_SPAN               3u
#define VNA_FREQ_CW                 4u

/* Frequency modes (values match the legacy FM_* constants) */
#define VNA_FREQ_MODE_START_STOP    0u
#define VNA_FREQ_MODE_CENTER_SPAN   1u
#define VNA_FREQ_MODE_CW            2u

/* Subscriptions use event bits and notification state instead of RT-Thread message queues. */
#define VNA_EVT_CFG_CHANGED         1u
#define VNA_EVT_CFG_APPLIED         2u
#define VNA_EVT_DATA_READY          3u
#define VNA_EVT_CAL_STATE           4u
#define VNA_EVT_CAL_DONE            5u
#define VNA_EVT_CAL_FAILED          6u
#define VNA_EVT_MARKER_CHANGED      7u
#define VNA_EVT_TRACE_CHANGED       8u
#define VNA_EVT_PORT_EXT_CHANGED    9u

/* Calibration action bits (corresponding to the legacy CALSTAT_* flags) */
/* Set in vna_state_t.cal_status after correction is applied. */
#define VNA_CAL_STATUS_APPLIED      (1u << 8)
#define VNA_CAL_ACTION_LOAD         (1u << 0)
#define VNA_CAL_ACTION_OPEN         (1u << 1)
#define VNA_CAL_ACTION_SHORT        (1u << 2)
#define VNA_CAL_ACTION_THRU         (1u << 3)

/* -------------------------------------------------------------------------- */
/* Error codes (zero on success, negative on failure)                          */
/* -------------------------------------------------------------------------- */

#define VNA_OK                      0
#define VNA_ERR_PARAM              (-1)
#define VNA_ERR_RANGE              (-2)
#define VNA_ERR_STATE              (-3)
#define VNA_ERR_BUSY               (-4)
#define VNA_ERR_TIMEOUT            (-5)
#define VNA_ERR_NOT_FOUND          (-6)
#define VNA_ERR_IO                 (-7)
#define VNA_ERR_NOMEM              (-8)
#define VNA_ERR_UNSUPPORTED        (-9)
#define VNA_ERR_AGAIN              (-10)

/* -------------------------------------------------------------------------- */
/* Shared types                                                                */
/* -------------------------------------------------------------------------- */

typedef int vna_sub_t; /* Subscription handle. Zero is invalid. */

typedef struct {
    uint32_t points_min;
    uint32_t points_max;
    uint32_t atten_min;
    uint32_t atten_max;
    uint32_t traces_max;
    uint32_t markers_max;
    uint32_t channels;
    uint32_t cal_actions; /* Bitmask of VNA_CAL_ACTION_* flags */
    uint32_t reserved[4];
} vna_caps_t;

/* The firmware headers app_system.h and avg_user.h define macros with the same names as these fields.
 * Temporarily undefine them and restore them after the declarations to preserve the public field names. */
#if defined(cal_status)
#pragma push_macro("cal_status")
#undef cal_status
#define VNA_STD_RESTORE_CAL_STATUS 1
#endif
#if defined(freq_mode)
#pragma push_macro("freq_mode")
#undef freq_mode
#define VNA_STD_RESTORE_FREQ_MODE 1
#endif
#if defined(avg_factor)
#pragma push_macro("avg_factor")
#undef avg_factor
#define VNA_STD_RESTORE_AVG_FACTOR 1
#endif

typedef struct {
    uint32_t running;
    uint32_t single_pending;
    uint32_t cal_busy; /* Acquisition or calibration computation in progress. */
    uint32_t cal_status;
    uint32_t cfg_gen;
    uint32_t applied_cfg_gen;
    uint32_t data_seq;
    uint16_t points;
    uint64_t start_hz;
    uint64_t stop_hz;
} vna_state_t;

typedef struct {
    uint16_t size;            /* The caller sets this to sizeof(vna_sweep_cfg_t). */
    uint16_t version;         /* VNA_SWEEP_CFG_VERSION */
    uint16_t points;          /* 101..1001 */
    uint32_t freq_mode;       /* VNA_FREQ_MODE_* */
    uint64_t start_hz;
    uint64_t stop_hz;
    uint8_t  ifbw_index;      /* 0..6 */
    int32_t  avg_factor;      /* 1..25 */
    int32_t  atten_index;     /* Attenuation index clamped to the range supported by the device model. */
    uint8_t  run_enabled;     /* 0/1 */
    uint8_t  reserved[3];
} vna_sweep_cfg_t;

/* Read-only view of a published frame. Span pointers are valid only during the callback. Copy any data you need to keep before returning. */
typedef struct {
    uint32_t seq;
    uint32_t cfg_gen;
    uint16_t points;
    uint16_t reserved;
    uint64_t start_hz;
    uint64_t stop_hz;
    const uint64_t *freq_hz;
    const float (*s11)[2];
    const float (*s21)[2];
} vna_data_span_t;

typedef void (*vna_data_cb_t)(const vna_data_span_t *data, void *user);
typedef void (*vna_point_cb_t)(uint32_t index, uint32_t points,
                               float s11_re, float s11_im,
                               float s21_re, float s21_im, void *user);

typedef struct {
    uint32_t data_seq;
    uint32_t cfg_gen;
    uint16_t points;
    uint16_t expanded_points;
    uint32_t measured_points;
    uint64_t start_hz;
    uint64_t stop_hz;
} vna_data_info_t;

#ifdef VNA_STD_RESTORE_CAL_STATUS
#pragma pop_macro("cal_status")
#undef VNA_STD_RESTORE_CAL_STATUS
#endif
#ifdef VNA_STD_RESTORE_FREQ_MODE
#pragma pop_macro("freq_mode")
#undef VNA_STD_RESTORE_FREQ_MODE
#endif
#ifdef VNA_STD_RESTORE_AVG_FACTOR
#pragma pop_macro("avg_factor")
#undef VNA_STD_RESTORE_AVG_FACTOR
#endif

/* -------------------------------------------------------------------------- */
/* Public API                                                                  */
/* -------------------------------------------------------------------------- */

int vna_api_version(uint32_t *version);
int vna_get_state(vna_state_t *state);
int vna_get_caps(vna_caps_t *caps);

/* -------------------------------------------------------------------------- */
/* Sweep configuration (vna_sweep_*)                                           */
/* -------------------------------------------------------------------------- */

int vna_sweep_get_cfg(vna_sweep_cfg_t *cfg);
int vna_sweep_set_cfg(const vna_sweep_cfg_t *cfg);

int vna_sweep_get_points(uint16_t *points);
int vna_sweep_set_points(uint16_t points);

int vna_sweep_get_freq(int mode, uint64_t *hz);
int vna_sweep_set_freq(int mode, uint64_t hz);

int vna_sweep_get_ifbw(uint8_t *ifbw);
int vna_sweep_set_ifbw(uint8_t ifbw);

int vna_sweep_get_avg(int *avg);
int vna_sweep_set_avg(int avg);
int vna_sweep_reset_avg(void);

int vna_sweep_get_atten(int *atten);
int vna_sweep_set_atten(int atten);

int vna_sweep_get_run(int *running);
int vna_sweep_set_run(int running);

int vna_sweep_wait_applied(uint32_t timeout_ms);

/* -------------------------------------------------------------------------- */
/* Measurement and data access (vna_meas_* / vna_data_*)                       */
/* -------------------------------------------------------------------------- */

int vna_meas_trigger_single(void);
int vna_meas_subscribe_data(vna_data_cb_t cb, void *user, uint32_t flags, vna_sub_t *handle);
/* Before averaging, with active calibration and S11 delay/port extension. */
int vna_meas_subscribe_point(vna_point_cb_t cb, void *user, vna_sub_t *handle);
int vna_meas_unsubscribe(vna_sub_t handle);
int vna_meas_wait_data(vna_sub_t handle, uint32_t timeout_ms);

/* Atomic expanded grid. NULL skips a column. On RANGE see info->expanded_points. */
int vna_data_copy_snapshot(vna_data_info_t *info, uint64_t *freq,
                           float (*s11)[2], float (*s21)[2], uint32_t capacity);
int vna_data_get_info(vna_data_info_t *info);
int vna_data_copy_freq(uint64_t *out, uint32_t capacity, uint32_t *count);
int vna_data_copy_measured(int channel, float (*out)[2], uint32_t capacity, uint32_t *count);
int vna_data_get_complex(int channel, uint32_t index, float *re, float *im);
int vna_data_export_csv(const char *path);

#ifdef __cplusplus
}
#endif

#endif /* VNA_STD_H */
