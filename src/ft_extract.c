/*
 * @Author: Renascent Adore lizaterop@gmail.com
 * @Date: 2026-12
 * @LastEditors: Renascent Adore lizaterop@gmail.com
 * @LastEditTime: 2026-12
 * @Description: FreeType 字形与字距提取实现。
 * Copyright (c) 2026 by lizaterop@gmail.com, All Rights Reserved.
 */

#include "ft_extract.h"

#include "charset.h"

#include <ccalloc.h>
#include <cchost.h>

#include <ft2build.h>
#include FT_FREETYPE_H
#include FT_GLYPH_H
#include FT_OUTLINE_H
#include FT_TRUETYPE_TABLES_H

#include <limits.h>
#include <string.h>

#define FT_EXTRACT_MAX_FACE_SIZE ((CCUINT64)0x7FFFFFFFu)
#define FT_EXTRACT_CUBIC_DEPTH_LIMIT 16u

typedef struct ft_context
{
    void       *font_data;
    FT_Library  library;
    FT_Face     face;
} FtContext;

typedef struct ft_outline_builder
{
    CCDyn      curves;
    CCDyn      contours;
    float      inv_upm;
    float      tolerance;
    CCBOOL     in_contour;
    CCUINT32   contour_first_curve;
    float      start_x;
    float      start_y;
    float      current_x;
    float      current_y;
    CCINT32    error;
} FtOutlineBuilder;

typedef struct ft_selected_gid
{
    CCUINT32 codepoint;
    CCUINT32 gid;
} FtSelectedGid;

typedef struct ft_gid_pair
{
    CCUINT32 left;
    CCUINT32 right;
} FtGidPair;

struct cft_font_data
{
    CFTHeader header;
    CCDyn     glyphs;
    CCDyn     contours;
    CCDyn     curves;
    CCDyn     kerns;
};

static CCBOOL ft_float_is_finite(float value)
{
    union
    {
        float    value;
        CCUINT32 bits;
    } raw;

    raw.value = value;
    return (raw.bits & 0x7F800000u) != 0x7F800000u;
}

static void ft_context_close(FtContext *context)
{
    FT_Done_Face(context->face);
    FT_Done_FreeType(context->library);
    ccalloc(context->font_data, 0, NULL);
    memset(context, 0, sizeof(*context));
}

static CCINT32 ft_context_open(
    FtContext *context,
    const char *font_path,
    CCINT32 face_index
)
{
    CCUINT64 font_size = 0;
    CCINT32 ret = -3;

    memset(context, 0, sizeof(*context));
    if (!font_path || face_index < 0)
        return -1;
    if (cchost_read_all(font_path, &context->font_data, &font_size) != 0
        || !context->font_data
    )
    {
        return -2;
    }
    if (font_size == 0 || font_size > FT_EXTRACT_MAX_FACE_SIZE)
    {
        ret = -2;
        goto FailedtoAllocMemory;
    }
    if (FT_Init_FreeType(&context->library) != 0)
        goto FailedtoAllocMemory;
    if (FT_New_Memory_Face(
            context->library,
            (const FT_Byte *)context->font_data,
            (FT_Long)font_size,
            face_index,
            &context->face
        ) != 0
    )
    {
        goto FailedtoOpenFace;
    }
    if (face_index >= context->face->num_faces)
        goto FailedtoSelectCharmap;
    if (FT_Select_Charmap(context->face, FT_ENCODING_UNICODE) != 0)
        goto FailedtoSelectCharmap;
    return 0;

FailedtoSelectCharmap:
    FT_Done_Face(context->face);
    context->face = NULL;
FailedtoOpenFace:
    FT_Done_FreeType(context->library);
    context->library = NULL;
FailedtoAllocMemory:
    ccalloc(context->font_data, 0, NULL);
    context->font_data = NULL;
    return ret;
}

CCINT32 ft_extract_collect_all_codepoints(
    const char *font_path,
    CCINT32 face_index,
    CCDyn *set
)
{
    FtContext context;
    FT_ULong charcode;
    FT_UInt gindex;
    CCINT32 ret;

    if (!set)
        return -1;
    ret = ft_context_open(&context, font_path, face_index);
    if (ret != 0)
        return ret;
    charcode = FT_Get_First_Char(context.face, &gindex);
    while (gindex != 0)
    {
        FT_ULong next;

        if (charcode <= 0x10FFFFu && charset_is_scalar((CCUINT32)charcode))
        {
            CCINT32 add_ret = charset_add_codepoint(set, (CCUINT32)charcode);

            if (add_ret != 0)
            {
                ret = add_ret == -5 ? -7 : -1;
                goto FailedtoCollect;
            }
        }
        next = FT_Get_Next_Char(context.face, charcode, &gindex);
        if (gindex == 0 || next <= charcode)
            break;
        charcode = next;
    }
    if (FT_Get_Char_Index(context.face, 0) != 0)
    {
        CCINT32 add_ret = charset_add_codepoint(set, 0);

        if (add_ret != 0)
        {
            ret = add_ret == -5 ? -7 : -1;
            goto FailedtoCollect;
        }
    }
    ret = 0;

FailedtoCollect:
    ft_context_close(&context);
    return ret;
}

static CCINT32 ft_append_curve(CCDyn *curves, const CFTCurve *curve)
{
    if (cc_dyn_core_push(
            curves,
            (CCUINT32)sizeof(CFTCurve),
            (CCINT32)sizeof(CFTCurve),
            (void *)curve
        ) != 0
    )
    {
        return -7;
    }
    return 0;
}

