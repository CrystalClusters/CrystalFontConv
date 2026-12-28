/*
 * @Author: Renascent Adore lizaterop@gmail.com
 * @Date: 2026-12
 * @LastEditors: Renascent Adore lizaterop@gmail.com
 * @LastEditTime: 2026-12
 * @Description: FreeType 字形与字距提取接口。
 * Copyright (c) 2026 by lizaterop@gmail.com, All Rights Reserved.
 */

#ifndef _INCLUDE_FT_EXTRACT_H_
#define _INCLUDE_FT_EXTRACT_H_

#include "cft_format.h"

#include <crystal_cluster.h>
#include <cc_dyn.h>

typedef struct cft_font_data CFTFontData;

/*
 * 返回码契约：
 *   0  成功
 *  -1  参数非法
 *  -2  字体文件读取或大小非法
 *  -3  FreeType 初始化、打开 Face 或选择 Unicode charmap 失败
 *  -4  字体度量非法
 *  -5  字形加载、轮廓分解或坐标有效性校验失败
 *  -6  旧式 kern 表读取失败
 *  -7  内存分配或扩容失败
 */
CCINT32 ft_extract_collect_all_codepoints(
    const char *font_path,
    CCINT32 face_index,
    CCDyn *set
);
CCINT32 ft_extract_cubic_to_quadratic(
    const float cubic[8],
    float curve_tolerance,
    CCDyn *curves
);
CCINT32 ft_extract_font(
    const char *font_path,
    CCINT32 face_index,
    float curve_tolerance,
    CCBOOL include_kern,
    const CCDyn *codepoints,
    CFTFontData **out_data
);
void ft_extract_destroy(CFTFontData *data);
const CFTHeader *ft_extract_get_header(const CFTFontData *data);
const CFTGlyph *ft_extract_get_glyphs(
    const CFTFontData *data,
    CCUINT32 *count
);
const CFTContour *ft_extract_get_contours(
    const CFTFontData *data,
    CCUINT32 *count
);
const CFTCurve *ft_extract_get_curves(
    const CFTFontData *data,
    CCUINT32 *count
);
const CFTKernPair *ft_extract_get_kerns(
    const CFTFontData *data,
    CCUINT32 *count
);

#endif
