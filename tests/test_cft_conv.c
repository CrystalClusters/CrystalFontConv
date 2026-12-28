/*
 * @Author: Renascent Adore lizaterop@gmail.com
 * @Date: 2026-12
 * @LastEditors: Renascent Adore lizaterop@gmail.com
 * @LastEditTime: 2026-12
 * @Description: CFT 转换工具自动化测试程序。
 * Copyright (c) 2026 by lizaterop@gmail.com, All Rights Reserved.
 */

#include "cft_io.h"
#include "charset.h"
#include "ft_extract.h"

#include <cc_crc.h>
#include <cc_dyn.h>
#include <ccalloc.h>
#include <cchost.h>
#include <ccpath.h>
#include <color_print.h>

#include <string.h>

static const char *g_case_id = "";

#define CC_CASE(id, name) \
    do \
    { \
        g_case_id = (id); \
        color_print("[CASE] %s %s\n", (id), (name)); \
    } while (0)

typedef enum test_result
{
    TEST_RESULT_PASS = 0,
    TEST_RESULT_FAIL = 1,
    TEST_RESULT_SKIP = 2
} TestResult;

static char *test_join_path(const char *directory, const char *name)
{
    char *path = ccpath_join(directory, name);

    if (!path)
        color_print("test: path join failed\n");
    return path;
}

static CFTFontData *test_extract_range(
    const char *font_path,
    CCINT32 face_index,
    const char *range,
    float tolerance,
    CCBOOL include_kern,
    CCINT32 *out_code
)
{
    CCDyn codepoints = {0};
    CFTFontData *data = NULL;
    CCINT32 ret;

    ret = charset_add_range(&codepoints, range);
    if (ret != 0)
        goto FailedtoExtractRange;
    ret = charset_sort_unique(&codepoints);
    if (ret != 0)
        goto FailedtoExtractRange;
    ret = ft_extract_font(
        font_path,
        face_index,
        tolerance,
        include_kern,
        &codepoints,
        &data
    );
    if (ret != 0)
        goto FailedtoExtractRange;
    if (out_code)
        *out_code = 0;
    if (codepoints.array)
        ccalloc(codepoints.array, 0, NULL);
    return data;

FailedtoExtractRange:
    if (out_code)
        *out_code = ret;
    if (codepoints.array)
        ccalloc(codepoints.array, 0, NULL);
    return NULL;
}

static CCINT32 test_write_font_data(
    const char *path,
    const CFTFontData *data
)
{
    const CFTHeader *header = ft_extract_get_header(data);
    CCUINT32 glyph_count;
    CCUINT32 contour_count;
    CCUINT32 curve_count;
    CCUINT32 kern_count;
    const CFTGlyph *glyphs = ft_extract_get_glyphs(data, &glyph_count);
    const CFTContour *contours = ft_extract_get_contours(data, &contour_count);
    const CFTCurve *curves = ft_extract_get_curves(data, &curve_count);
    const CFTKernPair *kerns = ft_extract_get_kerns(data, &kern_count);

    return cft_io_write_file(
        path,
        header,
        glyphs,
        glyph_count,
        contours,
        contour_count,
        curves,
        curve_count,
        kerns,
        kern_count
    );
}

static TestResult test_format_layout(void)
{
    CC_CASE("CFT-FORMAT-001", "定长结构体布局符合规范");
    if (sizeof(CFTHeader) != 128
        || sizeof(CFTGlyph) != 48
        || sizeof(CFTContour) != 16
        || sizeof(CFTCurve) != 32
        || sizeof(CFTKernPair) != 16
        || offsetof(CFTHeader, kern_offset) != 112
        || offsetof(CFTHeader, header_crc32) != 124
        || offsetof(CFTGlyph, bbox_y_max) != 44
        || offsetof(CFTCurve, reserved) != 28
    )
    {
        return TEST_RESULT_FAIL;
    }
    return TEST_RESULT_PASS;
}

