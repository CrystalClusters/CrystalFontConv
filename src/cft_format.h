/*
 * @Author: Renascent Adore lizaterop@gmail.com
 * @Date: 2026-12
 * @LastEditors: Renascent Adore lizaterop@gmail.com
 * @LastEditTime: 2026-12
 * @Description: CFT v1.0 二进制格式定长结构定义。
 * Copyright (c) 2026 by lizaterop@gmail.com, All Rights Reserved.
 */

#ifndef _INCLUDE_CFT_FORMAT_H_
#define _INCLUDE_CFT_FORMAT_H_

#include <crystal_cluster.h>

#include <stddef.h>

#define CFT_MAGIC_0 'C'
#define CFT_MAGIC_1 'F'
#define CFT_MAGIC_2 'T'
#define CFT_MAGIC_3 '\0'

#define CFT_VERSION_MAJOR 1u
#define CFT_VERSION_MINOR 0u
#define CFT_HEADER_SIZE   128u
#define CFT_SECTION_ALIGN 16u

#define CFT_HEADER_FLAG_HAS_KERN (1u << 0)
#define CFT_GLYPH_FLAG_EMPTY     (1u << 0)
#define CFT_CONTOUR_FLAG_CLOSED  (1u << 0)

#define CFT_CURVE_LINE 0u
#define CFT_CURVE_QUAD 1u

typedef struct cft_header
{
    CCUINT8  magic[4];
    CCUINT16 version_major;
    CCUINT16 version_minor;
    CCUINT32 flags;
    CCUINT32 header_size;
    CCUINT64 file_size;
    CCUINT32 units_per_em;
    float    curve_tolerance;
    float    ascender;
    float    descender;
    float    line_height;
    float    underline_position;
    float    underline_thickness;
    float    bbox_x_min;
    float    bbox_y_min;
    float    bbox_x_max;
    float    bbox_y_max;
    CCUINT32 glyph_count;
    CCUINT64 glyph_offset;
    CCUINT32 contour_count;
    CCUINT32 curve_count;
    CCUINT64 contour_offset;
    CCUINT64 curve_offset;
    CCUINT32 kern_pair_count;
    CCUINT32 reserved0;
    CCUINT64 kern_offset;
    CCUINT32 payload_crc32;
    CCUINT32 header_crc32;
} CFTHeader;

typedef struct cft_glyph
{
    CCUINT32 codepoint;
    CCUINT32 flags;
    CCUINT32 first_contour;
    CCUINT32 contour_count;
    CCUINT32 first_curve;
    CCUINT32 curve_count;
    float    advance_x;
    float    lsb;
    float    bbox_x_min;
    float    bbox_y_min;
    float    bbox_x_max;
    float    bbox_y_max;
} CFTGlyph;

typedef struct cft_contour
{
    CCUINT32 first_curve;
    CCUINT32 curve_count;
    CCUINT32 flags;
    CCUINT32 reserved;
} CFTContour;

typedef struct cft_curve
{
    float    p0_x;
    float    p0_y;
    float    p1_x;
    float    p1_y;
    float    p2_x;
    float    p2_y;
    CCUINT32 type;
    CCUINT32 reserved;
} CFTCurve;

typedef struct cft_kern_pair
{
    CCUINT32 left_codepoint;
    CCUINT32 right_codepoint;
    float    advance_delta_x;
    CCUINT32 reserved;
} CFTKernPair;

_Static_assert(sizeof(CFTHeader) == 128, "CFTHeader size mismatch");
_Static_assert(sizeof(CFTGlyph) == 48, "CFTGlyph size mismatch");
_Static_assert(sizeof(CFTContour) == 16, "CFTContour size mismatch");
_Static_assert(sizeof(CFTCurve) == 32, "CFTCurve size mismatch");
_Static_assert(sizeof(CFTKernPair) == 16, "CFTKernPair size mismatch");

