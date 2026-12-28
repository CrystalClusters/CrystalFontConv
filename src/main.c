/*
 * @Author: Renascent Adore lizaterop@gmail.com
 * @Date: 2026-12
 * @LastEditors: Renascent Adore lizaterop@gmail.com
 * @LastEditTime: 2026-12
 * @Description: CrystalFontConv 命令行入口。
 * Copyright (c) 2026 by lizaterop@gmail.com, All Rights Reserved.
 */

#include "cft_io.h"
#include "charset.h"
#include "ft_extract.h"

#include <cc_atoi.h>
#include <cc_dyn.h>
#include <ccalloc.h>
#include <color_print.h>

#include <stdlib.h>
#include <string.h>

typedef struct program_options
{
    const char *input;
    const char *output;
    const char *info_path;
    CCINT32     face_index;
    float       curve_tolerance;
    CCBOOL      saw_all;
    CCBOOL      saw_no_kern;
    CCBOOL      saw_face_index;
    CCBOOL      saw_curve_tolerance;
    CCDyn       ranges;
    CCDyn       text_files;
} ProgramOptions;

static const char g_usage[] =
    "CrystalFontConv - FreeType font to CFT converter\n"
    "\n"
    "Usage:\n"
    "  CrystalFontConv -i <font> -o <output.cft> [options]\n"
    "  CrystalFontConv --info <file.cft>\n"
    "\n"
    "Conversion options:\n"
    "  -i, --input <path>              Input .ttf, .otf, or .ttc font\n"
    "  -o, --output <path>             Output .cft path\n"
    "      --face-index <n>            TTC face index (default 0)\n"
    "      --curve-tolerance <float>   Cubic-to-quadratic em tolerance (default 0.001)\n"
    "      --all                       Select all Unicode charmap scalars\n"
    "      --range <spec>              Select ranges, e.g. 0x20-0x7E,0x4E00-0x9FFF\n"
    "      --text-file <path>          Select Unicode scalars from a UTF-8 text file\n"
    "      --no-kern                   Skip old-style kern format 0 export\n"
    "\n"
    "Inspection:\n"
    "      --info <path>               Validate a CFT file and print metadata\n"
    "  -h, --help                      Show this help\n"
    "\n"
    "Exit codes: 0 success, 1 argument error, 2 conversion or I/O failure, 3 validation failure\n";

static void options_clear(ProgramOptions *options)
{
    if (options->ranges.array)
        ccalloc(options->ranges.array, 0, NULL);
    if (options->text_files.array)
        ccalloc(options->text_files.array, 0, NULL);
    options->ranges.array = NULL;
    options->ranges.size = 0;
    options->ranges.capacity = 0;
    options->text_files.array = NULL;
    options->text_files.size = 0;
    options->text_files.capacity = 0;
}

static const char *charset_error_message(CCINT32 code)
{
    switch (code)
    {
    case -1:
        return "字符集参数或内部布局非法";
    case -2:
        return "码点或范围语法非法";
    case -3:
        return "文本文件包含非法 UTF-8 编码";
    case -4:
        return "无法读取文本文件";
    case -5:
        return "字符集内存分配失败";
    default:
        return "字符集处理失败";
    }
}

static const char *ft_error_message(CCINT32 code)
{
    switch (code)
    {
    case -1:
        return "字体提取参数非法";
    case -2:
        return "字体文件无法读取或大小超出范围";
    case -3:
        return "FreeType 初始化、打开 Face 或选择 Unicode charmap 失败";
    case -4:
        return "字体全局度量非法";
    case -5:
        return "字形加载、轮廓分解或坐标校验失败";
    case -6:
        return "旧式 kern 表读取失败";
    case -7:
        return "字体提取内存分配失败";
    default:
        return "字体提取失败";
    }
}

static const char *cft_io_error_message(CCINT32 code)
{
    switch (code)
    {
    case -1:
        return "CFT 参数非法或文件长度小于文件头";
    case -2:
        return "CFT 文件读写或提交失败";
    case -3:
        return "CFT 魔数不匹配";
    case -4:
        return "CFT 主版本不兼容";
    case -5:
        return "CFT 文件头大小不是 128 字节";
    case -6:
        return "CFT 文件长度不匹配";
    case -7:
        return "CFT CRC-32 校验失败";
    case -8:
        return "CFT 全局度量或容差无效";
    case -9:
        return "CFT 段偏移、对齐、边界或顺序非法";
    case -10:
        return "CFT 文件头标志与数据不一致";
    case -11:
        return "CFT 字形、轮廓、曲线或字距表校验失败";
    case -12:
        return "CFT 内存分配失败";
    default:
        return "CFT 处理失败";
    }
}