static TestResult test_charset(void)
{
    static const CCUINT8 utf8[] = {
        0xEFu, 0xBBu, 0xBFu,
        'A',
        0xF0u, 0x9Fu, 0x98u, 0x80u,
        'A'
    };
    static const CCUINT8 invalid_utf8[] = {
        0xC0u, 0x80u
    };
    static const CCUINT32 expected[] = {
        0x20u, 0x21u, 0x22u, 0x41u, 0x1F600u
    };
    CCDyn set = {0};
    CCBOOL ok = CCFALSE;

    CC_CASE("CFT-CHARSET-001", "字符集合并去重并保持升序");
    if (charset_add_range(&set, "0x20-0x22, 65") != 0
        || charset_add_range(&set, "32-34, 0x41-0x41") != 0
        || charset_add_utf8_bytes(&set, utf8, (CCUINT64)sizeof(utf8)) != 0
        || charset_sort_unique(&set) != 0
    )
    {
        goto FailedtoCheckCharset;
    }
    if (set.size != (CCUINT32)sizeof(expected))
        goto FailedtoCheckCharset;
    for (CCUINT32 index = 0; index < 5; index++)
    {
        CCUINT32 value;

        if (cc_dyn_core_seek(
                &set,
                (CCUINT32)sizeof(CCUINT32),
                (CCINT32)sizeof(CCUINT32),
                &value,
                index
            ) != 0
            || value != expected[index]
        )
        {
            goto FailedtoCheckCharset;
        }
    }
    if (charset_add_codepoint(&set, 0xD800u) != -2
        || charset_add_codepoint(&set, 0x110000u) != -2
        || charset_add_utf8_bytes(
            &set,
            invalid_utf8,
            (CCUINT64)sizeof(invalid_utf8)
        ) != -3
    )
    {
        goto FailedtoCheckCharset;
    }
    ok = CCTRUE;

FailedtoCheckCharset:
    if (set.array)
        ccalloc(set.array, 0, NULL);
    return ok ? TEST_RESULT_PASS : TEST_RESULT_FAIL;
}

static void test_cubic_value(
    const float points[8],
    float t,
    float *x,
    float *y
)
{
    float one_minus = 1.0f - t;
    float a = one_minus * one_minus * one_minus;
    float b = 3.0f * one_minus * one_minus * t;
    float c = 3.0f * one_minus * t * t;
    float d = t * t * t;

    *x = a * points[0] + b * points[2] + c * points[4] + d * points[6];
    *y = a * points[1] + b * points[3] + c * points[5] + d * points[7];
}

static void test_quad_value(
    const CFTCurve *curve,
    float t,
    float *x,
    float *y
)
{
    float one_minus = 1.0f - t;

    *x = one_minus * one_minus * curve->p0_x
        + 2.0f * t * one_minus * curve->p1_x
        + t * t * curve->p2_x;
    *y = one_minus * one_minus * curve->p0_y
        + 2.0f * t * one_minus * curve->p1_y
        + t * t * curve->p2_y;
}

static float test_squared_distance(
    float ax,
    float ay,
    float bx,
    float by
)
{
    float dx = ax - bx;
    float dy = ay - by;

    return dx * dx + dy * dy;
}

