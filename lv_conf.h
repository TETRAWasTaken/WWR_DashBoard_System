/* Only the settings that differ from LVGL's defaults. */
#ifndef LV_CONF_H
#define LV_CONF_H

#define LV_COLOR_DEPTH 32
#define LV_USE_FLOAT 1
#define LV_MEM_SIZE (256 * 1024U)
#define LV_DEF_REFR_PERIOD 30

#define LV_FONT_MONTSERRAT_12 1
#define LV_FONT_MONTSERRAT_14 1
#define LV_FONT_MONTSERRAT_18 1

#ifdef WWR_SDL
#define LV_USE_SDL 1
#else
#define LV_USE_LINUX_FBDEV 1
#endif

#endif