static CCBOOL main_float_is_finite(float value)
{
    union
    {
        float    value;
        CCUINT32 bits;
    } raw;

    raw.value = value;
    return (raw.bits & 0x7F800000u) != 0x7F800000u;
}

static CCBOOL main_parse_face_index(const char *text, CCINT32 *out)
{
    CCINT32 value;

    if (!text || text[0] == '\0')
        return CCFALSE;
    for (const char *cursor = text; *cursor != '\0'; cursor++)
    {
        if (*cursor < '0' || *cursor > '9')
            return CCFALSE;
    }
    value = cc_atoi(text);
    if (value < 0)
        return CCFALSE;
    *out = value;
    return CCTRUE;
}

static CCBOOL main_parse_tolerance(const char *text, float *out)
{
    char *end = NULL;
    float value;

    if (!text || text[0] == '\0' || text[0] == ' ' || text[0] == '\t')
        return CCFALSE;
    value = strtof(text, &end);
    if (end == text || !end || end[0] != '\0'
        || !main_float_is_finite(value)
        || value <= 0.0f
    )
    {
        return CCFALSE;
    }
    *out = value;
    return CCTRUE;
}

static CCINT32 options_push_pointer(CCDyn *list, const char *value)
{
    if (cc_dyn_core_push(
            list,
            (CCUINT32)sizeof(void *),
            (CCINT32)sizeof(value),
            &value
        ) != 0
    )
    {
        color_print(CC_TEXT_COLOR(CC_RED, CC_DEFAULT) "error: 命令行列表扩容失败\n");
        return -1;
    }
    return 0;
}

static CCINT32 options_parse(
    int argc,
    char **argv,
    ProgramOptions *options
)
{
    memset(options, 0, sizeof(*options));
    options->face_index = 0;
    options->curve_tolerance = 0.001f;
    for (int index = 1; index < argc; index++)
    {
        const char *argument = argv[index];

        if (strcmp(argument, "-i") == 0
            || strcmp(argument, "--input") == 0
        )
        {
            if (options->input)
            {
                color_print(CC_TEXT_COLOR(CC_RED, CC_DEFAULT) "error: 输入路径重复指定\n");
                goto FailedtoParse;
            }
            if (++index >= argc)
            {
                color_print(CC_TEXT_COLOR(CC_RED, CC_DEFAULT) "error: %s 缺少路径参数\n", argument);
                goto FailedtoParse;
            }
            options->input = argv[index];
        }
        else if (strcmp(argument, "-o") == 0
            || strcmp(argument, "--output") == 0
        )
        {
            if (options->output)
            {
                color_print(CC_TEXT_COLOR(CC_RED, CC_DEFAULT) "error: 输出路径重复指定\n");
                goto FailedtoParse;
            }
            if (++index >= argc)
            {
                color_print(CC_TEXT_COLOR(CC_RED, CC_DEFAULT) "error: %s 缺少路径参数\n", argument);
                goto FailedtoParse;
            }
            options->output = argv[index];
        }
        else if (strcmp(argument, "--info") == 0)
        {
            if (options->info_path)
            {
                color_print(CC_TEXT_COLOR(CC_RED, CC_DEFAULT) "error: --info 路径重复指定\n");
                goto FailedtoParse;
            }
            if (++index >= argc)
            {
                color_print(CC_TEXT_COLOR(CC_RED, CC_DEFAULT) "error: --info 缺少路径参数\n");
                goto FailedtoParse;
            }
            options->info_path = argv[index];
        }
        else if (strcmp(argument, "--face-index") == 0)
        {
            if (++index >= argc)
            {
                color_print(CC_TEXT_COLOR(CC_RED, CC_DEFAULT) "error: --face-index 缺少索引参数\n");
                goto FailedtoParse;
            }
            if (!main_parse_face_index(argv[index], &options->face_index))
            {
                color_print(CC_TEXT_COLOR(CC_RED, CC_DEFAULT) "error: Face 索引必须是非负十进制整数\n");
                goto FailedtoParse;
            }
            options->saw_face_index = CCTRUE;
        }
        else if (strcmp(argument, "--curve-tolerance") == 0)
        {
            if (++index >= argc)
            {
                color_print(CC_TEXT_COLOR(CC_RED, CC_DEFAULT) "error: --curve-tolerance 缺少浮点参数\n");
                goto FailedtoParse;
            }
            if (!main_parse_tolerance(argv[index], &options->curve_tolerance))
            {
                color_print(CC_TEXT_COLOR(CC_RED, CC_DEFAULT) "error: 曲线容差必须是大于 0 的有限浮点数\n");
                goto FailedtoParse;
            }
            options->saw_curve_tolerance = CCTRUE;
        }
        else if (strcmp(argument, "--all") == 0)
        {
            options->saw_all = CCTRUE;
        }
        else if (strcmp(argument, "--no-kern") == 0)
        {
            options->saw_no_kern = CCTRUE;
        }
        else if (strcmp(argument, "--range") == 0)
        {
            if (++index >= argc)
            {
                color_print(CC_TEXT_COLOR(CC_RED, CC_DEFAULT) "error: --range 缺少范围参数\n");
                goto FailedtoParse;
            }
            if (options_push_pointer(&options->ranges, argv[index]) != 0)
                goto FailedtoParse;
        }
        else if (strcmp(argument, "--text-file") == 0)
        {
            if (++index >= argc)
            {
                color_print(CC_TEXT_COLOR(CC_RED, CC_DEFAULT) "error: --text-file 缺少路径参数\n");
                goto FailedtoParse;
            }
            if (options_push_pointer(&options->text_files, argv[index]) != 0)
                goto FailedtoParse;
        }
        else
        {
            color_print(CC_TEXT_COLOR(CC_RED, CC_DEFAULT) "error: 未知参数：%s\n", argument);
            goto FailedtoParse;
        }
    }
    if (options->info_path
        && (options->input
            || options->output
            || options->saw_all
            || options->saw_no_kern
            || options->saw_face_index
            || options->saw_curve_tolerance
            || options->ranges.size != 0
            || options->text_files.size != 0)
    )
    {
        color_print(CC_TEXT_COLOR(CC_RED, CC_DEFAULT) "error: --info 不能与转换参数组合\n");
        goto FailedtoParse;
    }
    if (!options->info_path && (!options->input || !options->output))
    {
        color_print(CC_TEXT_COLOR(CC_RED, CC_DEFAULT) "error: 转换模式必须同时指定 --input 与 --output\n");
        goto FailedtoParse;
    }
    return 0;

FailedtoParse:
    options_clear(options);
    return -1;
}