static CCINT32 ft_subdivide_cubic(
    const float points[8],
    float tolerance,
    CCDyn *curves,
    CCUINT32 depth
)
{
    float p0x = points[0];
    float p0y = points[1];
    float p1x = points[2];
    float p1y = points[3];
    float p2x = points[4];
    float p2y = points[5];
    float p3x = points[6];
    float p3y = points[7];
    float dx = p0x - 3.0f * p1x + 3.0f * p2x - p3x;
    float dy = p0y - 3.0f * p1y + 3.0f * p2y - p3y;
    float squared_bound = 0.0025f * (dx * dx + dy * dy);
    float squared_tolerance = tolerance * tolerance;

    if (squared_bound <= squared_tolerance || depth >= FT_EXTRACT_CUBIC_DEPTH_LIMIT)
    {
        CFTCurve curve;

        memset(&curve, 0, sizeof(curve));
        curve.p0_x = p0x;
        curve.p0_y = p0y;
        curve.p1_x = 0.75f * (p1x + p2x) - 0.25f * (p0x + p3x);
        curve.p1_y = 0.75f * (p1y + p2y) - 0.25f * (p0y + p3y);
        curve.p2_x = p3x;
        curve.p2_y = p3y;
        curve.type = CFT_CURVE_QUAD;
        return ft_append_curve(curves, &curve);
    }
    else
    {
        float m01x = 0.5f * (p0x + p1x);
        float m01y = 0.5f * (p0y + p1y);
        float m12x = 0.5f * (p1x + p2x);
        float m12y = 0.5f * (p1y + p2y);
        float m23x = 0.5f * (p2x + p3x);
        float m23y = 0.5f * (p2y + p3y);
        float m012x = 0.5f * (m01x + m12x);
        float m012y = 0.5f * (m01y + m12y);
        float m123x = 0.5f * (m12x + m23x);
        float m123y = 0.5f * (m12y + m23y);
        float midx = 0.5f * (m012x + m123x);
        float midy = 0.5f * (m012y + m123y);
        float left[8];
        float right[8];
        CCINT32 ret;

        left[0] = p0x;
        left[1] = p0y;
        left[2] = m01x;
        left[3] = m01y;
        left[4] = m012x;
        left[5] = m012y;
        left[6] = midx;
        left[7] = midy;
        right[0] = midx;
        right[1] = midy;
        right[2] = m123x;
        right[3] = m123y;
        right[4] = m23x;
        right[5] = m23y;
        right[6] = p3x;
        right[7] = p3y;
        ret = ft_subdivide_cubic(left, tolerance, curves, depth + 1u);
        if (ret != 0)
            return ret;
        return ft_subdivide_cubic(right, tolerance, curves, depth + 1u);
    }
}

CCINT32 ft_extract_cubic_to_quadratic(
    const float cubic[8],
    float curve_tolerance,
    CCDyn *curves
)
{
    if (!cubic || !curves
        || !ft_float_is_finite(curve_tolerance)
        || curve_tolerance <= 0.0f
    )
    {
        return -1;
    }
    for (CCUINT32 index = 0; index < 8; index++)
    {
        if (!ft_float_is_finite(cubic[index]))
            return -1;
    }
    return ft_subdivide_cubic(cubic, curve_tolerance, curves, 0);
}

static CCINT32 ft_finish_contour(FtOutlineBuilder *builder)
{
    CCUINT32 current_count;

    if (!builder->in_contour)
        return 0;
    current_count = builder->curves.size / (CCUINT32)sizeof(CFTCurve);
    if (current_count > builder->contour_first_curve)
    {
        if (builder->current_x != builder->start_x
            || builder->current_y != builder->start_y
        )
        {
            CFTCurve closing;

            memset(&closing, 0, sizeof(closing));
            closing.p0_x = builder->current_x;
            closing.p0_y = builder->current_y;
            closing.p1_x = 0.5f * (builder->current_x + builder->start_x);
            closing.p1_y = 0.5f * (builder->current_y + builder->start_y);
            closing.p2_x = builder->start_x;
            closing.p2_y = builder->start_y;
            closing.type = CFT_CURVE_LINE;
            if (ft_append_curve(&builder->curves, &closing) != 0)
            {
                builder->error = -7;
                return -7;
            }
            current_count++;
        }
        {
            CFTContour contour;

            memset(&contour, 0, sizeof(contour));
            contour.first_curve = builder->contour_first_curve;
            contour.curve_count = current_count - builder->contour_first_curve;
            contour.flags = CFT_CONTOUR_FLAG_CLOSED;
            if (cc_dyn_core_push(
                    &builder->contours,
                    (CCUINT32)sizeof(CFTContour),
                    (CCINT32)sizeof(CFTContour),
                    &contour
                ) != 0
            )
            {
                builder->error = -7;
                return -7;
            }
        }
    }
    builder->in_contour = CCFALSE;
    return 0;
}

static CCINT32 ft_move_cb(
    const FT_Vector *to,
    void *user
)
{
    FtOutlineBuilder *builder = (FtOutlineBuilder *)user;

    if (ft_finish_contour(builder) != 0)
        return 1;
    builder->start_x = (float)to->x * builder->inv_upm;
    builder->start_y = (float)to->y * builder->inv_upm;
    builder->current_x = builder->start_x;
    builder->current_y = builder->start_y;
    builder->contour_first_curve = builder->curves.size / (CCUINT32)sizeof(CFTCurve);
    builder->in_contour = CCTRUE;
    return 0;
}