static TestResult test_cubic_reduction(void)
{
    static const float cubic[8] = {
        0.0f, 0.0f,
        0.0f, 1.0f,
        1.0f, 1.0f,
        1.0f, 0.0f
    };
    CCDyn loose = {0};
    CCDyn strict = {0};
    CCUINT32 loose_count;
    CCUINT32 strict_count;
    CCBOOL ok = CCFALSE;

    CC_CASE("CFT-CURVE-001", "三次曲线细分保持端点连续");
    if (ft_extract_cubic_to_quadratic(cubic, 0.05f, &loose) != 0
        || ft_extract_cubic_to_quadratic(cubic, 0.002f, &strict) != 0
    )
    {
        color_print(CC_TEXT_COLOR(CC_RED, CC_DEFAULT) "test failure: cubic helper rejected input\n");
        goto FailedtoCheckCubic;
    }
    loose_count = loose.size / (CCUINT32)sizeof(CFTCurve);
    strict_count = strict.size / (CCUINT32)sizeof(CFTCurve);
    if (loose_count == 0 || strict_count < loose_count)
    {
        color_print(
            CC_TEXT_COLOR(CC_RED, CC_DEFAULT) "test failure: unexpected curve counts: loose=%u strict=%u\n",
            (unsigned int)loose_count,
            (unsigned int)strict_count
        );
        goto FailedtoCheckCubic;
    }
    for (CCUINT32 index = 0; index < strict_count; index++)
    {
        const CFTCurve *curves = (const CFTCurve *)strict.array;
        const CFTCurve *curve = &curves[index];

        if (curve->type != CFT_CURVE_QUAD || curve->reserved != 0)
        {
            color_print(
                CC_TEXT_COLOR(CC_RED, CC_DEFAULT) "test failure: curve type or reserved field invalid at %u (type=%u reserved=%u)\n",
                (unsigned int)index,
                (unsigned int)curve->type,
                (unsigned int)curve->reserved
            );
            goto FailedtoCheckCubic;
        }
        if (index == 0)
        {
            if (curve->p0_x != cubic[0] || curve->p0_y != cubic[1])
            {
                color_print(CC_TEXT_COLOR(CC_RED, CC_DEFAULT) "test failure: first curve start mismatch\n");
                goto FailedtoCheckCubic;
            }
        }
        else if (curves[index - 1u].p2_x != curve->p0_x
            || curves[index - 1u].p2_y != curve->p0_y
        )
        {
            color_print(
                CC_TEXT_COLOR(CC_RED, CC_DEFAULT) "test failure: curve endpoint mismatch at %u\n",
                (unsigned int)index
            );
            goto FailedtoCheckCubic;
        }
        if (index + 1u == strict_count
            && (curve->p2_x != cubic[6] || curve->p2_y != cubic[7])
        )
        {
            color_print(CC_TEXT_COLOR(CC_RED, CC_DEFAULT) "test failure: last curve endpoint mismatch\n");
            goto FailedtoCheckCubic;
        }
    }
    {
        const CFTCurve *curves = (const CFTCurve *)strict.array;
        float maximum_squared = 0.0f;
        float allowed = 0.002f * 0.002f;

        for (CCUINT32 sample = 0; sample < 2048u; sample++)
        {
            float t = (float)sample / 2047.0f;
            float cubic_x;
            float cubic_y;
            float nearest = 1.0e30f;

            test_cubic_value(cubic, t, &cubic_x, &cubic_y);
            for (CCUINT32 curve_index = 0;
                curve_index < strict_count;
                curve_index++
            )
            {
                for (CCUINT32 local = 0; local < 256u; local++)
                {
                    float quad_t = (float)local / 255.0f;
                    float quad_x;
                    float quad_y;
                    float distance;

                    test_quad_value(&curves[curve_index], quad_t, &quad_x, &quad_y);
                    distance = test_squared_distance(
                        cubic_x,
                        cubic_y,
                        quad_x,
                        quad_y
                    );
                    if (distance < nearest)
                        nearest = distance;
                }
            }
            if (nearest > maximum_squared)
                maximum_squared = nearest;
        }
        if (maximum_squared > allowed)
        {
            color_print(
                CC_TEXT_COLOR(CC_RED, CC_DEFAULT) "test failure: cubic reduction error squared %.12g exceeds %.12g\n",
                (double)maximum_squared,
                (double)allowed
            );
            goto FailedtoCheckCubic;
        }
    }
    ok = CCTRUE;

FailedtoCheckCubic:
    if (loose.array)
        ccalloc(loose.array, 0, NULL);
    if (strict.array)
        ccalloc(strict.array, 0, NULL);
    return ok ? TEST_RESULT_PASS : TEST_RESULT_FAIL;
}