static CCINT32 run_info(const char *path)
{
    CFTHeader header;
    CCINT32 ret = cft_io_validate_file(path, &header);

    if (ret != 0)
    {
        color_print(
            CC_TEXT_COLOR(CC_RED, CC_DEFAULT) "error: %s（错误码 %d）\n",
            cft_io_error_message(ret),
            (int)ret
        );
        return 3;
    }
    color_print("CFT v%u.%u valid\n", (unsigned int)header.version_major, (unsigned int)header.version_minor);
    color_print("  file_size: %llu\n", (unsigned long long)header.file_size);
    color_print("  units_per_em: %u\n", (unsigned int)header.units_per_em);
    color_print("  curve_tolerance: %f\n", (double)header.curve_tolerance);
    color_print("  ascender: %f\n", (double)header.ascender);
    color_print("  descender: %f\n", (double)header.descender);
    color_print("  line_height: %f\n", (double)header.line_height);
    color_print("  underline_position: %f\n", (double)header.underline_position);
    color_print("  underline_thickness: %f\n", (double)header.underline_thickness);
    color_print(
        "  bbox: [%f, %f, %f, %f]\n",
        (double)header.bbox_x_min,
        (double)header.bbox_y_min,
        (double)header.bbox_x_max,
        (double)header.bbox_y_max
    );
    color_print("  glyph_count: %u\n", (unsigned int)header.glyph_count);
    color_print("  contour_count: %u\n", (unsigned int)header.contour_count);
    color_print("  curve_count: %u\n", (unsigned int)header.curve_count);
    color_print("  kern_pair_count: %u\n", (unsigned int)header.kern_pair_count);
    color_print("  glyph_offset: %llu\n", (unsigned long long)header.glyph_offset);
    color_print("  contour_offset: %llu\n", (unsigned long long)header.contour_offset);
    color_print("  curve_offset: %llu\n", (unsigned long long)header.curve_offset);
    color_print("  kern_offset: %llu\n", (unsigned long long)header.kern_offset);
    color_print("  flags: 0x%08X\n", (unsigned int)header.flags);
    color_print("  payload_crc32: 0x%08X (verified)\n", (unsigned int)header.payload_crc32);
    color_print("  header_crc32: 0x%08X (verified)\n", (unsigned int)header.header_crc32);
    return 0;
}

