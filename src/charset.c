/*
 * @Author: Renascent Adore lizaterop@gmail.com
 * @Date: 2026-12
 * @LastEditors: Renascent Adore lizaterop@gmail.com
 * @LastEditTime: 2026-12
 * @Description: Unicode 标量字符集采集实现。
 * Copyright (c) 2026 by lizaterop@gmail.com, All Rights Reserved.
 */

#include "charset.h"

#include <cc_atoi.h>
#include <ccalloc.h>
#include <cchost.h>

static CCBOOL charset_is_space(char ch)
{
    return ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n';
}

CCBOOL charset_is_scalar(CCUINT32 codepoint)
{
    if (codepoint > 0x10FFFFu)
        return CCFALSE;
    if (codepoint >= 0xD800u && codepoint <= 0xDFFFu)
        return CCFALSE;
    return CCTRUE;
}

CCINT32 charset_add_codepoint(CCDyn *set, CCUINT32 codepoint)
{
    if (!set)
        return -1;
    if (!charset_is_scalar(codepoint))
        return -2;
    if (cc_dyn_core_push(
            set,
            (CCUINT32)sizeof(codepoint),
            (CCINT32)sizeof(codepoint),
            &codepoint
        ) != 0
    )
    {
        return -5;
    }
    return 0;
}

static CCINT32 charset_parse_token(
    const char **cursor,
    CCUINT32 *codepoint
)
{
    const char *text = *cursor;
    CCUINT32 value = 0;

    while (charset_is_space(*text))
        text++;
    if (text[0] == '0' && (text[1] == 'x' || text[1] == 'X'))
    {
        CCUINT32 digits = 0;

        text += 2;
        while (*text)
        {
            CCUINT32 digit;

            if (*text >= '0' && *text <= '9')
                digit = (CCUINT32)(*text - '0');
            else if (*text >= 'a' && *text <= 'f')
                digit = (CCUINT32)(*text - 'a') + 10u;
            else if (*text >= 'A' && *text <= 'F')
                digit = (CCUINT32)(*text - 'A') + 10u;
            else
                break;
            if (value > (0x10FFFFu - digit) / 16u)
                return -2;
            value = value * 16u + digit;
            digits++;
            text++;
        }
        if (digits == 0)
            return -2;
    }
    else
    {
        char digits[16];
        CCUINT32 count = 0;
        CCINT32 parsed;

        while (*text >= '0' && *text <= '9')
        {
            if (count + 1 >= (CCUINT32)sizeof(digits))
                return -2;
            digits[count++] = *text++;
        }
        if (count == 0)
            return -2;
        digits[count] = '\0';
        parsed = cc_atoi(digits);
        if (parsed < 0)
            return -2;
        value = (CCUINT32)parsed;
    }
    if (value > 0x10FFFFu)
        return -2;
    if (*text != '\0' && *text != ',' && *text != '-' && !charset_is_space(*text))
        return -2;
    *cursor = text;
    *codepoint = value;
    return 0;
}

CCINT32 charset_add_range(CCDyn *set, const char *spec)
{
    const char *cursor;

    if (!set || !spec || spec[0] == '\0')
        return -1;
    cursor = spec;
    while (*cursor)
    {
        CCUINT32 first;
        CCUINT32 last;
        CCUINT32 codepoint;
        CCINT32 ret;

        ret = charset_parse_token(&cursor, &first);
        if (ret != 0)
            return ret;
        while (charset_is_space(*cursor))
            cursor++;
        last = first;
        if (*cursor == '-')
        {
            cursor++;
            ret = charset_parse_token(&cursor, &last);
            if (ret != 0)
                return ret;
        }
        if (!charset_is_scalar(first) || !charset_is_scalar(last))
            return -2;
        if (first > last)
            return -2;
        for (codepoint = first; codepoint <= last; codepoint++)
        {
            if (charset_is_scalar(codepoint))
            {
                ret = charset_add_codepoint(set, codepoint);
                if (ret != 0)
                    return ret;
            }
            if (codepoint == 0x10FFFFu)
                break;
        }
        while (charset_is_space(*cursor))
            cursor++;
        if (*cursor == '\0')
            break;
        if (*cursor != ',')
            return -2;
        cursor++;
        while (charset_is_space(*cursor))
            cursor++;
        if (*cursor == '\0')
            return -2;
    }
    return 0;
}

static CCBOOL charset_is_continuation(CCUINT8 byte)
{
    return (byte & 0xC0u) == 0x80u;
}