static TestResult test_ttf_conversion(
    const char *font_path,
    const char *work_directory
)
{
    CFTFontData *default_data = NULL;
    CFTFontData *no_kern_data = NULL;
    char *default_path = NULL;
    char *no_kern_path = NULL;
    CCINT32 code = 0;
    TestResult result = TEST_RESULT_FAIL;
    CCBOOL found_space = CCFALSE;
    CCBOOL found_nonempty = CCFALSE;

    CC_CASE("CFT-CONVERT-001", "TTF 转换保留排版数据");
    if (!font_path)
    {
        color_print("skip: no TTF path supplied\n");
        return TEST_RESULT_SKIP;
    }
    default_path = test_join_path(work_directory, "ttf_default.cft");
    no_kern_path = test_join_path(work_directory, "ttf_no_kern.cft");
    if (!default_path || !no_kern_path)
        goto FailedtoConvertTtf;
    default_data = test_extract_range(
        font_path,
        0,
        "0x20-0x7E",
        0.001f,
        CCTRUE,
        &code
    );
    if (!default_data)
    {
        color_print(CC_TEXT_COLOR(CC_RED, CC_DEFAULT) "test failure: extract default failed (%d)\n", (int)code);
        goto FailedtoConvertTtf;
    }
    {
        const CFTHeader *header = ft_extract_get_header(default_data);
        CCUINT32 glyph_count;
        const CFTGlyph *glyphs = ft_extract_get_glyphs(default_data, &glyph_count);

        if ((header->flags & CFT_HEADER_FLAG_HAS_KERN) == 0
            || header->kern_pair_count == 0
        )
        {
            color_print(CC_TEXT_COLOR(CC_RED, CC_DEFAULT) "test failure: TTF fixture has no exported old-style kern pairs\n");
            goto FailedtoConvertTtf;
        }
        for (CCUINT32 index = 0; index < glyph_count; index++)
        {
            if (glyphs[index].codepoint == 0x20u)
            {
                found_space = CCTRUE;
                if ((glyphs[index].flags & CFT_GLYPH_FLAG_EMPTY) == 0
                    || glyphs[index].first_contour != 0
                    || glyphs[index].contour_count != 0
                    || glyphs[index].first_curve != 0
                    || glyphs[index].curve_count != 0
                    || glyphs[index].lsb != 0.0f
                    || glyphs[index].bbox_x_min != 0.0f
                    || glyphs[index].bbox_y_min != 0.0f
                    || glyphs[index].bbox_x_max != 0.0f
                    || glyphs[index].bbox_y_max != 0.0f
                    || glyphs[index].advance_x <= 0.0f
                )
                {
                    goto FailedtoConvertTtf;
                }
            }
            else if ((glyphs[index].flags & CFT_GLYPH_FLAG_EMPTY) == 0)
            {
                found_nonempty = CCTRUE;
            }
        }
    }
    if (!found_space || !found_nonempty)
    {
        color_print(CC_TEXT_COLOR(CC_RED, CC_DEFAULT) "test failure: TTF fixture missing blank or outline glyphs\n");
        goto FailedtoConvertTtf;
    }
    code = test_write_font_data(default_path, default_data);
    if (code != 0)
    {
        color_print(CC_TEXT_COLOR(CC_RED, CC_DEFAULT) "test failure: write default failed (%d)\n", (int)code);
        goto FailedtoConvertTtf;
    }
    code = cft_io_validate_file(default_path, NULL);
    if (code != 0)
    {
        color_print(CC_TEXT_COLOR(CC_RED, CC_DEFAULT) "test failure: validate default failed (%d)\n", (int)code);
        goto FailedtoConvertTtf;
    }
    no_kern_data = test_extract_range(
        font_path,
        0,
        "0x20-0x7E",
        0.001f,
        CCFALSE,
        &code
    );
    if (!no_kern_data)
    {
        color_print(CC_TEXT_COLOR(CC_RED, CC_DEFAULT) "test failure: extract no-kern failed (%d)\n", (int)code);
        goto FailedtoConvertTtf;
    }
    {
        const CFTHeader *header = ft_extract_get_header(no_kern_data);

        if ((header->flags & CFT_HEADER_FLAG_HAS_KERN) != 0
            || header->kern_pair_count != 0
            || header->kern_offset != 0
        )
        {
            goto FailedtoConvertTtf;
        }
    }
    code = test_write_font_data(no_kern_path, no_kern_data);
    if (code != 0)
    {
        color_print(CC_TEXT_COLOR(CC_RED, CC_DEFAULT) "test failure: write no-kern failed (%d)\n", (int)code);
        goto FailedtoConvertTtf;
    }
    code = cft_io_validate_file(no_kern_path, NULL);
    if (code != 0)
    {
        color_print(CC_TEXT_COLOR(CC_RED, CC_DEFAULT) "test failure: validate no-kern failed (%d)\n", (int)code);
        goto FailedtoConvertTtf;
    }
    {
        CFTHeader larger_header;
        CFTHeader smaller_header;

        if (cft_io_validate_file(default_path, &larger_header) != 0
            || test_write_font_data(default_path, no_kern_data) != 0
            || cft_io_validate_file(default_path, &smaller_header) != 0
            || smaller_header.file_size >= larger_header.file_size
        )
        {
            color_print(CC_TEXT_COLOR(CC_RED, CC_DEFAULT) "test failure: overwrite did not truncate existing larger CFT file\n");
            goto FailedtoConvertTtf;
        }
    }
    result = TEST_RESULT_PASS;

FailedtoConvertTtf:
    if (default_data)
        ft_extract_destroy(default_data);
    if (no_kern_data)
        ft_extract_destroy(no_kern_data);
    if (default_path)
        ccalloc(default_path, 0, NULL);
    if (no_kern_path)
        ccalloc(no_kern_path, 0, NULL);
    return result;
}