_Static_assert(offsetof(CFTHeader, magic) == 0, "CFTHeader.magic offset mismatch");
_Static_assert(offsetof(CFTHeader, version_major) == 4, "CFTHeader.version_major offset mismatch");
_Static_assert(offsetof(CFTHeader, version_minor) == 6, "CFTHeader.version_minor offset mismatch");
_Static_assert(offsetof(CFTHeader, flags) == 8, "CFTHeader.flags offset mismatch");
_Static_assert(offsetof(CFTHeader, header_size) == 12, "CFTHeader.header_size offset mismatch");
_Static_assert(offsetof(CFTHeader, file_size) == 16, "CFTHeader.file_size offset mismatch");
_Static_assert(offsetof(CFTHeader, units_per_em) == 24, "CFTHeader.units_per_em offset mismatch");
_Static_assert(offsetof(CFTHeader, curve_tolerance) == 28, "CFTHeader.curve_tolerance offset mismatch");
_Static_assert(offsetof(CFTHeader, ascender) == 32, "CFTHeader.ascender offset mismatch");
_Static_assert(offsetof(CFTHeader, descender) == 36, "CFTHeader.descender offset mismatch");
_Static_assert(offsetof(CFTHeader, line_height) == 40, "CFTHeader.line_height offset mismatch");
_Static_assert(offsetof(CFTHeader, underline_position) == 44, "CFTHeader.underline_position offset mismatch");
_Static_assert(offsetof(CFTHeader, underline_thickness) == 48, "CFTHeader.underline_thickness offset mismatch");
_Static_assert(offsetof(CFTHeader, bbox_x_min) == 52, "CFTHeader.bbox_x_min offset mismatch");
_Static_assert(offsetof(CFTHeader, bbox_y_min) == 56, "CFTHeader.bbox_y_min offset mismatch");
_Static_assert(offsetof(CFTHeader, bbox_x_max) == 60, "CFTHeader.bbox_x_max offset mismatch");
_Static_assert(offsetof(CFTHeader, bbox_y_max) == 64, "CFTHeader.bbox_y_max offset mismatch");
_Static_assert(offsetof(CFTHeader, glyph_count) == 68, "CFTHeader.glyph_count offset mismatch");
_Static_assert(offsetof(CFTHeader, glyph_offset) == 72, "CFTHeader.glyph_offset offset mismatch");
_Static_assert(offsetof(CFTHeader, contour_count) == 80, "CFTHeader.contour_count offset mismatch");
_Static_assert(offsetof(CFTHeader, curve_count) == 84, "CFTHeader.curve_count offset mismatch");
_Static_assert(offsetof(CFTHeader, contour_offset) == 88, "CFTHeader.contour_offset offset mismatch");
_Static_assert(offsetof(CFTHeader, curve_offset) == 96, "CFTHeader.curve_offset offset mismatch");
_Static_assert(offsetof(CFTHeader, kern_pair_count) == 104, "CFTHeader.kern_pair_count offset mismatch");
_Static_assert(offsetof(CFTHeader, reserved0) == 108, "CFTHeader.reserved0 offset mismatch");
_Static_assert(offsetof(CFTHeader, kern_offset) == 112, "CFTHeader.kern_offset offset mismatch");
_Static_assert(offsetof(CFTHeader, payload_crc32) == 120, "CFTHeader.payload_crc32 offset mismatch");
_Static_assert(offsetof(CFTHeader, header_crc32) == 124, "CFTHeader.header_crc32 offset mismatch");

_Static_assert(offsetof(CFTGlyph, codepoint) == 0, "CFTGlyph.codepoint offset mismatch");
_Static_assert(offsetof(CFTGlyph, flags) == 4, "CFTGlyph.flags offset mismatch");
_Static_assert(offsetof(CFTGlyph, first_contour) == 8, "CFTGlyph.first_contour offset mismatch");
_Static_assert(offsetof(CFTGlyph, contour_count) == 12, "CFTGlyph.contour_count offset mismatch");
_Static_assert(offsetof(CFTGlyph, first_curve) == 16, "CFTGlyph.first_curve offset mismatch");
_Static_assert(offsetof(CFTGlyph, curve_count) == 20, "CFTGlyph.curve_count offset mismatch");
_Static_assert(offsetof(CFTGlyph, advance_x) == 24, "CFTGlyph.advance_x offset mismatch");
_Static_assert(offsetof(CFTGlyph, lsb) == 28, "CFTGlyph.lsb offset mismatch");
_Static_assert(offsetof(CFTGlyph, bbox_x_min) == 32, "CFTGlyph.bbox_x_min offset mismatch");
_Static_assert(offsetof(CFTGlyph, bbox_y_min) == 36, "CFTGlyph.bbox_y_min offset mismatch");
_Static_assert(offsetof(CFTGlyph, bbox_x_max) == 40, "CFTGlyph.bbox_x_max offset mismatch");
_Static_assert(offsetof(CFTGlyph, bbox_y_max) == 44, "CFTGlyph.bbox_y_max offset mismatch");

_Static_assert(offsetof(CFTContour, first_curve) == 0, "CFTContour.first_curve offset mismatch");
_Static_assert(offsetof(CFTContour, curve_count) == 4, "CFTContour.curve_count offset mismatch");
_Static_assert(offsetof(CFTContour, flags) == 8, "CFTContour.flags offset mismatch");
_Static_assert(offsetof(CFTContour, reserved) == 12, "CFTContour.reserved offset mismatch");

_Static_assert(offsetof(CFTCurve, p0_x) == 0, "CFTCurve.p0_x offset mismatch");
_Static_assert(offsetof(CFTCurve, p0_y) == 4, "CFTCurve.p0_y offset mismatch");
_Static_assert(offsetof(CFTCurve, p1_x) == 8, "CFTCurve.p1_x offset mismatch");
_Static_assert(offsetof(CFTCurve, p1_y) == 12, "CFTCurve.p1_y offset mismatch");
_Static_assert(offsetof(CFTCurve, p2_x) == 16, "CFTCurve.p2_x offset mismatch");
_Static_assert(offsetof(CFTCurve, p2_y) == 20, "CFTCurve.p2_y offset mismatch");
_Static_assert(offsetof(CFTCurve, type) == 24, "CFTCurve.type offset mismatch");
_Static_assert(offsetof(CFTCurve, reserved) == 28, "CFTCurve.reserved offset mismatch");

_Static_assert(offsetof(CFTKernPair, left_codepoint) == 0, "CFTKernPair.left_codepoint offset mismatch");
_Static_assert(offsetof(CFTKernPair, right_codepoint) == 4, "CFTKernPair.right_codepoint offset mismatch");
_Static_assert(offsetof(CFTKernPair, advance_delta_x) == 8, "CFTKernPair.advance_delta_x offset mismatch");
_Static_assert(offsetof(CFTKernPair, reserved) == 12, "CFTKernPair.reserved offset mismatch");

#endif