CCINT32 charset_add_utf8_bytes(
    CCDyn *set,
    const CCUINT8 *bytes,
    CCUINT64 size
)
{
    CCUINT64 offset = 0;

    if (!set || (!bytes && size != 0))
        return -1;
    if (size >= 3 && bytes[0] == 0xEFu && bytes[1] == 0xBBu && bytes[2] == 0xBFu)
        offset = 3;
    while (offset < size)
    {
        CCUINT8 lead = bytes[offset];
        CCUINT32 codepoint;
        CCUINT32 need;
        CCINT32 ret;

        if (lead < 0x80u)
        {
            codepoint = lead;
            need = 0;
        }
        else if (lead >= 0xC2u && lead <= 0xDFu)
        {
            codepoint = (CCUINT32)(lead & 0x1Fu);
            need = 1;
        }
        else if (lead >= 0xE0u && lead <= 0xEFu)
        {
            codepoint = (CCUINT32)(lead & 0x0Fu);
            need = 2;
        }
        else if (lead >= 0xF0u && lead <= 0xF4u)
        {
            codepoint = (CCUINT32)(lead & 0x07u);
            need = 3;
        }
        else
        {
            return -3;
        }
        if (offset + need >= size)
            return -3;
        for (CCUINT32 index = 1; index <= need; index++)
        {
            CCUINT8 byte = bytes[offset + index];
            CCUINT8 minimum = 0x80u;
            CCUINT8 maximum = 0xBFu;

            if (!charset_is_continuation(byte))
                return -3;
            if (index == 1 && lead == 0xE0u)
                minimum = 0xA0u;
            else if (index == 1 && lead == 0xEDu)
                maximum = 0x9Fu;
            else if (index == 1 && lead == 0xF0u)
                minimum = 0x90u;
            else if (index == 1 && lead == 0xF4u)
                maximum = 0x8Fu;
            if (byte < minimum || byte > maximum)
                return -3;
            codepoint = (codepoint << 6) | (CCUINT32)(byte & 0x3Fu);
        }
        if (!charset_is_scalar(codepoint))
            return -3;
        ret = charset_add_codepoint(set, codepoint);
        if (ret != 0)
            return ret;
        offset += (CCUINT64)need + 1u;
    }
    return 0;
}

CCINT32 charset_add_text_file(CCDyn *set, const char *path)
{
    void *data = NULL;
    CCUINT64 size = 0;
    CCINT32 ret;

    if (!set || !path)
        return -1;
    if (cchost_read_all(path, &data, &size) != 0 || !data)
        return -4;
    ret = charset_add_utf8_bytes(set, (const CCUINT8 *)data, size);
    ccalloc(data, 0, NULL);
    return ret;
}

static void charset_sift_down(CCUINT32 *values, CCUINT32 count, CCUINT32 root)
{
    while (CCTRUE)
    {
        CCUINT32 child = root * 2u + 1u;
        CCUINT32 swap = root;

        if (child >= count)
            break;
        if (values[swap] < values[child])
            swap = child;
        if (child + 1u < count && values[swap] < values[child + 1u])
            swap = child + 1u;
        if (swap == root)
            break;
        {
            CCUINT32 temporary = values[root];

            values[root] = values[swap];
            values[swap] = temporary;
        }
        root = swap;
    }
}

CCINT32 charset_sort_unique(CCDyn *set)
{
    CCUINT32 *values;
    CCUINT32 count;
    CCUINT32 unique = 0;

    if (!set)
        return -1;
    if (set->size == 0)
        return 0;
    if (!set->array || set->size % (CCUINT32)sizeof(CCUINT32) != 0)
        return -1;
    values = (CCUINT32 *)set->array;
    count = set->size / (CCUINT32)sizeof(CCUINT32);
    if (count > 1)
    {
        for (CCUINT32 start = count / 2u; start > 0; start--)
            charset_sift_down(values, count, start - 1u);
        for (CCUINT32 end = count; end > 1; end--)
        {
            CCUINT32 temporary = values[0];

            values[0] = values[end - 1u];
            values[end - 1u] = temporary;
            charset_sift_down(values, end - 1u, 0);
        }
    }
    for (CCUINT32 index = 0; index < count; index++)
    {
        if (unique == 0 || values[index] != values[unique - 1u])
            values[unique++] = values[index];
    }
    set->size = unique * (CCUINT32)sizeof(CCUINT32);
    return 0;
}