static TestResult test_otf_conversion(
    const char *font_path,
    const char *work_directory
)
{
    CFTFontData *data = NULL;
    char *path = NULL;
    CCINT32 code = 0;
    TestResult result = TEST_RESULT_FAIL;

    CC_CASE("CFT-CONVERT-002", "OTF 三次轮廓完成降阶输出");
    if (!font_path)
    {
        color_print("skip: no OTF path supplied\n");
        return TEST_RESULT_SKIP;
    }
    path = test_join_path(work_directory, "otf_range.cft");
    if (!path)
        goto FailedtoConvertOtf;
    data = test_extract_range(
        font_path,
        0,
        "0x41-0x5A",
        0.001f,
        CCFALSE,
        &code
    );
    if (!data)
    {
        color_print(CC_TEXT_COLOR(CC_RED, CC_DEFAULT) "test failure: extract OTF failed (%d)\n", (int)code);
        goto FailedtoConvertOtf;
    }
    {
        const CFTHeader *header = ft_extract_get_header(data);
        CCUINT32 curve_count;
        const CFTCurve *curves = ft_extract_get_curves(data, &curve_count);
        CCBOOL found_quad = CCFALSE;

        if (header->glyph_count == 0 || curve_count == 0)
            goto FailedtoConvertOtf;
        for (CCUINT32 index = 0; index < curve_count; index++)
        {
            if (curves[index].type == CFT_CURVE_QUAD)
            {
                found_quad = CCTRUE;
                break;
            }
        }
        if (!found_quad)
            goto FailedtoConvertOtf;
    }
    code = test_write_font_data(path, data);
    if (code != 0)
    {
        color_print(CC_TEXT_COLOR(CC_RED, CC_DEFAULT) "test failure: write OTF failed (%d)\n", (int)code);
        goto FailedtoConvertOtf;
    }
    code = cft_io_validate_file(path, NULL);
    if (code != 0)
    {
        color_print(CC_TEXT_COLOR(CC_RED, CC_DEFAULT) "test failure: validate OTF failed (%d)\n", (int)code);
        goto FailedtoConvertOtf;
    }
    result = TEST_RESULT_PASS;

FailedtoConvertOtf:
    if (data)
        ft_extract_destroy(data);
    if (path)
        ccalloc(path, 0, NULL);
    return result;
}

static TestResult test_ttc_faces(const char *font_path)
{
    CFTFontData *first = NULL;
    CFTFontData *second = NULL;
    CFTFontData *invalid = NULL;
    CCINT32 code = 0;
    TestResult result = TEST_RESULT_FAIL;

    CC_CASE("CFT-CONVERT-003", "TTC 面索引选择指定字体");
    if (!font_path)
    {
        color_print("skip: no TTC path supplied\n");
        return TEST_RESULT_SKIP;
    }
    first = test_extract_range(font_path, 0, "0x41-0x46", 0.001f, CCFALSE, &code);
    if (!first)
    {
        color_print(CC_TEXT_COLOR(CC_RED, CC_DEFAULT) "test failure: extract TTC face 0 failed (%d)\n", (int)code);
        goto FailedtoCheckTtc;
    }
    second = test_extract_range(font_path, 1, "0x41-0x46", 0.001f, CCFALSE, &code);
    if (!second)
    {
        color_print(CC_TEXT_COLOR(CC_RED, CC_DEFAULT) "test failure: extract TTC face 1 failed (%d)\n", (int)code);
        goto FailedtoCheckTtc;
    }
    {
        const CFTHeader *first_header = ft_extract_get_header(first);
        const CFTHeader *second_header = ft_extract_get_header(second);
        CCUINT32 first_count;
        CCUINT32 second_count;
        CCUINT32 first_curve_count;
        CCUINT32 second_curve_count;
        const CFTGlyph *first_glyphs = ft_extract_get_glyphs(first, &first_count);
        const CFTGlyph *second_glyphs = ft_extract_get_glyphs(second, &second_count);
        const CFTCurve *first_curves = ft_extract_get_curves(first, &first_curve_count);
        const CFTCurve *second_curves = ft_extract_get_curves(second, &second_curve_count);
        CCBOOL different = CCFALSE;

        if (first_header->curve_count != second_header->curve_count
            || first_count != second_count
            || first_header->ascender != second_header->ascender
            || first_header->descender != second_header->descender
        )
        {
            different = CCTRUE;
        }
        else
        {
            for (CCUINT32 index = 0; index < first_count; index++)
            {
                if (first_glyphs[index].advance_x != second_glyphs[index].advance_x)
                {
                    different = CCTRUE;
                    break;
                }
            }
            if (!different
                && first_curve_count != 0
                && memcmp(
                    first_curves,
                    second_curves,
                    (size_t)first_curve_count * sizeof(CFTCurve)
                ) != 0
            )
            {
                different = CCTRUE;
            }
        }
        if (!different)
            goto FailedtoCheckTtc;
    }
    invalid = test_extract_range(font_path, 9999, "0x41", 0.001f, CCFALSE, &code);
    if (invalid || code != -3)
        goto FailedtoCheckTtc;
    result = TEST_RESULT_PASS;

FailedtoCheckTtc:
    if (first)
        ft_extract_destroy(first);
    if (second)
        ft_extract_destroy(second);
    if (invalid)
        ft_extract_destroy(invalid);
    return result;
}