static CCINT32 ft_line_cb(
    const FT_Vector *to,
    void *user
)
{
    FtOutlineBuilder *builder = (FtOutlineBuilder *)user;
    float to_x = (float)to->x * builder->inv_upm;
    float to_y = (float)to->y * builder->inv_upm;

    if (to_x == builder->current_x && to_y == builder->current_y)
        return 0;
    {
        CFTCurve line;

        memset(&line, 0, sizeof(line));
        line.p0_x = builder->current_x;
        line.p0_y = builder->current_y;
        line.p1_x = 0.5f * (builder->current_x + to_x);
        line.p1_y = 0.5f * (builder->current_y + to_y);
        line.p2_x = to_x;
        line.p2_y = to_y;
        line.type = CFT_CURVE_LINE;
        if (ft_append_curve(&builder->curves, &line) != 0)
        {
            builder->error = -7;
            return 1;
        }
    }
    builder->current_x = to_x;
    builder->current_y = to_y;
    return 0;
}

static CCINT32 ft_conic_cb(
    const FT_Vector *control,
    const FT_Vector *to,
    void *user
)
{
    FtOutlineBuilder *builder = (FtOutlineBuilder *)user;
    CFTCurve curve;

    memset(&curve, 0, sizeof(curve));
    curve.p0_x = builder->current_x;
    curve.p0_y = builder->current_y;
    curve.p1_x = (float)control->x * builder->inv_upm;
    curve.p1_y = (float)control->y * builder->inv_upm;
    curve.p2_x = (float)to->x * builder->inv_upm;
    curve.p2_y = (float)to->y * builder->inv_upm;
    curve.type = CFT_CURVE_QUAD;
    if (ft_append_curve(&builder->curves, &curve) != 0)
    {
        builder->error = -7;
        return 1;
    }
    builder->current_x = curve.p2_x;
    builder->current_y = curve.p2_y;
    return 0;
}

static CCINT32 ft_cubic_cb(
    const FT_Vector *control1,
    const FT_Vector *control2,
    const FT_Vector *to,
    void *user
)
{
    FtOutlineBuilder *builder = (FtOutlineBuilder *)user;
    float points[8];

    points[0] = builder->current_x;
    points[1] = builder->current_y;
    points[2] = (float)control1->x * builder->inv_upm;
    points[3] = (float)control1->y * builder->inv_upm;
    points[4] = (float)control2->x * builder->inv_upm;
    points[5] = (float)control2->y * builder->inv_upm;
    points[6] = (float)to->x * builder->inv_upm;
    points[7] = (float)to->y * builder->inv_upm;
    if (ft_subdivide_cubic(points, builder->tolerance, &builder->curves, 0) != 0)
    {
        builder->error = -7;
        return 1;
    }
    builder->current_x = points[6];
    builder->current_y = points[7];
    return 0;
}

static CCINT32 ft_build_outline(
    FT_Outline *outline,
    float inv_upm,
    float tolerance,
    FtOutlineBuilder *builder
)
{
    static const FT_Outline_Funcs callbacks = {
        ft_move_cb,
        ft_line_cb,
        ft_conic_cb,
        ft_cubic_cb,
        0,
        0
    };
    FT_Error ft_error;
    CCINT32 ret;

    memset(builder, 0, sizeof(*builder));
    builder->inv_upm = inv_upm;
    builder->tolerance = tolerance;
    ft_error = FT_Outline_Decompose(outline, &callbacks, builder);
    if (builder->error != 0 || ft_error != 0)
    {
        ret = builder->error != 0 ? builder->error : -5;
        goto FailedtoDecompose;
    }
    ret = ft_finish_contour(builder);
    if (ret != 0)
        goto FailedtoDecompose;
    return 0;

FailedtoDecompose:
    if (builder->curves.array)
        ccalloc(builder->curves.array, 0, NULL);
    if (builder->contours.array)
        ccalloc(builder->contours.array, 0, NULL);
    memset(builder, 0, sizeof(*builder));
    return ret;
}

