/*
 * @Author: Renascent Adore lizaterop@gmail.com
 * @Date: 2026-12
 * @LastEditors: Renascent Adore lizaterop@gmail.com
 * @LastEditTime: 2026-12
 * @Description: CFT 文件序列化与完整校验实现。
 * Copyright (c) 2026 by lizaterop@gmail.com, All Rights Reserved.
 */

#include "cft_io.h"

#include "charset.h"

#include <cc_crc.h>
#include <ccalloc.h>
#include <ccfiles.h>
#include <cchost.h>
#include <ccpath.h>

#include <stdio.h>
#include <string.h>

typedef struct cft_section_check
{
    CCUINT32 count;
    CCUINT64 offset;
    CCUINT64 entry_size;
    CCUINT64 end;
} CftSectionCheck;

static CCBOOL cft_float_is_finite(float value)
{
    union
    {
        float    value;
        CCUINT32 bits;
    } raw;

    raw.value = value;
    return (raw.bits & 0x7F800000u) != 0x7F800000u;
}

static CCBOOL cft_header_metrics_valid(const CFTHeader *header)
{
    if (header->units_per_em == 0)
        return CCFALSE;
    if (!cft_float_is_finite(header->curve_tolerance)
        || header->curve_tolerance <= 0.0f
    )
    {
        return CCFALSE;
    }
    if (!cft_float_is_finite(header->ascender)
        || !cft_float_is_finite(header->descender)
        || !cft_float_is_finite(header->line_height)
        || !cft_float_is_finite(header->underline_position)
        || !cft_float_is_finite(header->underline_thickness)
        || !cft_float_is_finite(header->bbox_x_min)
        || !cft_float_is_finite(header->bbox_y_min)
        || !cft_float_is_finite(header->bbox_x_max)
        || !cft_float_is_finite(header->bbox_y_max)
    )
    {
        return CCFALSE;
    }
    return CCTRUE;
}

static CCINT32 cft_layout_section(
    CCUINT64 *file_size,
    CCUINT32 count,
    CCUINT64 entry_size,
    CCUINT64 *offset
)
{
    CCUINT64 aligned;
    CCUINT64 payload_size;

    if (count == 0)
    {
        *offset = 0;
        return 0;
    }
    if (*file_size > ~(CCUINT64)0 - (CFT_SECTION_ALIGN - 1u))
        return -9;
    aligned = (*file_size + (CFT_SECTION_ALIGN - 1u))
        & ~(CCUINT64)(CFT_SECTION_ALIGN - 1u);
    if ((CCUINT64)count > (~(CCUINT64)0 - aligned) / entry_size)
        return -9;
    payload_size = (CCUINT64)count * entry_size;
    *offset = aligned;
    *file_size = aligned + payload_size;
    return 0;
}