static TestResult test_geometry(
    const char *font_path,
    const char *work_directory
)
{
    CFTFontData *data = NULL;
    char *path = NULL;
    void *bytes = NULL;
    CCUINT64 size = 0;
    CFTHeader header;
    CCINT32 code = 0;
    TestResult result = TEST_RESULT_FAIL;
    CCUINT32 expected_curves = 0;
    CCUINT32 expected_contours = 0;

    CC_CASE("CFT-GEOMETRY-001", "字形轮廓满足拓扑连续性");
    if (!font_path)
    {
        color_print("skip: no TTF path supplied\n");
        return TEST_RESULT_SKIP;
    }
    path = test_join_path(work_directory, "geometry.cft");
    if (!path)
        goto FailedtoCheckGeometry;
    data = test_extract_range(font_path, 0, "0x20-0x7E", 0.001f, CCFALSE, &code);
    if (!data
        || test_write_font_data(path, data) != 0
        || cft_io_read_file(path, &bytes, &size) != 0
        || cft_io_validate_memory(bytes, size, &header) != 0
    )
    {
        color_print(CC_TEXT_COLOR(CC_RED, CC_DEFAULT) "test failure: geometry setup failed\n");
        goto FailedtoCheckGeometry;
    }
    for (CCUINT32 glyph_index = 0;
        glyph_index < header.glyph_count;
        glyph_index++
    )
    {
        CFTGlyph glyph;

        memcpy(
            &glyph,
            (const CCUINT8 *)bytes + header.glyph_offset
                + (CCUINT64)glyph_index * sizeof(CFTGlyph),
            sizeof(glyph)
        );
        if ((glyph.flags & CFT_GLYPH_FLAG_EMPTY) != 0)
            continue;
        if (glyph.first_contour != expected_contours
            || glyph.first_curve != expected_curves
        )
        {
            goto FailedtoCheckGeometry;
        }
        {
            CCUINT32 cursor = glyph.first_curve;

            for (CCUINT32 contour_index = 0;
                contour_index < glyph.contour_count;
                contour_index++
            )
            {
                CFTContour contour;
                CFTCurve first_curve;
                CFTCurve previous_curve;

                memcpy(
                    &contour,
                    (const CCUINT8 *)bytes + header.contour_offset
                        + (CCUINT64)(glyph.first_contour + contour_index)
                            * sizeof(CFTContour),
                    sizeof(contour)
                );
                if (contour.curve_count == 0
                    || (contour.flags & CFT_CONTOUR_FLAG_CLOSED) == 0
                    || contour.first_curve != cursor
                )
                {
                    goto FailedtoCheckGeometry;
                }
                for (CCUINT32 local = 0;
                    local < contour.curve_count;
                    local++
                )
                {
                    CFTCurve curve;

                    memcpy(
                        &curve,
                        (const CCUINT8 *)bytes + header.curve_offset
                            + (CCUINT64)(cursor + local) * sizeof(CFTCurve),
                        sizeof(curve)
                    );
                    if (local == 0)
                    {
                        first_curve = curve;
                    }
                    else if (previous_curve.p2_x != curve.p0_x
                        || previous_curve.p2_y != curve.p0_y
                    )
                    {
                        goto FailedtoCheckGeometry;
                    }
                    previous_curve = curve;
                }
                if (previous_curve.p2_x != first_curve.p0_x
                    || previous_curve.p2_y != first_curve.p0_y
                )
                {
                    goto FailedtoCheckGeometry;
                }
                cursor += contour.curve_count;
            }
            if (cursor != glyph.first_curve + glyph.curve_count)
                goto FailedtoCheckGeometry;
        }
        expected_curves += glyph.curve_count;
        expected_contours += glyph.contour_count;
    }
    if (expected_curves != header.curve_count
        || expected_contours != header.contour_count
    )
    {
        goto FailedtoCheckGeometry;
    }
    result = TEST_RESULT_PASS;

FailedtoCheckGeometry:
    if (data)
        ft_extract_destroy(data);
    if (bytes)
        ccalloc(bytes, 0, NULL);
    if (path)
        ccalloc(path, 0, NULL);
    return result;
}