static CCINT32 ft_append_glyph(
    CFTFontData *data,
    FT_Face face,
    CCUINT32 codepoint,
    float inv_upm,
    float tolerance
)
{
    FT_GlyphSlot slot = face->glyph;
    FtOutlineBuilder builder;
    CFTGlyph glyph;
    CCUINT32 local_curve_count = 0;
    CCUINT32 local_contour_count = 0;
    CCUINT32 global_curve_start;
    CCUINT32 global_contour_start;
    CCINT32 ret = -5;

    memset(&builder, 0, sizeof(builder));
    memset(&glyph, 0, sizeof(glyph));
    if (slot->format == FT_GLYPH_FORMAT_OUTLINE)
    {
        ret = ft_build_outline(&slot->outline, inv_upm, tolerance, &builder);
        if (ret != 0)
            return ret;
        local_curve_count = builder.curves.size / (CCUINT32)sizeof(CFTCurve);
        local_contour_count = builder.contours.size / (CCUINT32)sizeof(CFTContour);
    }
    glyph.codepoint = codepoint;
    glyph.advance_x = (float)slot->metrics.horiAdvance * inv_upm;
    if (!ft_float_is_finite(glyph.advance_x))
    {
        ret = -5;
        goto FailedtoBuildGlyph;
    }
    if (local_curve_count == 0)
    {
        glyph.flags = CFT_GLYPH_FLAG_EMPTY;
        if (cc_dyn_core_push(
                &data->glyphs,
                (CCUINT32)sizeof(CFTGlyph),
                (CCINT32)sizeof(CFTGlyph),
                &glyph
            ) != 0
        )
        {
            ret = -7;
            goto FailedtoBuildGlyph;
        }
        if (builder.curves.array)
            ccalloc(builder.curves.array, 0, NULL);
        if (builder.contours.array)
            ccalloc(builder.contours.array, 0, NULL);
        return 0;
    }
    {
        const CFTCurve *local_curves = (const CFTCurve *)builder.curves.array;
        const CFTContour *local_contours = (const CFTContour *)builder.contours.array;

        glyph.bbox_x_min = local_curves[0].p0_x;
        glyph.bbox_y_min = local_curves[0].p0_y;
        glyph.bbox_x_max = local_curves[0].p0_x;
        glyph.bbox_y_max = local_curves[0].p0_y;
        for (CCUINT32 index = 0; index < local_curve_count; index++)
        {
            const CFTCurve *curve = &local_curves[index];

            if (!ft_float_is_finite(curve->p0_x) || !ft_float_is_finite(curve->p0_y)
                || !ft_float_is_finite(curve->p1_x) || !ft_float_is_finite(curve->p1_y)
                || !ft_float_is_finite(curve->p2_x) || !ft_float_is_finite(curve->p2_y)
            )
            {
                ret = -5;
                goto FailedtoBuildGlyph;
            }
            if (curve->p0_x < glyph.bbox_x_min)
                glyph.bbox_x_min = curve->p0_x;
            if (curve->p0_y < glyph.bbox_y_min)
                glyph.bbox_y_min = curve->p0_y;
            if (curve->p0_x > glyph.bbox_x_max)
                glyph.bbox_x_max = curve->p0_x;
            if (curve->p0_y > glyph.bbox_y_max)
                glyph.bbox_y_max = curve->p0_y;
            if (curve->p1_x < glyph.bbox_x_min)
                glyph.bbox_x_min = curve->p1_x;
            if (curve->p1_y < glyph.bbox_y_min)
                glyph.bbox_y_min = curve->p1_y;
            if (curve->p1_x > glyph.bbox_x_max)
                glyph.bbox_x_max = curve->p1_x;
            if (curve->p1_y > glyph.bbox_y_max)
                glyph.bbox_y_max = curve->p1_y;
            if (curve->p2_x < glyph.bbox_x_min)
                glyph.bbox_x_min = curve->p2_x;
            if (curve->p2_y < glyph.bbox_y_min)
                glyph.bbox_y_min = curve->p2_y;
            if (curve->p2_x > glyph.bbox_x_max)
                glyph.bbox_x_max = curve->p2_x;
            if (curve->p2_y > glyph.bbox_y_max)
                glyph.bbox_y_max = curve->p2_y;
        }
        glyph.lsb = (float)slot->metrics.horiBearingX * inv_upm;
        if (!ft_float_is_finite(glyph.lsb))
        {
            ret = -5;
            goto FailedtoBuildGlyph;
        }
        global_curve_start = data->curves.size / (CCUINT32)sizeof(CFTCurve);
        global_contour_start = data->contours.size / (CCUINT32)sizeof(CFTContour);
        for (CCUINT32 index = 0; index < local_curve_count; index++)
        {
            if (cc_dyn_core_push(
                    &data->curves,
                    (CCUINT32)sizeof(CFTCurve),
                    (CCINT32)sizeof(CFTCurve),
                    (void *)&local_curves[index]
                ) != 0
            )
            {
                ret = -7;
                goto FailedtoBuildGlyph;
            }
        }
        for (CCUINT32 index = 0; index < local_contour_count; index++)
        {
            CFTContour contour = local_contours[index];

            contour.first_curve += global_curve_start;
            if (cc_dyn_core_push(
                    &data->contours,
                    (CCUINT32)sizeof(CFTContour),
                    (CCINT32)sizeof(CFTContour),
                    &contour
                ) != 0
            )
            {
                ret = -7;
                goto FailedtoBuildGlyph;
            }
        }
    }
    glyph.first_contour = global_contour_start;
    glyph.contour_count = local_contour_count;
    glyph.first_curve = global_curve_start;
    glyph.curve_count = local_curve_count;
    if (cc_dyn_core_push(
            &data->glyphs,
            (CCUINT32)sizeof(CFTGlyph),
            (CCINT32)sizeof(CFTGlyph),
            &glyph
        ) != 0
    )
    {
        ret = -7;
        goto FailedtoBuildGlyph;
    }
    ccalloc(builder.curves.array, 0, NULL);
    ccalloc(builder.contours.array, 0, NULL);
    return 0;

FailedtoBuildGlyph:
    if (builder.curves.array)
        ccalloc(builder.curves.array, 0, NULL);
    if (builder.contours.array)
        ccalloc(builder.contours.array, 0, NULL);
    return ret;
}

static CCUINT16 ft_read_u16be(const CCUINT8 *data)
{
    return (CCUINT16)(((CCUINT16)data[0] << 8) | (CCUINT16)data[1]);
}

static CCINT16 ft_read_i16be(const CCUINT8 *data)
{
    return (CCINT16)ft_read_u16be(data);
}

static CCUINT32 ft_read_u32be(const CCUINT8 *data)
{
    return ((CCUINT32)data[0] << 24)
        | ((CCUINT32)data[1] << 16)
        | ((CCUINT32)data[2] << 8)
        | (CCUINT32)data[3];
}

static CCUINT32 ft_selected_lower_bound(
    const FtSelectedGid *selected,
    CCUINT32 count,
    CCUINT32 gid
)
{
    CCUINT32 low = 0;
    CCUINT32 high = count;

    while (low < high)
    {
        CCUINT32 middle = low + (high - low) / 2u;

        if (selected[middle].gid < gid)
            low = middle + 1u;
        else
            high = middle;
    }
    return low;
}