static CCINT32 cft_write_bytes(
    const char *path,
    const CCUINT8 *data,
    CCUINT64 size
)
{
    char *resolved = NULL;
    char *tmp_path = NULL;
    FILE *seed_file = NULL;
    CCFiles *fs = NULL;
    CCINT32 ret = -2;
    CCBOOL tmp_created = CCFALSE;
    CCUINT64 tmp_len;

    if (!path || !data)
        return -1;
    resolved = ccpath_resolve(path, NULL);
    if (!resolved)
        goto FailedtoResolve;
    tmp_len = (CCUINT64)strlen(resolved) + (CCUINT64)strlen(".cft_tmp") + 1u;
    tmp_path = (char *)ccalloc(
        NULL,
        tmp_len,
        CC_DBG_REL_TAG("CFT 临时输出路径", NULL)
    );
    if (!tmp_path)
    {
        ret = -12;
        goto FailedtoAllocTmpPath;
    }
    memcpy(tmp_path, resolved, strlen(resolved));
    memcpy(
        tmp_path + strlen(resolved),
        ".cft_tmp",
        strlen(".cft_tmp") + 1u
    );
    seed_file = fopen(tmp_path, "wb");
    if (!seed_file)
        goto FailedtoCreateTmp;
    tmp_created = CCTRUE;
    if (fclose(seed_file) != 0)
    {
        seed_file = NULL;
        goto FailedtoCreateTmp;
    }
    seed_file = NULL;
    fs = ccfiles_create();
    if (!fs)
    {
        ret = -12;
        goto FailedtoCreateFiles;
    }
    if (ccfiles_mount(fs, "/cft_out", tmp_path, CC_FS_MOUNT_FILE) != CC_FS_OK)
        goto FailedtoWrite;
    if (ccfiles_open(fs, "/cft_out") != CC_FS_OK)
        goto FailedtoWrite;
    {
        CCUINT64 offset = 0;

        while (offset < size)
        {
            CCUINT64 remaining = size - offset;
            CCUINT64 chunk = remaining > 0x40000000u ? 0x40000000u : remaining;
            CCINT64 written = ccfiles_write(fs, data + offset, offset, chunk);

            if (written <= 0 || (CCUINT64)written > chunk)
                goto FailedtoWrite;
            offset += (CCUINT64)written;
        }
    }
    if (ccfiles_flush(fs) != CC_FS_OK)
        goto FailedtoWrite;
    ccfiles_destroy(fs);
    fs = NULL;
    if (cchost_move(tmp_path, resolved) != CC_HOST_OK)
        goto FailedtoMove;
    ccalloc(tmp_path, 0, NULL);
    ccalloc(resolved, 0, NULL);
    return 0;

FailedtoMove:
FailedtoWrite:
    if (fs)
        ccfiles_destroy(fs);
FailedtoCreateFiles:
FailedtoCreateTmp:
    if (seed_file)
        fclose(seed_file);
    if (tmp_created)
        cchost_remove(tmp_path);
    ccalloc(tmp_path, 0, NULL);
FailedtoAllocTmpPath:
    ccalloc(resolved, 0, NULL);
FailedtoResolve:
    return ret;
}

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
)
{
    CFTHeader output;
    CCUINT64 file_size = CFT_HEADER_SIZE;
    CCUINT8 *buffer = NULL;
    CCUINT32 payload_crc;
    CCUINT32 header_crc;
    CCINT32 ret;

    if (!path || !header
        || (glyph_count != 0 && !glyphs)
        || (contour_count != 0 && !contours)
        || (curve_count != 0 && !curves)
        || (kern_count != 0 && !kerns)
    )
    {
        return -1;
    }
    if (!cft_header_metrics_valid(header))
        return -8;
    output = *header;
    output.magic[0] = CFT_MAGIC_0;
    output.magic[1] = CFT_MAGIC_1;
    output.magic[2] = CFT_MAGIC_2;
    output.magic[3] = CFT_MAGIC_3;
    output.version_major = CFT_VERSION_MAJOR;
    output.version_minor = CFT_VERSION_MINOR;
    output.flags = kern_count > 0 ? CFT_HEADER_FLAG_HAS_KERN : 0u;
    output.header_size = CFT_HEADER_SIZE;
    output.glyph_count = glyph_count;
    output.contour_count = contour_count;
    output.curve_count = curve_count;
    output.kern_pair_count = kern_count;
    output.reserved0 = 0;
    output.payload_crc32 = 0;
    output.header_crc32 = 0;
    if (cft_layout_section(
            &file_size,
            glyph_count,
            (CCUINT64)sizeof(CFTGlyph),
            &output.glyph_offset
        ) != 0
        || cft_layout_section(
            &file_size,
            contour_count,
            (CCUINT64)sizeof(CFTContour),
            &output.contour_offset
        ) != 0
        || cft_layout_section(
            &file_size,
            curve_count,
            (CCUINT64)sizeof(CFTCurve),
            &output.curve_offset
        ) != 0
        || cft_layout_section(
            &file_size,
            kern_count,
            (CCUINT64)sizeof(CFTKernPair),
            &output.kern_offset
        ) != 0
    )
    {
        return -9;
    }
    output.file_size = file_size;
    buffer = (CCUINT8 *)ccalloc(
        NULL,
        file_size,
        CC_DBG_REL_TAG("CFT 输出缓冲", NULL)
    );
    if (!buffer)
        return -12;
    memset(buffer, 0, (size_t)file_size);
    memcpy(buffer, &output, sizeof(output));
    if (glyph_count != 0)
    {
        memcpy(
            buffer + output.glyph_offset,
            glyphs,
            (size_t)glyph_count * sizeof(*glyphs)
        );
    }
    if (contour_count != 0)
    {
        memcpy(
            buffer + output.contour_offset,
            contours,
            (size_t)contour_count * sizeof(*contours)
        );
    }
    if (curve_count != 0)
    {
        memcpy(
            buffer + output.curve_offset,
            curves,
            (size_t)curve_count * sizeof(*curves)
        );
    }
    if (kern_count != 0)
    {
        memcpy(
            buffer + output.kern_offset,
            kerns,
            (size_t)kern_count * sizeof(*kerns)
        );
    }
    payload_crc = file_size > CFT_HEADER_SIZE
        ? cc_crc32(
            buffer + CFT_HEADER_SIZE,
            file_size - CFT_HEADER_SIZE,
            0
        )
        : 0;
    memcpy(buffer + 120u, &payload_crc, sizeof(payload_crc));
    header_crc = cc_crc32(buffer, 124u, 0);
    memcpy(buffer + 124u, &header_crc, sizeof(header_crc));
    ret = cft_io_validate_memory(buffer, file_size, NULL);
    if (ret != 0)
        goto FailedtoAllocBuffer;
    ret = cft_write_bytes(path, buffer, file_size);

FailedtoAllocBuffer:
    ccalloc(buffer, 0, NULL);
    return ret;
}