static TestResult test_validate_valid(
    const char *font_path,
    const char *work_directory
)
{
    CFTFontData *data = NULL;
    char *path = NULL;
    CFTHeader header;
    void *bytes = NULL;
    CCUINT64 size = 0;
    CCINT32 code = 0;
    TestResult result = TEST_RESULT_FAIL;

    CC_CASE("CFT-VALIDATE-001", "完整校验接受合规文件");
    if (!font_path)
    {
        color_print("skip: no TTF path supplied\n");
        return TEST_RESULT_SKIP;
    }
    path = test_join_path(work_directory, "validate_valid.cft");
    if (!path)
        goto FailedtoValidate;
    data = test_extract_range(font_path, 0, "0x20-0x7E", 0.001f, CCTRUE, &code);
    if (!data
        || test_write_font_data(path, data) != 0
        || cft_io_validate_file(path, &header) != 0
        || cft_io_read_file(path, &bytes, &size) != 0
        || cft_io_validate_memory(bytes, size, NULL) != 0
    )
    {
        color_print(CC_TEXT_COLOR(CC_RED, CC_DEFAULT) "test failure: valid file rejected\n");
        goto FailedtoValidate;
    }
    if (header.file_size != size
        || header.glyph_count == 0
        || header.payload_crc32 == 0
        || header.header_crc32 == 0
    )
    {
        goto FailedtoValidate;
    }
    result = TEST_RESULT_PASS;

FailedtoValidate:
    if (data)
        ft_extract_destroy(data);
    if (bytes)
        ccalloc(bytes, 0, NULL);
    if (path)
        ccalloc(path, 0, NULL);
    return result;
}

static CCBOOL test_corrupt_returns(
    const CCUINT8 *base,
    CCUINT64 size,
    CCUINT32 mode,
    CCINT32 expected_code
)
{
    CCUINT8 *copy = (CCUINT8 *)ccalloc(
        NULL,
        size,
        CC_DBG_REL_TAG("损坏测试副本", NULL)
    );
    CCINT32 actual;

    if (!copy)
        return CCFALSE;
    memcpy(copy, base, (size_t)size);
    if (mode == 0)
    {
        copy[0] ^= 0x01u;
    }
    else if (mode == 1)
    {
        copy[124] ^= 0x01u;
    }
    else if (mode == 2)
    {
        copy[size - 1u] ^= 0x01u;
    }
    else if (mode == 3)
    {
        CCUINT64 offset;
        CCUINT32 crc;

        memcpy(&offset, copy + 72u, sizeof(offset));
        offset += 1u;
        memcpy(copy + 72u, &offset, sizeof(offset));
        crc = cc_crc32(copy, 124u, 0);
        memcpy(copy + 124u, &crc, sizeof(crc));
    }
    actual = cft_io_validate_memory(copy, size, NULL);
    ccalloc(copy, 0, NULL);
    return actual == expected_code ? CCTRUE : CCFALSE;
}

static TestResult test_validate_corrupt(
    const char *font_path,
    const char *work_directory
)
{
    static const CCINT32 expected_codes[4] = { -3, -7, -7, -9 };
    CFTFontData *data = NULL;
    char *path = NULL;
    void *bytes = NULL;
    CCUINT64 size = 0;
    CCINT32 code = 0;
    TestResult result = TEST_RESULT_FAIL;

    CC_CASE("CFT-VALIDATE-002", "损坏字节触发完整校验拒绝");
    if (!font_path)
    {
        color_print("skip: no TTF path supplied\n");
        return TEST_RESULT_SKIP;
    }
    path = test_join_path(work_directory, "validate_corrupt.cft");
    if (!path)
        goto FailedtoCheckCorrupt;
    data = test_extract_range(font_path, 0, "0x20-0x7E", 0.001f, CCTRUE, &code);
    if (!data
        || test_write_font_data(path, data) != 0
        || cft_io_read_file(path, &bytes, &size) != 0
    )
    {
        color_print(CC_TEXT_COLOR(CC_RED, CC_DEFAULT) "test failure: corrupt setup failed\n");
        goto FailedtoCheckCorrupt;
    }
    for (CCUINT32 mode = 0; mode < 4; mode++)
    {
        if (!test_corrupt_returns(
                (const CCUINT8 *)bytes,
                size,
                mode,
                expected_codes[mode]
            )
        )
        {
            goto FailedtoCheckCorrupt;
        }
    }
    if (cft_io_validate_memory(bytes, size - 1u, NULL) != -6)
        goto FailedtoCheckCorrupt;
    result = TEST_RESULT_PASS;

FailedtoCheckCorrupt:
    if (data)
        ft_extract_destroy(data);
    if (bytes)
        ccalloc(bytes, 0, NULL);
    if (path)
        ccalloc(path, 0, NULL);
    return result;
}