static CCBOOL ft_selected_has_gid(
    const FtSelectedGid *selected,
    CCUINT32 count,
    CCUINT32 gid
)
{
    CCUINT32 index = ft_selected_lower_bound(selected, count, gid);

    return index < count && selected[index].gid == gid ? CCTRUE : CCFALSE;
}

static CCINT32 ft_push_gid_pair(
    CCDyn *pairs,
    CCUINT32 left,
    CCUINT32 right
)
{
    FtGidPair pair;

    pair.left = left;
    pair.right = right;
    if (cc_dyn_core_push(
            pairs,
            (CCUINT32)sizeof(FtGidPair),
            (CCINT32)sizeof(FtGidPair),
            &pair
        ) != 0
    )
    {
        return -7;
    }
    return 0;
}

static CCINT32 ft_parse_kern_format0(
    const CCUINT8 *body,
    CCUINT32 body_size,
    const FtSelectedGid *selected,
    CCUINT32 selected_count,
    CCDyn *pairs
)
{
    CCUINT32 pair_count;

    if (body_size < 8)
        return 0;
    pair_count = ft_read_u16be(body);
    if (pair_count > (body_size - 8u) / 6u)
        return 0;
    for (CCUINT32 index = 0; index < pair_count; index++)
    {
        const CCUINT8 *entry = body + 8u + index * 6u;
        CCUINT32 left = ft_read_u16be(entry);
        CCUINT32 right = ft_read_u16be(entry + 2);
        CCINT16 value = ft_read_i16be(entry + 4);

        if (value == 0)
            continue;
        if (!ft_selected_has_gid(selected, selected_count, left)
            || !ft_selected_has_gid(selected, selected_count, right)
        )
        {
            continue;
        }
        if (ft_push_gid_pair(pairs, left, right) != 0)
            return -7;
    }
    return 0;
}

static CCINT32 ft_parse_microsoft_kern(
    const CCUINT8 *table,
    CCUINT32 table_size,
    const FtSelectedGid *selected,
    CCUINT32 selected_count,
    CCDyn *pairs
)
{
    CCUINT32 table_count = ft_read_u16be(table + 2);
    CCUINT32 offset = 4;

    for (CCUINT32 index = 0; index < table_count; index++)
    {
        CCUINT32 subtable_size;
        CCUINT32 coverage;
        CCUINT32 format;

        if (offset + 6u > table_size)
            break;
        subtable_size = ft_read_u16be(table + offset + 2);
        coverage = ft_read_u16be(table + offset + 4);
        format = coverage >> 8;
        if (subtable_size < 6u || offset + subtable_size > table_size)
            break;
        if ((coverage & 1u) != 0 && (coverage & 6u) == 0 && format == 0)
        {
            CCINT32 ret = ft_parse_kern_format0(
                table + offset + 6u,
                subtable_size - 6u,
                selected,
                selected_count,
                pairs
            );

            if (ret != 0)
                return ret;
        }
        offset += subtable_size;
    }
    return 0;
}

static CCINT32 ft_parse_apple_kern(
    const CCUINT8 *table,
    CCUINT32 table_size,
    const FtSelectedGid *selected,
    CCUINT32 selected_count,
    CCDyn *pairs
)
{
    CCUINT32 table_count = ft_read_u32be(table + 4);
    CCUINT32 offset = 8;

    for (CCUINT32 index = 0; index < table_count; index++)
    {
        CCUINT32 subtable_size;
        CCUINT8 coverage;
        CCUINT8 format;

        if (offset + 8u > table_size)
            break;
        subtable_size = ft_read_u32be(table + offset);
        coverage = table[offset + 4];
        format = table[offset + 5];
        if (subtable_size < 8u || offset + subtable_size > table_size)
            break;
        if ((coverage & 0x80u) == 0 && (coverage & 0x40u) == 0 && format == 0)
        {
            CCINT32 ret = ft_parse_kern_format0(
                table + offset + 8u,
                subtable_size - 8u,
                selected,
                selected_count,
                pairs
            );

            if (ret != 0)
                return ret;
        }
        offset += subtable_size;
    }
    return 0;
}

static CCINT32 ft_load_kern_candidates(
    FT_Face face,
    const FtSelectedGid *selected,
    CCUINT32 selected_count,
    CCDyn *pairs
)
{
    FT_ULong length = 0;
    CCUINT8 *table;
    CCINT32 ret = -6;

    if (FT_Load_Sfnt_Table(
            face,
            FT_MAKE_TAG('k', 'e', 'r', 'n'),
            0,
            NULL,
            &length
        ) != 0
        || length == 0
    )
    {
        return 0;
    }
#if ULONG_MAX > 4294967295UL
    if ((CCUINT64)length > (CCUINT64)0xFFFFFFFFu)
        return -6;
#endif
    table = (CCUINT8 *)ccalloc(
        NULL,
        (CCUINT64)length,
        CC_DBG_REL_TAG("kern 表", NULL)
    );
    if (!table)
        return -7;
    if (FT_Load_Sfnt_Table(
            face,
            FT_MAKE_TAG('k', 'e', 'r', 'n'),
            0,
            table,
            &length
        ) != 0
    )
    {
        goto FailedtoLoadTable;
    }
    if (length < 4)
    {
        ret = 0;
        goto FailedtoLoadTable;
    }
    if (ft_read_u16be(table) == 0)
    {
        ret = ft_parse_microsoft_kern(
            table,
            (CCUINT32)length,
            selected,
            selected_count,
            pairs
        );
    }
    else if (length >= 8 && ft_read_u32be(table) == 0x00010000u)
    {
        ret = ft_parse_apple_kern(
            table,
            (CCUINT32)length,
            selected,
            selected_count,
            pairs
        );
    }
    else
    {
        ret = 0;
    }

FailedtoLoadTable:
    ccalloc(table, 0, NULL);
    return ret;
}