CCINT32 cft_io_read_file(
    const char *path,
    void **data,
    CCUINT64 *size
)
{
    if (!path || !data || !size)
        return -1;
    *data = NULL;
    *size = 0;
    if (cchost_read_all(path, data, size) != 0 || !*data)
        return -2;
    return 0;
}

static CCBOOL cft_section_end(
    CCUINT64 offset,
    CCUINT32 count,
    CCUINT64 entry_size,
    CCUINT64 file_size,
    CCUINT64 *end
)
{
    CCUINT64 payload_size;

    if (count == 0 || offset > file_size)
        return CCFALSE;
    if ((CCUINT64)count > (~(CCUINT64)0 - offset) / entry_size)
        return CCFALSE;
    payload_size = (CCUINT64)count * entry_size;
    if (payload_size > file_size - offset)
        return CCFALSE;
    *end = offset + payload_size;
    return CCTRUE;
}

static void cft_include_point(
    float x,
    float y,
    float *min_x,
    float *min_y,
    float *max_x,
    float *max_y
)
{
    if (x < *min_x)
        *min_x = x;
    if (y < *min_y)
        *min_y = y;
    if (x > *max_x)
        *max_x = x;
    if (y > *max_y)
        *max_y = y;
}

static float cft_quad_value(float p0, float p1, float p2, float t)
{
    float one_minus = 1.0f - t;

    return one_minus * one_minus * p0
        + 2.0f * t * one_minus * p1
        + t * t * p2;
}

static void cft_include_quad_extremum(
    float p0,
    float p1,
    float p2,
    CCBOOL is_x,
    float *min_x,
    float *min_y,
    float *max_x,
    float *max_y
)
{
    float denominator = p0 - 2.0f * p1 + p2;

    if (denominator == 0.0f)
        return;
    {
        float t = (p0 - p1) / denominator;

        if (t <= 0.0f || t >= 1.0f)
            return;
        if (is_x)
        {
            float x = cft_quad_value(p0, p1, p2, t);

            if (x < *min_x)
                *min_x = x;
            if (x > *max_x)
                *max_x = x;
        }
        else
        {
            float y = cft_quad_value(p0, p1, p2, t);

            if (y < *min_y)
                *min_y = y;
            if (y > *max_y)
                *max_y = y;
        }
    }
}