static CCINT32 run_conversion(const ProgramOptions *options)
{
    CCDyn codepoints = {0};
    CFTFontData *font_data = NULL;
    CCBOOL use_all = options->saw_all;
    CCINT32 exit_code = 2;
    CCINT32 ret;

    if (!use_all && options->ranges.size == 0 && options->text_files.size == 0)
        use_all = CCTRUE;
    if (use_all)
    {
        ret = ft_extract_collect_all_codepoints(
            options->input,
            options->face_index,
            &codepoints
        );
        if (ret != 0)
        {
            color_print(
                CC_TEXT_COLOR(CC_RED, CC_DEFAULT) "error: %s（错误码 %d）\n",
                ft_error_message(ret),
                (int)ret
            );
            goto FailedtoConvert;
        }
    }
    {
        CCUINT32 range_count = options->ranges.size / (CCUINT32)sizeof(const char *);
        const char **ranges = (const char **)options->ranges.array;

        for (CCUINT32 index = 0; index < range_count; index++)
        {
            ret = charset_add_range(&codepoints, ranges[index]);
            if (ret != 0)
            {
                color_print(
                    CC_TEXT_COLOR(CC_RED, CC_DEFAULT) "error: %s：%s（错误码 %d）\n",
                    charset_error_message(ret),
                    ranges[index],
                    (int)ret
                );
                exit_code = 1;
                goto FailedtoConvert;
            }
        }
    }
    {
        CCUINT32 text_count = options->text_files.size / (CCUINT32)sizeof(const char *);
        const char **text_files = (const char **)options->text_files.array;

        for (CCUINT32 index = 0; index < text_count; index++)
        {
            ret = charset_add_text_file(&codepoints, text_files[index]);
            if (ret != 0)
            {
                color_print(
                    CC_TEXT_COLOR(CC_RED, CC_DEFAULT) "error: %s：%s（错误码 %d）\n",
                    charset_error_message(ret),
                    text_files[index],
                    (int)ret
                );
                goto FailedtoConvert;
            }
        }
    }
    ret = charset_sort_unique(&codepoints);
    if (ret != 0)
    {
        color_print(
            CC_TEXT_COLOR(CC_RED, CC_DEFAULT) "error: %s（错误码 %d）\n",
            charset_error_message(ret),
            (int)ret
        );
        goto FailedtoConvert;
    }
    ret = ft_extract_font(
        options->input,
        options->face_index,
        options->curve_tolerance,
        options->saw_no_kern ? CCFALSE : CCTRUE,
        &codepoints,
        &font_data
    );
    if (ret != 0)
    {
        color_print(
            CC_TEXT_COLOR(CC_RED, CC_DEFAULT) "error: %s（错误码 %d）\n",
            ft_error_message(ret),
            (int)ret
        );
        goto FailedtoConvert;
    }
    {
        const CFTHeader *header = ft_extract_get_header(font_data);
        CCUINT32 glyph_count;
        CCUINT32 contour_count;
        CCUINT32 curve_count;
        CCUINT32 kern_count;
        const CFTGlyph *glyphs = ft_extract_get_glyphs(font_data, &glyph_count);
        const CFTContour *contours = ft_extract_get_contours(font_data, &contour_count);
        const CFTCurve *curves = ft_extract_get_curves(font_data, &curve_count);
        const CFTKernPair *kerns = ft_extract_get_kerns(font_data, &kern_count);

        ret = cft_io_write_file(
            options->output,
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
        if (ret != 0)
        {
            color_print(
                CC_TEXT_COLOR(CC_RED, CC_DEFAULT) "error: %s：%s（错误码 %d）\n",
                cft_io_error_message(ret),
                options->output,
                (int)ret
            );
            goto FailedtoConvert;
        }
        color_print(
            "CrystalFontConv: wrote %s (glyphs=%u, contours=%u, curves=%u, kern_pairs=%u)\n",
            options->output,
            (unsigned int)glyph_count,
            (unsigned int)contour_count,
            (unsigned int)curve_count,
            (unsigned int)kern_count
        );
    }
    exit_code = 0;

FailedtoConvert:
    if (font_data)
        ft_extract_destroy(font_data);
    if (codepoints.array)
        ccalloc(codepoints.array, 0, NULL);
    return exit_code;
}

static CCINT32 app_main(int argc, char **argv)
{
    ProgramOptions options;
    CCINT32 ret;

    if (argc == 2
        && (strcmp(argv[1], "-h") == 0 || strcmp(argv[1], "--help") == 0)
    )
    {
        color_print("%s", g_usage);
        return 0;
    }
    if (options_parse(argc, argv, &options) != 0)
    {
        color_print("Use --help for usage.\n");
        return 1;
    }
    if (options.info_path)
        ret = run_info(options.info_path);
    else
        ret = run_conversion(&options);
    options_clear(&options);
    return ret;
}

int main(int argc, char **argv)
{
    return (int)app_main(argc, argv);
}