static void ft_kern_sift_down(CFTKernPair *pairs, CCUINT32 count, CCUINT32 root)
{
    while (CCTRUE)
    {
        CCUINT32 child = root * 2u + 1u;
        CCUINT32 swap = root;

        if (child >= count)
            break;
        if (pairs[swap].left_codepoint < pairs[child].left_codepoint
            || (pairs[swap].left_codepoint == pairs[child].left_codepoint
                && pairs[swap].right_codepoint < pairs[child].right_codepoint)
        )
        {
            swap = child;
        }
        if (child + 1u < count
            && (pairs[swap].left_codepoint < pairs[child + 1u].left_codepoint
                || (pairs[swap].left_codepoint == pairs[child + 1u].left_codepoint
                    && pairs[swap].right_codepoint < pairs[child + 1u].right_codepoint))
        )
        {
            swap = child + 1u;
        }
        if (swap == root)
            break;
        {
            CFTKernPair temporary = pairs[root];

            pairs[root] = pairs[swap];
            pairs[swap] = temporary;
        }
        root = swap;
    }
}

static void ft_sort_unique_kerns(CCDyn *kerns)
{
    CFTKernPair *pairs;
    CCUINT32 count;
    CCUINT32 unique = 0;

    if (kerns->size == 0)
        return;
    pairs = (CFTKernPair *)kerns->array;
    count = kerns->size / (CCUINT32)sizeof(CFTKernPair);
    if (count > 1)
    {
        for (CCUINT32 start = count / 2u; start > 0; start--)
            ft_kern_sift_down(pairs, count, start - 1u);
        for (CCUINT32 end = count; end > 1; end--)
        {
            CFTKernPair temporary = pairs[0];

            pairs[0] = pairs[end - 1u];
            pairs[end - 1u] = temporary;
            ft_kern_sift_down(pairs, end - 1u, 0);
        }
    }
    for (CCUINT32 index = 0; index < count; index++)
    {
        if (unique == 0
            || pairs[index].left_codepoint != pairs[unique - 1u].left_codepoint
            || pairs[index].right_codepoint != pairs[unique - 1u].right_codepoint
        )
        {
            pairs[unique++] = pairs[index];
        }
    }
    kerns->size = unique * (CCUINT32)sizeof(CFTKernPair);
}

static void ft_selected_sift_down(
    FtSelectedGid *selected,
    CCUINT32 count,
    CCUINT32 root
)
{
    while (CCTRUE)
    {
        CCUINT32 child = root * 2u + 1u;
        CCUINT32 swap = root;

        if (child >= count)
            break;
        if (selected[swap].gid < selected[child].gid
            || (selected[swap].gid == selected[child].gid
                && selected[swap].codepoint < selected[child].codepoint)
        )
        {
            swap = child;
        }
        if (child + 1u < count
            && (selected[swap].gid < selected[child + 1u].gid
                || (selected[swap].gid == selected[child + 1u].gid
                    && selected[swap].codepoint < selected[child + 1u].codepoint))
        )
        {
            swap = child + 1u;
        }
        if (swap == root)
            break;
        {
            FtSelectedGid temporary = selected[root];

            selected[root] = selected[swap];
            selected[swap] = temporary;
        }
        root = swap;
    }
}

static void ft_sort_selected(FtSelectedGid *selected, CCUINT32 count)
{
    if (count <= 1)
        return;
    for (CCUINT32 start = count / 2u; start > 0; start--)
        ft_selected_sift_down(selected, count, start - 1u);
    for (CCUINT32 end = count; end > 1; end--)
    {
        FtSelectedGid temporary = selected[0];

        selected[0] = selected[end - 1u];
        selected[end - 1u] = temporary;
        ft_selected_sift_down(selected, end - 1u, 0);
    }
}

static void ft_gid_pair_sift_down(FtGidPair *pairs, CCUINT32 count, CCUINT32 root)
{
    while (CCTRUE)
    {
        CCUINT32 child = root * 2u + 1u;
        CCUINT32 swap = root;

        if (child >= count)
            break;
        if (pairs[swap].left < pairs[child].left
            || (pairs[swap].left == pairs[child].left
                && pairs[swap].right < pairs[child].right)
        )
        {
            swap = child;
        }
        if (child + 1u < count
            && (pairs[swap].left < pairs[child + 1u].left
                || (pairs[swap].left == pairs[child + 1u].left
                    && pairs[swap].right < pairs[child + 1u].right))
        )
        {
            swap = child + 1u;
        }
        if (swap == root)
            break;
        {
            FtGidPair temporary = pairs[root];

            pairs[root] = pairs[swap];
            pairs[swap] = temporary;
        }
        root = swap;
    }
}

static void ft_sort_unique_gid_pairs(CCDyn *pair_dyn)
{
    FtGidPair *pairs;
    CCUINT32 count;
    CCUINT32 unique = 0;

    if (pair_dyn->size == 0)
        return;
    pairs = (FtGidPair *)pair_dyn->array;
    count = pair_dyn->size / (CCUINT32)sizeof(FtGidPair);
    if (count > 1)
    {
        for (CCUINT32 start = count / 2u; start > 0; start--)
            ft_gid_pair_sift_down(pairs, count, start - 1u);
        for (CCUINT32 end = count; end > 1; end--)
        {
            FtGidPair temporary = pairs[0];

            pairs[0] = pairs[end - 1u];
            pairs[end - 1u] = temporary;
            ft_gid_pair_sift_down(pairs, end - 1u, 0);
        }
    }
    for (CCUINT32 index = 0; index < count; index++)
    {
        if (unique == 0
            || pairs[index].left != pairs[unique - 1u].left
            || pairs[index].right != pairs[unique - 1u].right
        )
        {
            pairs[unique++] = pairs[index];
        }
    }
    pair_dyn->size = unique * (CCUINT32)sizeof(FtGidPair);
}

