/*******************************************************************************
 * Size: 38 px
 * Bpp: 4
 * Opts: --bpp 4 --size 38 --format lvgl --no-compress --font build/fonts/MaterialSymbolsRounded-icons.ttf -r 0xe037 --lv-include lvgl.h --lv-font-name font_icon_ring -o components/ui_kit/src/ui/fonts/font_icon_ring.c
 ******************************************************************************/

#ifdef LV_LVGL_H_INCLUDE_SIMPLE
#include "lvgl.h"
#else
#include "lvgl.h"
#endif

#ifndef FONT_ICON_RING
#define FONT_ICON_RING 1
#endif

#if FONT_ICON_RING

/*-----------------
 *    BITMAPS
 *----------------*/

/*Store the image of the glyphs*/
static LV_ATTRIBUTE_LARGE_CONST const uint8_t glyph_bitmap[] = {
    /* U+E037 "" */
    0x8e, 0x70, 0x0, 0x0, 0x0, 0x0, 0xe, 0xff,
    0xd3, 0x0, 0x0, 0x0, 0x0, 0xef, 0xff, 0xf8,
    0x0, 0x0, 0x0, 0xe, 0xf3, 0xaf, 0xfd, 0x30,
    0x0, 0x0, 0xef, 0x20, 0x4e, 0xff, 0x90, 0x0,
    0xe, 0xf2, 0x0, 0x9, 0xff, 0xd4, 0x0, 0xef,
    0x20, 0x0, 0x3, 0xdf, 0xf9, 0xe, 0xf2, 0x0,
    0x0, 0x0, 0x8f, 0xfc, 0xef, 0x20, 0x0, 0x0,
    0x8, 0xff, 0xce, 0xf2, 0x0, 0x0, 0x3d, 0xff,
    0x90, 0xef, 0x20, 0x0, 0x9f, 0xfd, 0x40, 0xe,
    0xf2, 0x4, 0xef, 0xf8, 0x0, 0x0, 0xef, 0x3a,
    0xff, 0xd3, 0x0, 0x0, 0xe, 0xff, 0xff, 0x80,
    0x0, 0x0, 0x0, 0xef, 0xfc, 0x30, 0x0, 0x0,
    0x0, 0x8, 0xe7, 0x0, 0x0, 0x0, 0x0, 0x0
};


/*---------------------
 *  GLYPH DESCRIPTION
 *--------------------*/

static const lv_font_fmt_txt_glyph_dsc_t glyph_dsc[] = {
    {.bitmap_index = 0, .adv_w = 0, .box_w = 0, .box_h = 0, .ofs_x = 0, .ofs_y = 0} /* id = 0 reserved */,
    {.bitmap_index = 0, .adv_w = 608, .box_w = 13, .box_h = 16, .ofs_x = 14, .ofs_y = 11}
};

/*---------------------
 *  CHARACTER MAPPING
 *--------------------*/



/*Collect the unicode lists and glyph_id offsets*/
static const lv_font_fmt_txt_cmap_t cmaps[] =
{
    {
        .range_start = 57399, .range_length = 1, .glyph_id_start = 1,
        .unicode_list = NULL, .glyph_id_ofs_list = NULL, .list_length = 0, .type = LV_FONT_FMT_TXT_CMAP_FORMAT0_TINY
    }
};



/*--------------------
 *  ALL CUSTOM DATA
 *--------------------*/

#if LVGL_VERSION_MAJOR == 8
/*Store all the custom data of the font*/
static  lv_font_fmt_txt_glyph_cache_t cache;
#endif

#if LVGL_VERSION_MAJOR >= 8
static const lv_font_fmt_txt_dsc_t font_dsc = {
#else
static lv_font_fmt_txt_dsc_t font_dsc = {
#endif
    .glyph_bitmap = glyph_bitmap,
    .glyph_dsc = glyph_dsc,
    .cmaps = cmaps,
    .kern_dsc = NULL,
    .kern_scale = 0,
    .cmap_num = 1,
    .bpp = 4,
    .kern_classes = 0,
    .bitmap_format = 0,
#if LVGL_VERSION_MAJOR == 8
    .cache = &cache
#endif
};



/*-----------------
 *  PUBLIC FONT
 *----------------*/

/*Initialize a public general font descriptor*/
#if LVGL_VERSION_MAJOR >= 8
const lv_font_t font_icon_ring = {
#else
lv_font_t font_icon_ring = {
#endif
    .get_glyph_dsc = lv_font_get_glyph_dsc_fmt_txt,    /*Function pointer to get glyph's data*/
    .get_glyph_bitmap = lv_font_get_bitmap_fmt_txt,    /*Function pointer to get glyph's bitmap*/
    .line_height = 38,          /*The maximum line height required by the font*/
    .base_line = 0,             /*Baseline measured from the bottom of the line*/
#if !(LVGL_VERSION_MAJOR == 6 && LVGL_VERSION_MINOR == 0)
    .subpx = LV_FONT_SUBPX_NONE,
#endif
#if LV_VERSION_CHECK(7, 4, 0) || LVGL_VERSION_MAJOR >= 8
    .underline_position = 0,
    .underline_thickness = 0,
#endif
    .dsc = &font_dsc,          /*The custom font data. Will be accessed by `get_glyph_bitmap/dsc` */
#if LV_VERSION_CHECK(8, 2, 0) || LVGL_VERSION_MAJOR >= 9
    .fallback = NULL,
#endif
    .user_data = NULL,
};



#endif /*#if FONT_ICON_RING*/

