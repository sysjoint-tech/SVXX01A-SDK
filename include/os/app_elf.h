#ifndef APP_ELF_H
#define APP_ELF_H

#include <stdint.h>
#include <rtthread.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Error codes */
#define APP_ELF_OK               0
#define APP_ELF_ERR_PARAM       (-1)
#define APP_ELF_ERR_LOAD        (-2)
#define APP_ELF_ERR_SYMBOL      (-3)
#define APP_ELF_ERR_BUSY        (-4)
#define APP_ELF_ERR_TOO_LARGE   (-5)
#define APP_ELF_ERR_UNSUPPORTED (-6)
#define APP_ELF_ERR_TIMEOUT     (-7)
#define APP_ELF_ERR_FULL        (-8)
#define APP_ELF_ERR_CRASH       (-9)
#define APP_ELF_ERR_STOPPED     (-10)

/* Loader limits and defaults */
#define APP_ELF_MAX_MODULES         50
#define APP_ELF_MAX_KEY_HANDLERS    8
#define APP_ELF_MAX_FILE_SIZE       (2u * 1024u * 1024u)
#define APP_ELF_ARG_MAX             8
#define APP_ELF_DEFAULT_STACK       65536
#define APP_ELF_MIN_STACK           2048
#define APP_ELF_MAX_STACK           (1024u * 1024u)
#define APP_ELF_STACK_OPT_MIN       (64u * 1024u)
#define APP_ELF_STACK_OPT_MAX       (1024u * 1024u)
/* Same level as FREERTOS_PRIO(2) used by GUI_Task; must stay above idle. */
#define APP_ELF_DEFAULT_PRIORITY    (RT_THREAD_PRIORITY_MAX - 3)

/* Auto-load paths (searched in order, first existing file wins). */
#define APP_ELF_AUTOLOAD_ENABLE     1
#define APP_ELF_AUTOLOAD_PATH1      "/user/app.elf"
#define APP_ELF_AUTOLOAD_PATH2      "/app.elf"

/* Callback types */
/* Legacy single key callback: a non-NULL callback consumes every key event. */
typedef void (*app_key_cb_t)(uint32_t key_id, uint32_t event_id, void *user);
/* Modular key handler: return non-zero to consume the event and stop the chain. */
typedef int (*app_key_handler_t)(uint32_t key_id, uint32_t event_id, void *user);

/* Panel key ids and key event ids, matching the values used by the device key dispatch. */
#define APP_KEY_CTRL               0
#define APP_KEY_LEFT               1
#define APP_KEY_RIGHT              2
#define APP_KEY_FN                 3   /* FN / SCREENSHOT */
#define APP_KEY_COUNT              4

#define APP_KEY_EVENT_CLICK        0
#define APP_KEY_EVENT_DOUBLE       1
#define APP_KEY_EVENT_LONG         2
#define APP_KEY_EVENT_COUNT        3

/* Module origin and snapshot info */
typedef enum {
    APP_ELF_ORIGIN_AUTOLOAD = 0,
    APP_ELF_ORIGIN_MENU,
    APP_ELF_ORIGIN_MANAGER,
    APP_ELF_ORIGIN_MSH,
    APP_ELF_ORIGIN_MANUAL
} app_elf_origin_t;

typedef struct {
    int          id;           /* slot 0..APP_ELF_MAX_MODULES-1 */
    const char  *path;
    rt_uint32_t  base;         /* module->mem_space */
    rt_uint32_t  vstart;       /* module->vstart_addr */
    rt_uint32_t  mem_size;
    const char  *thread_name;
    rt_uint8_t   priority;
    rt_uint32_t  stack_size;
    rt_uint16_t  nsym;
    rt_uint8_t   origin;       /* app_elf_origin_t */
    rt_uint8_t   running;
    rt_uint8_t   crashed;
    int          exit_code;
    rt_tick_t    start_tick;
    rt_tick_t    end_tick;
} app_elf_info_t;

/* Loader */
void *app_elf_load(const char *path);
int app_elf_exec(void *handle, int argc, char *argv[]);
int app_elf_unload(void *handle);
int app_elf_is_running(void *handle);
int app_elf_stop_requested(void);
const char *app_elf_last_error(void);

/* Module query / management helpers (path/thread_name point into the slot
 * and are only valid until app_elf_unload() is called). */

/* UI / input / VNA integration */
int app_ui_takeover(void);
int app_ui_release(void);
int app_ui_is_taken_over(void);
int app_input_set_key_callback(app_key_cb_t cb, void *user);
int app_input_add_key_handler(app_key_handler_t handler, void *user);
int app_input_remove_key_handler(int id);
int app_input_clear_key_handlers(void);
int app_input_set_legacy_key_enable(int enable);
int app_input_get_legacy_key_enable(void);
int app_chart_set_refresh_enable(int enable);
int app_chart_get_refresh_enable(void);

/* Optional void app_exit(void) is claimed once before cleanup. Poll
 * app_elf_stop_requested() on the main thread and return from main.
 * Fault recovery skips application code. */

/* Hardware helpers independent of legacy UI objects */
int app_backlight_set(uint8_t percent);
int app_backlight_get(void);

/* Firmware helper: auto-load /user/app.elf or /app.elf if present. */

#ifdef __cplusplus
}
#endif

#endif /* APP_ELF_H */