static CCINT32 ft_extract_kerning(
    FT_Face face,
    float inv_upm,
    CFTFontData *data
)
{
    CCUINT32 glyph_count = data->glyphs.size / (CCUINT32)sizeof(CFTGlyph);
    const CFTGlyph *glyphs = (const CFTGlyph *)data->glyphs.array;
    FtSelectedGid *selected = NULL;
    CCDyn gid_pairs = {0};
    CCINT32 ret;

    if (glyph_count == 0)
        return 0;
    selected = (FtSelectedGid *)ccalloc(
        NULL,
        (CCUINT64)glyph_count * sizeof(*selected),
        CC_DBG_REL_TAG("kern 字形映射", NULL)
    );
    if (!selected)
        return -7;
    for (CCUINT32 index = 0; index < glyph_count; index++)
    {
        selected[index].codepoint = glyphs[index].codepoint;
        selected[index].gid = (CCUINT32)FT_Get_Char_Index(face, glyphs[index].codepoint);
    }
    ft_sort_selected(selected, glyph_count);
    ret = ft_load_kern_candidates(face, selected, glyph_count, &gid_pairs);
    if (ret != 0)
        goto FailedtoLoadKern;
    ft_sort_unique_gid_pairs(&gid_pairs);
    {
        CCUINT32 pair_count = gid_pairs.size / (CCUINT32)sizeof(FtGidPair);
        FtGidPair *pairs = (FtGidPair *)gid_pairs.array;

        for (CCUINT32 index = 0; index < pair_count; index++)
        {
            FT_Vector delta;
            CCUINT32 left_begin;
            CCUINT32 left_end;
            CCUINT32 right_begin;
            CCUINT32 right_end;
            float normalized_delta;

            delta.x = 0;
            delta.y = 0;
            if (FT_Get_Kerning(
                    face,
                    pairs[index].left,
                    pairs[index].right,
                    FT_KERNING_UNSCALED,
                    &delta
                ) != 0
                || delta.x == 0
            )
            {
                continue;
            }
            normalized_delta = (float)delta.x * inv_upm;
            if (normalized_delta == 0.0f || !ft_float_is_finite(normalized_delta))
                continue;
            left_begin = ft_selected_lower_bound(selected, glyph_count, pairs[index].left);
            left_end = left_begin;
            while (left_end < glyph_count && selected[left_end].gid == pairs[index].left)
                left_end++;
            right_begin = ft_selected_lower_bound(selected, glyph_count, pairs[index].right);
            right_end = right_begin;
            while (right_end < glyph_count && selected[right_end].gid == pairs[index].right)
                right_end++;
            for (CCUINT32 left = left_begin; left < left_end; left++)
            {
                for (CCUINT32 right = right_begin; right < right_end; right++)
                {
                    CFTKernPair pair;

                    memset(&pair, 0, sizeof(pair));
                    pair.left_codepoint = selected[left].codepoint;
                    pair.right_codepoint = selected[right].codepoint;
                    pair.advance_delta_x = normalized_delta;
                    if (cc_dyn_core_push(
                            &data->kerns,
                            (CCUINT32)sizeof(CFTKernPair),
                            (CCINT32)sizeof(CFTKernPair),
                            &pair
                        ) != 0
                    )
                    {
                        ret = -7;
                        goto FailedtoLoadKern;
                    }
                }
            }
        }
    }
    ft_sort_unique_kerns(&data->kerns);
    ret = 0;

FailedtoLoadKern:
    if (gid_pairs.array)
        ccalloc(gid_pairs.array, 0, NULL);
    ccalloc(selected, 0, NULL);
    return ret;
}

void ft_extract_destroy(CFTFontData *data)
{
    if (!data)
        return;
    if (data->glyphs.array)
        ccalloc(data->glyphs.array, 0, NULL);
    if (data->contours.array)
        ccalloc(data->contours.array, 0, NULL);
    if (data->curves.array)
        ccalloc(data->curves.array, 0, NULL);
    if (data->kerns.array)
        ccalloc(data->kerns.array, 0, NULL);
    ccalloc(data, 0, NULL);
}

const CFTHeader *ft_extract_get_header(const CFTFontData *data)
{
    return &data->header;
}

const CFTGlyph *ft_extract_get_glyphs(
    const CFTFontData *data,
    CCUINT32 *count
)
{
    *count = data->glyphs.size / (CCUINT32)sizeof(CFTGlyph);
    return (const CFTGlyph *)data->glyphs.array;
}

const CFTContour *ft_extract_get_contours(
    const CFTFontData *data,
    CCUINT32 *count
)
{
    *count = data->contours.size / (CCUINT32)sizeof(CFTContour);
    return (const CFTContour *)data->contours.array;
}

const CFTCurve *ft_extract_get_curves(
    const CFTFontData *data,
    CCUINT32 *count
)
{
    *count = data->curves.size / (CCUINT32)sizeof(CFTCurve);
    return (const CFTCurve *)data->curves.array;
}

