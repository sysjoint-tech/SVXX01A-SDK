#ifndef VNA_API_H
#define VNA_API_H

/*
 * Public VNA API declarations for user ELF modules.
 * Declarations follow the subsections of section 3 (VNA), with constants, enums and structures next to the related functions.
 * Internal structures (trace_t / properties_t) are intentionally not exposed.
 * For ELF loading, UI takeover and VNA callbacks, see os/app_elf.h (sections 1.8 and 3.2).
 */

#include <stdint.h>
#include <stddef.h>
#include <rtthread.h>
#include "lvgl.h"
#include "app_elf.h"
#include "touchstone_parser.h"

#ifdef __cplusplus
extern "C" {
#endif

/* -------------------------------------------------------------------------- */
/* Shared size limits (sections 3.1, 3.4 and 3.5)
 * -------------------------------------------------------------------------- */

#ifndef SWEEP_POINTS
#define SWEEP_POINTS 1001
#endif

#ifndef TRACES_MAX
#define TRACES_MAX 4
#endif

#ifndef MARKES_MAX
#define MARKES_MAX 8
#endif


/* -------------------------------------------------------------------------- */
/* Global LVGL mutex shared across modules (see section 2.1 and the application loading guide)
 * -------------------------------------------------------------------------- */

extern rt_mutex_t mutex_lvgl;


/* -------------------------------------------------------------------------- */
/* Measurement control (section 3.1)
 * -------------------------------------------------------------------------- */

enum {
    ST_START, ST_STOP, ST_CENTER, ST_SPAN, ST_CW
};

int app_get_sn(char *buf, int len);

/* Return the battery level (1-100%) or -1 if no valid sample is available. If charging is non-NULL, store 0 or 1 there. */
int app_battery_get(int *charging);

void get_moudle_name(char *buf);


/* -------------------------------------------------------------------------- */
/* Data acquisition and external data import (section 3.2)
 * -------------------------------------------------------------------------- */

/* Current display grid, including marker interpolation and imported files. */
int app_display_get_points(void);
extern float expanded_measured[2][SWEEP_POINTS + MARKES_MAX][2];

extern int64_t expanded_frequencies[SWEEP_POINTS + MARKES_MAX];

int s1p_decoder(char *file_path);

int s2p_decoder(char *file_path);


/* -------------------------------------------------------------------------- */
/* Calibration (section 3.3)
 * -------------------------------------------------------------------------- */

#ifndef CALSTAT_LOAD
#define CALSTAT_LOAD   (1<<0)
#endif

#ifndef CALSTAT_OPEN
#define CALSTAT_OPEN   (1<<1)
#endif

#ifndef CALSTAT_SHORT
#define CALSTAT_SHORT  (1<<2)
#endif

#ifndef CALSTAT_THRU
#define CALSTAT_THRU   (1<<3)
#endif

#ifndef CAL_FUN_DONE
#define CAL_FUN_DONE   0x20
#endif

#ifndef CAL_FUN_RESET
#define CAL_FUN_RESET  0x40
#endif

extern uint16_t user_cal_stata;

uint8_t cal_save(char *cal_path);

uint8_t cal_recall(char *cal_path);

uint8_t cal_file_parse(char *cal_path, uint64_t *start, uint64_t *stop, uint16_t *points);

/* Returns VNA_OK on acceptance. Poll vna_get_state().cal_busy for completion. */
int app_cal_start(uint8_t calstate);
void cal_fun_with_tooltip(uint8_t calstate);

void cal_fun(uint8_t calstate);

void set_electrical_delay(float picoseconds);

uint8_t RecallCalkit(char *path);

uint8_t calkitSavePath(char *path);


/* -------------------------------------------------------------------------- */
/* Trace settings (section 3.4)
 * -------------------------------------------------------------------------- */

enum {
    TRC_LOGMAG, TRC_PHASE, TRC_DELAY, TRC_SMITH_JX, TRC_SMITH_LC, TRC_POLAR,
    TRC_LINEAR, TRC_SWR, TRC_REAL, TRC_IMAG, TRC_RES, TRC_REAC, TRC_Q,
    TRC_EXP_PHASE, TRC_MOD_Z, TRC_CONDUCTANCE, TRC_SUSCEPTANCE,
    TRC_PR, TRC_PX, TRC_SC, TRC_SL, TRC_PC, TRC_PL,
    TRC_LEGACY_OFF = 23, /* Former TRC_COUNT, reserved for disabling traces. */
    TRC_ADMIT = 24,      /* Admittance G+jB in siemens. */
    TRC_COUNT = 25       /* Disable trace. Skip TRC_LEGACY_OFF when enumerating formats. */
};

enum {
    TRACE_GET_DATA_NOMAL,
    TRACE_GET_DATA_MATH,
    TRACE_GET_DATA_MEM
};

typedef enum {
    DISPLAY_MODE_DATA,
    DISPLAY_MODE_MEM,
    DISPLAY_MODE_DATA_MEM,
    DISPLAY_MODE_CNT
} REF_DISPLAY_MODE;

typedef enum {
    DISPLAY_MATH_NOMAL,
    DISPLAY_MATH_ADD,
    DISPLAY_MATH_DATA_SUB_MEM,
    DISPLAY_MATH_MEM_SUB_DATA,
    DISPLAY_MATH_MULT,
    DISPLAY_MATH_DATA_DIVI_MEM,
    DISPLAY_MATH_MEM_DIVI_DATA,
    DISPLAY_MATH_CNT
} REF_DISPLAY_MATH;

void trace_get_name(int t, char *buf, int len);

void set_trace_channel(int t, int channel);

void set_trace_scale(int t, float scale);

void set_trace_type(int t, int type);

void set_trace_refpos(int t, float refpos);

float app_trace_get_value(int t, int index, uint8_t mode);

void app_trace_get_value_string(int t, char *buf, int len, int index, uint8_t mode);

int app_trace_is_enabled(int t);

void app_trace_save_to_mem(int t, float data[][2]);

void app_trace_set_display_mode(int t, REF_DISPLAY_MODE mode);

void app_trace_set_display_math(int t, REF_DISPLAY_MATH mode);

void TraceMemClear(int t);

int8_t capture(char *path);


/* -------------------------------------------------------------------------- */
/* Marker settings (section 3.5)
 * -------------------------------------------------------------------------- */

enum {
    MARKER_INFO_DATA,
    MARKER_INFO_DATA_MEM,
    MARKER_INFO_DATA_TRACE_DELTA
};

enum marker_smithvalue {
    MS_LIN, MS_LOG, MS_REIM, MS_RX, MS_RLC
};

int set_marker_frequency(int m, uint64_t freq);

void enable_marker(int m);

void disable_marker(int m);

void select_last_marker(void);

void select_next_marker(void);

int app_marker_get_frequency(int m, uint64_t *freq);

int app_marker_get_index(int m, int *index);

int app_marker_get_trace_value(int m, int t, uint8_t mode, float *out);

int app_marker_get_value_string(int m, int t, char *buf, int len, uint8_t mode);

int app_marker_set_delta(int enable);

int app_marker_set_ref(int m);

int app_marker_get_ref(void);

int app_marker_set_aux(int m, int enable);

int app_marker_set_aux_all(int enable);

int app_marker_table_show(int enable);

int app_marker_table_bind_trace(int slot, int trace_id, int enable);

int app_marker_table_set_info_type(int slot, int info_type);

int app_marker_table_set_font(int font_index);


/* -------------------------------------------------------------------------- */
/* Port extension (section 3.6)
 * -------------------------------------------------------------------------- */

int port_open_import_s1p(const char *file_path, touchstone_result_t *result);

int app_port_extension_import_s1p(const char *path);

int app_port_extension_set_enable(int enable);

int app_port_extension_get_enable(void);

int app_port_extension_get_points(void);


/* -------------------------------------------------------------------------- */
/* Panel key and touch input simulation (section 3.7)
 * -------------------------------------------------------------------------- */

void key_set_sim_level(int key_id, int level);

void key_clear_sim_level(int key_id);

void key_clear_all_sim_levels(void);

void key_robot_post_event(int key_id, int event);

void sim_touch_put(uint16_t x, uint16_t y, uint16_t isPressed);

int app_key_get_state(int *pressed, int *value);


/* -------------------------------------------------------------------------- */
/* RTC date and time (section 1.1.8)
 * -------------------------------------------------------------------------- */

typedef struct {
    uint8_t sec;
    uint8_t minute;
    uint8_t houres;
    uint8_t day;
    uint8_t month;
    uint8_t week;
    uint8_t year;
    uint8_t resv;
} rtc_data_t;

int app_rtc_get(rtc_data_t *data);

int app_rtc_set(rtc_data_t *data);


/* -------------------------------------------------------------------------- */
/* File and storage helpers (see section 1.7 on file management)
 * -------------------------------------------------------------------------- */

void setcwd(char *buf);

void get_tf_info(uint64_t *total, uint64_t *usd);


/* -------------------------------------------------------------------------- */
/* FreeType API and global font objects (section 2.6). Declared here to avoid including internal FreeType headers.
 * -------------------------------------------------------------------------- */

int lv_freetype_init(uint8_t max_faces, const char *font_path);

int lv_freetype_font_init(lv_font_t *font, uint16_t font_size);

extern lv_font_t freetype_font_10;

extern lv_font_t freetype_font_16;

extern lv_font_t freetype_font_18;

extern lv_font_t freetype_font_20;

extern lv_font_t freetype_font_24;

extern lv_font_t freetype_font_32;

extern lv_font_t freetype_font_64;

#ifdef __cplusplus
}
#endif

#endif /* VNA_API_H */
