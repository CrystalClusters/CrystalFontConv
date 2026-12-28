/*
 * @Author: Renascent Adore lizaterop@gmail.com
 * @Date: 2026-12
 * @LastEditors: Renascent Adore lizaterop@gmail.com
 * @LastEditTime: 2026-12
 * @Description: CFT 文件序列化与完整校验接口。
 * Copyright (c) 2026 by lizaterop@gmail.com, All Rights Reserved.
 */

#ifndef _INCLUDE_CFT_IO_H_
#define _INCLUDE_CFT_IO_H_

#include "cft_format.h"

#include <crystal_cluster.h>

/*
 * 返回码契约：
 *    0  成功
 *   -1  参数非法或长度小于文件头
 *   -2  文件读写或提交失败
 *   -3  魔数不匹配
 *   -4  主版本不兼容
 *   -5  文件头大小不等于 128 字节
 *   -6  文件长度不匹配
 *   -7  CRC-32 校验失败
 *   -8  全局度量或容差非法
 *   -9  段偏移未对齐、越界、空段非零、重叠或顺序错误
 *  -10  文件头标志与数据不一致
 *  -11  字形、轮廓、曲线或字距表校验失败
 *  -12  内存分配失败
 */
CCINT32 cft_io_write_file(
    const char *path,
    const CFTHeader *header,
    const CFTGlyph *glyphs,
    CCUINT32 glyph_count,
    const CFTContour *contours,
    CCUINT32 contour_count,
    const CFTCurve *curves,
    CCUINT32 curve_count,
    const CFTKernPair *kerns,
    CCUINT32 kern_count
);
CCINT32 cft_io_read_file(
    const char *path,
    void **data,
    CCUINT64 *size
);
CCINT32 cft_io_validate_memory(
    const void *data,
    CCUINT64 size,
    CFTHeader *out_header
);
CCINT32 cft_io_validate_file(
    const char *path,
    CFTHeader *out_header
);

#endif