const CFTKernPair *ft_extract_get_kerns(
    const CFTFontData *data,
    CCUINT32 *count
)
{
    *count = data->kerns.size / (CCUINT32)sizeof(CFTKernPair);
    return (const CFTKernPair *)data->kerns.array;
}

CCINT32 ft_extract_font(
    const char *font_path,
    CCINT32 face_index,
    float curve_tolerance,
    CCBOOL include_kern,
    const CCDyn *codepoints,
    CFTFontData **out_data
)
{
    FtContext context;
    CFTFontData *data = NULL;
    float inv_upm;
    CCUINT32 units_per_em;
    CCUINT32 codepoint_count;
    CCINT32 ret;

    if (!out_data || !codepoints
        || !ft_float_is_finite(curve_tolerance)
        || curve_tolerance <= 0.0f
    )
    {
        return -1;
    }
    *out_data = NULL;
    ret = ft_context_open(&context, font_path, face_index);
    if (ret != 0)
        return ret;
    if (context.face->units_per_EM <= 0)
    {
        ret = -4;
        goto FailedtoReadMetrics;
    }
    units_per_em = (CCUINT32)context.face->units_per_EM;
    inv_upm = 1.0f / (float)units_per_em;
    data = (CFTFontData *)ccalloc(
        NULL,
        (CCUINT64)sizeof(*data),
        CC_DBG_REL_TAG("CFT 字体数据", NULL)
    );
    if (!data)
    {
        ret = -7;
        goto FailedtoAllocData;
    }
    memset(data, 0, sizeof(*data));
    data->header.magic[0] = CFT_MAGIC_0;
    data->header.magic[1] = CFT_MAGIC_1;
    data->header.magic[2] = CFT_MAGIC_2;
    data->header.magic[3] = CFT_MAGIC_3;
    data->header.version_major = CFT_VERSION_MAJOR;
    data->header.version_minor = CFT_VERSION_MINOR;
    data->header.header_size = CFT_HEADER_SIZE;
    data->header.units_per_em = units_per_em;
    data->header.curve_tolerance = curve_tolerance;
    data->header.ascender = (float)context.face->ascender * inv_upm;
    data->header.descender = (float)context.face->descender * inv_upm;
    data->header.line_height = (float)context.face->height * inv_upm;
    data->header.underline_position = (float)context.face->underline_position * inv_upm;
    data->header.underline_thickness = (float)context.face->underline_thickness * inv_upm;
    data->header.bbox_x_min = (float)context.face->bbox.xMin * inv_upm;
    data->header.bbox_y_min = (float)context.face->bbox.yMin * inv_upm;
    data->header.bbox_x_max = (float)context.face->bbox.xMax * inv_upm;
    data->header.bbox_y_max = (float)context.face->bbox.yMax * inv_upm;
    if (!ft_float_is_finite(data->header.ascender)
        || !ft_float_is_finite(data->header.descender)
        || !ft_float_is_finite(data->header.line_height)
        || !ft_float_is_finite(data->header.underline_position)
        || !ft_float_is_finite(data->header.underline_thickness)
        || !ft_float_is_finite(data->header.bbox_x_min)
        || !ft_float_is_finite(data->header.bbox_y_min)
        || !ft_float_is_finite(data->header.bbox_x_max)
        || !ft_float_is_finite(data->header.bbox_y_max)
    )
    {
        ret = -4;
        goto FailedtoExtractGlyphs;
    }
    codepoint_count = codepoints->size / (CCUINT32)sizeof(CCUINT32);
    for (CCUINT32 index = 0; index < codepoint_count; index++)
    {
        CCUINT32 codepoint;
        FT_UInt glyph_index;

        if (cc_dyn_core_seek(
                (CCDyn *)codepoints,
                (CCUINT32)sizeof(CCUINT32),
                (CCINT32)sizeof(CCUINT32),
                &codepoint,
                index
            ) != 0
            || !charset_is_scalar(codepoint)
        )
        {
            ret = -1;
            goto FailedtoExtractGlyphs;
        }
        glyph_index = FT_Get_Char_Index(context.face, codepoint);
        if (glyph_index == 0)
            continue;
        if (FT_Load_Glyph(
                context.face,
                glyph_index,
                FT_LOAD_NO_SCALE | FT_LOAD_NO_BITMAP | FT_LOAD_IGNORE_TRANSFORM
            ) != 0
        )
        {
            ret = -5;
            goto FailedtoExtractGlyphs;
        }
        ret = ft_append_glyph(
            data,
            context.face,
            codepoint,
            inv_upm,
            curve_tolerance
        );
        if (ret != 0)
            goto FailedtoExtractGlyphs;
    }
    if (include_kern
        && FT_HAS_KERNING(context.face)
        && data->glyphs.size != 0
    )
    {
        ret = ft_extract_kerning(context.face, inv_upm, data);
        if (ret != 0)
            goto FailedtoExtractGlyphs;
    }
    data->header.glyph_count = data->glyphs.size / (CCUINT32)sizeof(CFTGlyph);
    data->header.contour_count = data->contours.size / (CCUINT32)sizeof(CFTContour);
    data->header.curve_count = data->curves.size / (CCUINT32)sizeof(CFTCurve);
    data->header.kern_pair_count = data->kerns.size / (CCUINT32)sizeof(CFTKernPair);
    data->header.flags = data->header.kern_pair_count > 0
        ? CFT_HEADER_FLAG_HAS_KERN
        : 0u;
    *out_data = data;
    ft_context_close(&context);
    return 0;

FailedtoExtractGlyphs:
    ft_extract_destroy(data);
FailedtoAllocData:
FailedtoReadMetrics:
    ft_context_close(&context);
    return ret;
}