static CCBOOL cft_float_close(float first, float second)
{
    float difference = first - second;

    if (difference < 0.0f)
        difference = -difference;
    return difference <= 0.000001f ? CCTRUE : CCFALSE;
}

CCINT32 cft_io_validate_memory(
    const void *data,
    CCUINT64 size,
    CFTHeader *out_header
)
{
    const CCUINT8 *bytes = (const CCUINT8 *)data;
    CFTHeader header;
    CftSectionCheck sections[4];
    CCUINT32 expected_contours = 0;
    CCUINT32 expected_curves = 0;

    if (!data || size < CFT_HEADER_SIZE)
        return -1;
    memcpy(&header, bytes, sizeof(header));
    if (header.magic[0] != CFT_MAGIC_0
        || header.magic[1] != CFT_MAGIC_1
        || header.magic[2] != CFT_MAGIC_2
        || header.magic[3] != CFT_MAGIC_3
    )
    {
        return -3;
    }
    if (header.version_major != CFT_VERSION_MAJOR)
        return -4;
    if (header.header_size != CFT_HEADER_SIZE)
        return -5;
    if (header.file_size != size)
        return -6;
    if (cc_crc32(bytes, 124u, 0) != header.header_crc32)
        return -7;
    if (size > CFT_HEADER_SIZE)
    {
        if (cc_crc32(bytes + CFT_HEADER_SIZE, size - CFT_HEADER_SIZE, 0)
            != header.payload_crc32
        )
        {
            return -7;
        }
    }
    else if (header.payload_crc32 != 0)
    {
        return -7;
    }
    if (!cft_header_metrics_valid(&header))
        return -8;
    sections[0].count = header.glyph_count;
    sections[0].offset = header.glyph_offset;
    sections[0].entry_size = (CCUINT64)sizeof(CFTGlyph);
    sections[1].count = header.contour_count;
    sections[1].offset = header.contour_offset;
    sections[1].entry_size = (CCUINT64)sizeof(CFTContour);
    sections[2].count = header.curve_count;
    sections[2].offset = header.curve_offset;
    sections[2].entry_size = (CCUINT64)sizeof(CFTCurve);
    sections[3].count = header.kern_pair_count;
    sections[3].offset = header.kern_offset;
    sections[3].entry_size = (CCUINT64)sizeof(CFTKernPair);
    for (CCUINT32 index = 0; index < 4; index++)
    {
        if (sections[index].count == 0)
        {
            if (sections[index].offset != 0)
                return -9;
            sections[index].end = 0;
            continue;
        }
        if (sections[index].offset < CFT_HEADER_SIZE
            || sections[index].offset % CFT_SECTION_ALIGN != 0
        )
        {
            return -9;
        }
        if (!cft_section_end(
                sections[index].offset,
                sections[index].count,
                sections[index].entry_size,
                header.file_size,
                &sections[index].end
            )
        )
        {
            return -9;
        }
    }
    {
        CCUINT64 previous_end = CFT_HEADER_SIZE;

        for (CCUINT32 index = 0; index < 4; index++)
        {
            if (sections[index].count == 0)
                continue;
            if (sections[index].offset < previous_end)
                return -9;
            previous_end = sections[index].end;
        }
    }
    if (((header.flags & CFT_HEADER_FLAG_HAS_KERN) != 0)
        != (header.kern_pair_count > 0)
    )
    {
        return -10;
    }
    for (CCUINT32 glyph_index = 0; glyph_index < header.glyph_count; glyph_index++)
    {
        CFTGlyph glyph;
        CCUINT64 glyph_offset = header.glyph_offset
            + (CCUINT64)glyph_index * sizeof(CFTGlyph);

        memcpy(&glyph, bytes + glyph_offset, sizeof(glyph));
        if (!charset_is_scalar(glyph.codepoint))
            return -11;
        if (glyph_index > 0)
        {
            CFTGlyph previous;

            memcpy(
                &previous,
                bytes + header.glyph_offset
                    + (CCUINT64)(glyph_index - 1u) * sizeof(CFTGlyph),
                sizeof(previous)
            );
            if (glyph.codepoint <= previous.codepoint)
                return -11;
        }
        if (!cft_float_is_finite(glyph.advance_x)
            || !cft_float_is_finite(glyph.lsb)
            || !cft_float_is_finite(glyph.bbox_x_min)
            || !cft_float_is_finite(glyph.bbox_y_min)
            || !cft_float_is_finite(glyph.bbox_x_max)
            || !cft_float_is_finite(glyph.bbox_y_max)
        )
        {
            return -11;
        }
        if ((glyph.flags & CFT_GLYPH_FLAG_EMPTY) != 0)
        {
            if (glyph.first_contour != 0
                || glyph.contour_count != 0
                || glyph.first_curve != 0
                || glyph.curve_count != 0
                || glyph.lsb != 0.0f
                || glyph.bbox_x_min != 0.0f
                || glyph.bbox_y_min != 0.0f
                || glyph.bbox_x_max != 0.0f
                || glyph.bbox_y_max != 0.0f
            )
            {
                return -11;
            }
            continue;
        }
        if (glyph.first_contour != expected_contours
            || glyph.first_curve != expected_curves
        )
        {
            return -11;
        }
        if (glyph.contour_count == 0 || glyph.curve_count == 0
            || glyph.first_contour > header.contour_count
            || glyph.contour_count > header.contour_count - glyph.first_contour
            || glyph.first_curve > header.curve_count
            || glyph.curve_count > header.curve_count - glyph.first_curve
        )
        {
            return -11;
        }
        {
            CCUINT32 curve_cursor = glyph.first_curve;
            CCUINT32 curve_limit = glyph.first_curve + glyph.curve_count;
            CCBOOL has_actual_bounds = CCFALSE;
            float actual_min_x = 0.0f;
            float actual_min_y = 0.0f;
            float actual_max_x = 0.0f;
            float actual_max_y = 0.0f;

            for (CCUINT32 contour_index = 0;
                contour_index < glyph.contour_count;
                contour_index++
            )
            {
                CFTContour contour;
                CCUINT64 contour_offset = header.contour_offset
                    + (CCUINT64)(glyph.first_contour + contour_index)
                        * sizeof(CFTContour);
                CCBOOL has_previous = CCFALSE;
                float previous_x = 0.0f;
                float previous_y = 0.0f;
                float first_curve_x = 0.0f;
                float first_curve_y = 0.0f;

                memcpy(&contour, bytes + contour_offset, sizeof(contour));
                if (contour.curve_count == 0
                    || (contour.flags & CFT_CONTOUR_FLAG_CLOSED) == 0
                    || contour.first_curve != curve_cursor
                    || contour.curve_count > curve_limit - curve_cursor
                )
                {
                    return -11;
                }
                for (CCUINT32 local_index = 0;
                    local_index < contour.curve_count;
                    local_index++
                )
                {
                    CFTCurve curve;
                    CCUINT64 curve_offset = header.curve_offset
                        + (CCUINT64)(curve_cursor + local_index)
                            * sizeof(CFTCurve);

                    memcpy(&curve, bytes + curve_offset, sizeof(curve));
                    if (curve.type != CFT_CURVE_LINE
                        && curve.type != CFT_CURVE_QUAD
                    )
                    {
                        return -11;
                    }
                    if (!cft_float_is_finite(curve.p0_x)
                        || !cft_float_is_finite(curve.p0_y)
                        || !cft_float_is_finite(curve.p1_x)
                        || !cft_float_is_finite(curve.p1_y)
                        || !cft_float_is_finite(curve.p2_x)
                        || !cft_float_is_finite(curve.p2_y)
                    )
                    {
                        return -11;
                    }
                    if (curve.type == CFT_CURVE_LINE
                        && (!cft_float_close(
                                curve.p1_x,
                                0.5f * (curve.p0_x + curve.p2_x)
                            )
                            || !cft_float_close(
                                curve.p1_y,
                                0.5f * (curve.p0_y + curve.p2_y)
                            ))
                    )
                    {
                        return -11;
                    }
                    if (!has_previous)
                    {
                        first_curve_x = curve.p0_x;
                        first_curve_y = curve.p0_y;
                    }
                    else if (previous_x != curve.p0_x || previous_y != curve.p0_y)
                    {
                        return -11;
                    }
                    if (!has_actual_bounds)
                    {
                        actual_min_x = curve.p0_x;
                        actual_max_x = curve.p0_x;
                        actual_min_y = curve.p0_y;
                        actual_max_y = curve.p0_y;
                        has_actual_bounds = CCTRUE;
                    }
                    cft_include_point(
                        curve.p0_x,
                        curve.p0_y,
                        &actual_min_x,
                        &actual_min_y,
                        &actual_max_x,
                        &actual_max_y
                    );
                    cft_include_point(
                        curve.p2_x,
                        curve.p2_y,
                        &actual_min_x,
                        &actual_min_y,
                        &actual_max_x,
                        &actual_max_y
                    );
                    if (curve.type == CFT_CURVE_QUAD)
                    {
                        cft_include_quad_extremum(
                            curve.p0_x,
                            curve.p1_x,
                            curve.p2_x,
                            CCTRUE,
                            &actual_min_x,
                            &actual_min_y,
                            &actual_max_x,
                            &actual_max_y
                        );
                        cft_include_quad_extremum(
                            curve.p0_y,
                            curve.p1_y,
                            curve.p2_y,
                            CCFALSE,
                            &actual_min_x,
                            &actual_min_y,
                            &actual_max_x,
                            &actual_max_y
                        );
                    }
                    previous_x = curve.p2_x;
                    previous_y = curve.p2_y;
                    has_previous = CCTRUE;
                }
                if (previous_x != first_curve_x || previous_y != first_curve_y)
                    return -11;
                curve_cursor += contour.curve_count;
            }
            if (curve_cursor != curve_limit)
                return -11;
            if (!has_actual_bounds
                || glyph.bbox_x_min > actual_min_x + 0.000001f
                || glyph.bbox_y_min > actual_min_y + 0.000001f
                || glyph.bbox_x_max < actual_max_x - 0.000001f
                || glyph.bbox_y_max < actual_max_y - 0.000001f
            )
            {
                return -11;
            }
            expected_contours += glyph.contour_count;
            expected_curves += glyph.curve_count;
        }
    }
    if (expected_contours != header.contour_count
        || expected_curves != header.curve_count
    )
    {
        return -11;
    }
    for (CCUINT32 index = 0; index < header.kern_pair_count; index++)
    {
        CFTKernPair pair;
        CCUINT64 offset = header.kern_offset
            + (CCUINT64)index * sizeof(CFTKernPair);

        memcpy(&pair, bytes + offset, sizeof(pair));
        if (!charset_is_scalar(pair.left_codepoint)
            || !charset_is_scalar(pair.right_codepoint)
            || !cft_float_is_finite(pair.advance_delta_x)
        )
        {
            return -11;
        }
        if (index > 0)
        {
            CFTKernPair previous;

            memcpy(
                &previous,
                bytes + header.kern_offset
                    + (CCUINT64)(index - 1u) * sizeof(CFTKernPair),
                sizeof(previous)
            );
            if (pair.left_codepoint < previous.left_codepoint
                || (pair.left_codepoint == previous.left_codepoint
                    && pair.right_codepoint <= previous.right_codepoint)
            )
            {
                return -11;
            }
        }
    }
    if (out_header)
        *out_header = header;
    return 0;
}

CCINT32 cft_io_validate_file(
    const char *path,
    CFTHeader *out_header
)
{
    void *data = NULL;
    CCUINT64 size = 0;
    CCINT32 ret;

    ret = cft_io_read_file(path, &data, &size);
    if (ret != 0)
        return ret;
    ret = cft_io_validate_memory(data, size, out_header);
    ccalloc(data, 0, NULL);
    return ret;
}
