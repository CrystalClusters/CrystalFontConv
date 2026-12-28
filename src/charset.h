/*
 * @Author: Renascent Adore lizaterop@gmail.com
 * @Date: 2026-12
 * @LastEditors: Renascent Adore lizaterop@gmail.com
 * @LastEditTime: 2026-12
 * @Description: Unicode 标量字符集采集接口。
 * Copyright (c) 2026 by lizaterop@gmail.com, All Rights Reserved.
 */

#ifndef _INCLUDE_CHARSET_H_
#define _INCLUDE_CHARSET_H_

#include <crystal_cluster.h>
#include <cc_dyn.h>

/*
 * 返回码契约：
 *   0  成功
 *  -1  参数或内部布局非法
 *  -2  码点或范围语法非法（含代理区与越界）
 *  -3  UTF-8 编码非法
 *  -4  文本文件读取失败
 *  -5  内存分配或扩容失败
 */
CCBOOL charset_is_scalar(CCUINT32 codepoint);
CCINT32 charset_add_codepoint(CCDyn *set, CCUINT32 codepoint);
CCINT32 charset_add_range(CCDyn *set, const char *spec);
CCINT32 charset_add_utf8_bytes(
    CCDyn *set,
    const CCUINT8 *bytes,
    CCUINT64 size
);
CCINT32 charset_add_text_file(CCDyn *set, const char *path);
CCINT32 charset_sort_unique(CCDyn *set);

#endif
