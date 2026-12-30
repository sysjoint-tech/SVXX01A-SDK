/**
 * @file lv_types.h
 *
 */

#ifndef LV_TYPES_H
#define LV_TYPES_H

#include <stdint.h>
#include <stddef.h>

/* Frozen LVGL configuration matching target firmware ABI. */
#define LV_CONF_H 1
#define LV_HOR_RES_MAX (1024)
#define LV_VER_RES_MAX (600)
#define LV_COLOR_DEPTH 16
#define LV_COLOR_16_SWAP 0
#define LV_COLOR_SCREEN_TRANSP 0
#define LV_COLOR_TRANSP LV_COLOR_LIME
#define LV_ANTIALIAS 0
#define LV_DISP_DEF_REFR_PERIOD 50
#define LV_DPI 100
#define LV_MEM_CUSTOM 1
#define LV_MEM_CUSTOM_INCLUDE <app_system.h>
#define LV_MEM_CUSTOM_ALLOC sys_malloc
#define LV_MEM_CUSTOM_FREE sys_free
#define LV_ENABLE_GC 0
#define LV_INDEV_DEF_READ_PERIOD 20
#define LV_INDEV_DEF_DRAG_LIMIT 10
#define LV_INDEV_DEF_DRAG_THROW 20
#define LV_INDEV_DEF_LONG_PRESS_TIME 400
#define LV_INDEV_DEF_LONG_PRESS_REP_TIME 100
#define LV_USE_ANIMATION 1
#define LV_USE_SHADOW 1
#define LV_USE_GROUP 1
#define LV_USE_GPU 0
#define LV_USE_FILESYSTEM 1
#define LV_USE_USER_DATA 1
#define LV_IMG_CF_INDEXED 1
#define LV_IMG_CF_ALPHA 1
#define LV_IMG_CACHE_DEF_SIZE 1
#define LV_ATTRIBUTE_TICK_INC
#define LV_ATTRIBUTE_TASK_HANDLER
#define LV_ATTRIBUTE_MEM_ALIGN
#define LV_ATTRIBUTE_LARGE_CONST
#define LV_TICK_CUSTOM 0
#define LV_USE_LOG 0
#define LV_THEME_LIVE_UPDATE 1
#define LV_USE_THEME_TEMPL 1
#define LV_USE_THEME_DEFAULT 1
#define LV_USE_THEME_ALIEN 1
#define LV_USE_THEME_NIGHT 1
#define LV_USE_THEME_MONO 1
#define LV_USE_THEME_MATERIAL 1
#define LV_USE_THEME_ZEN 1
#define LV_USE_THEME_NEMO 1
#define LV_FONT_ROBOTO_12 1
#define LV_FONT_ROBOTO_16 1
#define LV_FONT_ROBOTO_22 1
#define LV_FONT_ROBOTO_28 1
#define LV_FONT_UNSCII_8 1
#define LV_FONT_DEFAULT &freetype_font_16
#define LV_FONT_FMT_TXT_LARGE 1
#define LV_TXT_ENC LV_TXT_ENC_UTF8
#define LV_TXT_BREAK_CHARS " ,.;:-_"
#define LV_USE_OBJ_REALIGN 1
#define LV_USE_EXT_CLICK_AREA LV_EXT_CLICK_AREA_FULL
#define LV_USE_ARC 1
#define LV_USE_BAR 1
#define LV_USE_BTN 1
#define LV_BTN_INK_EFFECT 1
#define LV_USE_BTNM 1
#define LV_USE_CALENDAR 1
#define LV_USE_CANVAS 1
#define LV_USE_CB 1
#define LV_USE_CHART 1
#define LV_CHART_AXIS_TICK_LABEL_MAX_LEN 20
#define LV_USE_CONT 1
#define LV_USE_DDLIST 1
#define LV_DDLIST_DEF_ANIM_TIME 200
#define LV_USE_GAUGE 1
#define LV_USE_IMG 1
#define LV_USE_IMGBTN 1
#define LV_IMGBTN_TILED 0
#define LV_USE_KB 1
#define LV_USE_LABEL 1
#define LV_LABEL_DEF_SCROLL_SPEED 25
#define LV_LABEL_WAIT_CHAR_COUNT 3
#define LV_LABEL_TEXT_SEL 1
#define LV_LABEL_LONG_TXT_HINT 0
#define LV_USE_LED 1
#define LV_USE_LINE 1
#define LV_USE_LIST 1
#define LV_LIST_DEF_ANIM_TIME 100
#define LV_USE_LMETER 1
#define LV_USE_MBOX 1
#define LV_USE_PAGE 1
#define LV_PAGE_DEF_ANIM_TIME 400
#define LV_USE_PRELOAD 1
#define LV_PRELOAD_DEF_ARC_LENGTH 60
#define LV_PRELOAD_DEF_SPIN_TIME 1000
#define LV_PRELOAD_DEF_ANIM LV_PRELOAD_TYPE_SPINNING_ARC
#define LV_USE_ROLLER 1
#define LV_ROLLER_DEF_ANIM_TIME 200
#define LV_ROLLER_INF_PAGES 7
#define LV_USE_SLIDER 1
#define LV_USE_SPINBOX 1
#define LV_USE_SW 1
#define LV_USE_TA 1
#define LV_TA_DEF_CURSOR_BLINK_TIME 400
#define LV_TA_DEF_PWD_SHOW_TIME 1500
#define LV_USE_TABLE 1
#define LV_TABLE_COL_MAX 12
#define LV_USE_TABVIEW 1
#define LV_TABVIEW_DEF_ANIM_TIME 300
#define LV_USE_TILEVIEW 1
#define LV_TILEVIEW_DEF_ANIM_TIME 300
#define LV_USE_WIN 1
#define LV_CONF_CHECKER_H
#define LV_FONT_CUSTOM_DECLARE

typedef int16_t lv_coord_t;
typedef void * lv_anim_user_data_t;
typedef void * lv_group_user_data_t;
typedef void * lv_fs_drv_user_data_t;
typedef void * lv_img_decoder_user_data_t;
typedef void * lv_disp_drv_user_data_t;
typedef void * lv_indev_drv_user_data_t;
typedef void * lv_font_user_data_t;
typedef void * lv_obj_user_data_t;

#ifdef __cplusplus
extern "C" {
#endif

/*********************
 *      INCLUDES
 *********************/

/*********************
 *      DEFINES
 *********************/

/**********************
 *      TYPEDEFS
 **********************/

/**
 * LittlevGL error codes.
 */
enum {
    LV_RES_INV = 0, /*Typically indicates that the object is deleted (become invalid) in the action
                       function or an operation was failed*/
    LV_RES_OK,      /*The object is valid (no deleted) after the action*/
};
typedef uint8_t lv_res_t;

typedef unsigned long int lv_uintptr_t;

/**********************
 * GLOBAL PROTOTYPES
 **********************/

/**********************
 *      MACROS
 **********************/

#ifdef __cplusplus
} /* extern "C" */
#endif

#endif /*LV_TYPES_H*/