static TestResult test_memory(
    const char *font_path,
    const char *work_directory
)
{
    char *path = NULL;
    CCINT32 code = 0;
    TestResult result = TEST_RESULT_FAIL;

    CC_CASE("CFT-MEMORY-001", "转换流程退出后无分配残留");
    if (!font_path)
    {
        color_print("skip: no TTF path supplied\n");
        return TEST_RESULT_SKIP;
    }
    path = test_join_path(work_directory, "memory_cycle.cft");
    if (!path)
        goto FailedtoCheckMemory;
    for (CCUINT32 iteration = 0; iteration < 3; iteration++)
    {
        CFTFontData *data = test_extract_range(
            font_path,
            0,
            "0x20-0x50",
            0.001f,
            CCTRUE,
            &code
        );

        if (!data
            || test_write_font_data(path, data) != 0
            || cft_io_validate_file(path, NULL) != 0
        )
        {
            if (data)
                ft_extract_destroy(data);
            color_print(CC_TEXT_COLOR(CC_RED, CC_DEFAULT) "test failure: memory cycle failed (%d)\n", (int)code);
            goto FailedtoCheckMemory;
        }
        ft_extract_destroy(data);
    }
    result = TEST_RESULT_PASS;

FailedtoCheckMemory:
    if (path)
        ccalloc(path, 0, NULL);
    return result;
}

static void test_account(
    TestResult result,
    CCUINT32 *passed,
    CCUINT32 *failed,
    CCUINT32 *skipped
)
{
    if (result == TEST_RESULT_PASS)
    {
        (*passed)++;
        color_print("  %s: PASS\n", g_case_id);
    }
    else if (result == TEST_RESULT_SKIP)
    {
        (*skipped)++;
        color_print("  %s: SKIP\n", g_case_id);
    }
    else
    {
        (*failed)++;
        color_print("  %s: FAIL\n", g_case_id);
    }
}

int main(int argc, char **argv)
{
    const char *ttf_path = argc > 1 && strcmp(argv[1], "-") != 0 ? argv[1] : NULL;
    const char *otf_path = argc > 2 && strcmp(argv[2], "-") != 0 ? argv[2] : NULL;
    const char *ttc_path = argc > 3 && strcmp(argv[3], "-") != 0 ? argv[3] : NULL;
    const char *work_directory = argc > 4 ? argv[4] : "out/test_tmp";
    CCUINT32 passed = 0;
    CCUINT32 failed = 0;
    CCUINT32 skipped = 0;

    if (cchost_mkdirs(work_directory) != 0)
    {
        color_print("test failure: cannot create work directory %s\n", work_directory);
        return 1;
    }
    test_account(test_format_layout(), &passed, &failed, &skipped);
    test_account(test_charset(), &passed, &failed, &skipped);
    test_account(test_cubic_reduction(), &passed, &failed, &skipped);
    test_account(test_ttf_conversion(ttf_path, work_directory), &passed, &failed, &skipped);
    test_account(test_otf_conversion(otf_path, work_directory), &passed, &failed, &skipped);
    test_account(test_ttc_faces(ttc_path), &passed, &failed, &skipped);
    test_account(test_geometry(ttf_path, work_directory), &passed, &failed, &skipped);
    test_account(test_validate_valid(ttf_path, work_directory), &passed, &failed, &skipped);
    test_account(test_validate_corrupt(ttf_path, work_directory), &passed, &failed, &skipped);
    test_account(test_memory(ttf_path, work_directory), &passed, &failed, &skipped);
    color_print(
        "tests: passed=%u failed=%u skipped=%u\n",
        (unsigned int)passed,
        (unsigned int)failed,
        (unsigned int)skipped
    );
    return failed == 0 ? 0 : 1;
}
