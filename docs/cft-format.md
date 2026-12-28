# CFT 矢量字体文件格式规范

本文档定义水晶簇定制矢量字体文件（`.cft`）v1.0 的二进制布局、几何语义、校验算法及读写契约，供编码工具与下游解析端直接遵循。

## 规范范围

`.cft` v1.0 面向实时 GPU 矢量渲染管线，仅存储字形的闭合轮廓、统一阶数的二次贝塞尔与直线段、字形排版度量、全局字体度量及可选旧式字距表。

本格式遵循以下客观边界：

- 仅包含未压缩的原始二进制结构体，不包含位图图集、SDF 纹理或任何压缩编码。
- 仅存储独立于字号的归一化矢量几何，不绑定特定渲染着色器算法（不含三角剖分索引、分带表或 BVH 等管线私有加速结构）。
- 保留源字体的原始轮廓绕向，不要求编码端执行轮廓布尔求交或自交修复。
- 仅记录旧式 `kern` 语义的水平字距对，不包含 OpenType `GPOS` / `GSUB` 复杂排版脚本表。
- 不包含彩色图层（`COLR` / `CPAL`）与嵌入式 SVG 字形。

本文档中的模态词遵循以下约定：**必须 / 不得**表示强制要求，**应当 / 不应当**表示强烈建议，**可以**表示可选行为。

## 二进制约定

- **字节序**：所有多字节整数与 IEEE 754 单精度浮点数（`float`）必须采用**小端序**（Little-Endian）存储。
- **浮点数**：所有 `float` 字段必须为有限值（不得为 `NaN` 或 `Inf`）。
- **结构对齐**：文件内所有定长结构体均满足自然对齐且字节数为 16 的整数倍，结构体内部不得存在隐式填充空洞。
- **段对齐**：每个非空数据段的起始文件偏移必须为 16 的整数倍；若相邻段之间存在填充字节，填充字节必须全部写为 `0x00`。
- **空段表示**：某数据段条目数为 `0` 时，文件头中对应的段偏移字段必须写为 `0`。
- **保留字段**：所有 `reserved` 字段与未定义标志位在写入时必须清零；解析端在校验版本号兼容的前提下不得仅因未知扩展保留位而误崩（但主版本不匹配时必须拒绝加载）。

## 坐标系

`.cft` 统一采用归一化字体设计空间（`em-square`）：

- **坐标原点**：基线（Baseline）位于 `y = 0.0f`，水平参考原点位于字形笔触起始位置 `x = 0.0f`。
- **轴向**：**X 轴向右为正，Y 轴向上为正**。若下游渲染管线采用 Y 轴向下屏幕空间，必须由下游在投影或采样变换中自行翻转。
- **归一化公式**：`normalized_value = (float)raw_design_unit / (float)units_per_em`。
- **原始网格还原**：下游可通过文件头中的 `units_per_em` 将任意度量或控制点乘回近似设计单位。
- **填充规则**：轮廓采用**非零绕数规则**（Non-Zero Winding Rule）判定实心区域与内部镂空，写入端必须保留源字体的原始轮廓方向。

## 文件整体布局

`.cft` 文件由定长文件头与四个按固定顺序排列的连续数组段组成：

```text
+-----------------------------------+  offset = 0
| CFTHeader (128 bytes)             |
+-----------------------------------+  offset = glyph_offset (16B aligned)
| CFTGlyph[glyph_count]             |  48 bytes / entry
+-----------------------------------+  offset = contour_offset (16B aligned)
| CFTContour[contour_count]         |  16 bytes / entry
+-----------------------------------+  offset = curve_offset (16B aligned)
| CFTCurve[curve_count]             |  32 bytes / entry
+-----------------------------------+  offset = kern_offset (16B aligned)
| CFTKernPair[kern_pair_count]      |  16 bytes / entry
+-----------------------------------+  EOF (file_size)
```

文件载荷区定义为字节区间 `[128, file_size)`。当所有数据段均为空时，`file_size` 等于 `128`，载荷区为空。

各段索引关系如下：

```text
CFTGlyph
  ├─ [first_contour .. first_contour + contour_count) ──> CFTContour
  └─ [first_curve   .. first_curve   + curve_count)   ──> CFTCurve (字形全部曲线连续存放)
                                                             ▲
CFTContour                                                   │
  └─ [first_curve   .. first_curve   + curve_count) ─────────┘
```

这种双索引设计同时服务于两类下游消费者：仅需遍历字形全部曲线段的着色器可直接读取 `CFTGlyph` 指向的连续 `CFTCurve` 切片；需要闭合轮廓拓扑的三角剖分、描边或几何分析管线可通过 `CFTContour` 逐环读取。

## 数据结构定义

以下结构体定义使用 C 标准固定宽度类型，`float` 占用 4 字节（IEEE 754 binary32）。

### 文件头（CFTHeader）

`CFTHeader` 固定为 **128 字节**。

| 偏移 | 长度 | 类型 | 字段名 | 语义说明 |
| ---: | ---: | :--- | :--- | :--- |
| 0 | 4 | `uint8_t[4]` | `magic` | 魔数，固定为 `{'C', 'F', 'T', '\0'}`（小端 `uint32_t` 为 `0x00544643`） |
| 4 | 2 | `uint16_t` | `version_major` | 格式主版本号，本规范为 `1` |
| 6 | 2 | `uint16_t` | `version_minor` | 格式次版本号，本规范为 `0` |
| 8 | 4 | `uint32_t` | `flags` | 文件级标志位，见下文标志表 |
| 12 | 4 | `uint32_t` | `header_size` | 文件头字节数，v1.0 固定为 `128` |
| 16 | 8 | `uint64_t` | `file_size` | 文件总字节数 |
| 24 | 4 | `uint32_t` | `units_per_em` | 源字体每 `em` 的设计单位数，必须大于 `0` |
| 28 | 4 | `float` | `curve_tolerance` | 高阶曲线转二次贝塞尔的细分容差（`em`），必须大于 `0.0f` |
| 32 | 4 | `float` | `ascender` | 全局上升部高度（`em`），通常为正 |
| 36 | 4 | `float` | `descender` | 全局下降部深度（`em`），通常为负 |
| 40 | 4 | `float` | `line_height` | 推荐行距高度（`em`） |
| 44 | 4 | `float` | `underline_position` | 下划线基线偏移（`em`） |
| 48 | 4 | `float` | `underline_thickness` | 下划线线宽（`em`） |
| 52 | 4 | `float` | `bbox_x_min` | 字体全局包围盒最小 X（`em`） |
| 56 | 4 | `float` | `bbox_y_min` | 字体全局包围盒最小 Y（`em`） |
| 60 | 4 | `float` | `bbox_x_max` | 字体全局包围盒最大 X（`em`） |
| 64 | 4 | `float` | `bbox_y_max` | 字体全局包围盒最大 Y（`em`） |
| 68 | 4 | `uint32_t` | `glyph_count` | 字形索引表条目数 |
| 72 | 8 | `uint64_t` | `glyph_offset` | 字形索引表起始字节偏移 |
| 80 | 4 | `uint32_t` | `contour_count` | 轮廓表条目数 |
| 84 | 4 | `uint32_t` | `curve_count` | 曲线段表条目数 |
| 88 | 8 | `uint64_t` | `contour_offset` | 轮廓表起始字节偏移 |
| 96 | 8 | `uint64_t` | `curve_offset` | 曲线段表起始字节偏移 |
| 104 | 4 | `uint32_t` | `kern_pair_count` | 字距表条目数 |
| 108 | 4 | `uint32_t` | `reserved0` | 保留字段，必须为 `0` |
| 112 | 8 | `uint64_t` | `kern_offset` | 字距表起始字节偏移 |
| 120 | 4 | `uint32_t` | `payload_crc32` | 载荷区 `[128, file_size)` 的 IEEE 802.3 CRC-32 |
| 124 | 4 | `uint32_t` | `header_crc32` | 文件头 `[0, 124)` 的 IEEE 802.3 CRC-32 |

`CFTHeader.flags` 位定义：

| 位 | 掩码 | 常量名 | 语义 |
| ---: | :--- | :--- | :--- |
| 0 | `0x00000001` | `CFT_HEADER_FLAG_HAS_KERN` | 置位表示文件包含非空字距表，必须与 `kern_pair_count > 0` 一致 |
| 1..31 | `0xFFFFFFFE` | — | 保留位，写入必须为 `0` |

### 字形索引项（CFTGlyph）

`CFTGlyph` 固定为 **48 字节**。全部条目必须按 `codepoint` **严格升序排列且互不重复**，以便解析端以 O(log N) 二分查找定位码点。

| 偏移 | 长度 | 类型 | 字段名 | 语义说明 |
| ---: | ---: | :--- | :--- | :--- |
| 0 | 4 | `uint32_t` | `codepoint` | Unicode 标量值（`0x0000`–`0xD7FF` 或 `0xE000`–`0x10FFFF`） |
| 4 | 4 | `uint32_t` | `flags` | 字形级标志位，见下文标志表 |
| 8 | 4 | `uint32_t` | `first_contour` | 在轮廓表中的起始下标 |
| 12 | 4 | `uint32_t` | `contour_count` | 该字形的轮廓数量 |
| 16 | 4 | `uint32_t` | `first_curve` | 在曲线段表中的起始下标 |
| 20 | 4 | `uint32_t` | `curve_count` | 该字形的曲线段总数 |
| 24 | 4 | `float` | `advance_x` | 水平步进宽度（`em`） |
| 28 | 4 | `float` | `lsb` | 水平左侧边距（`left_side_bearing`，`em`） |
| 32 | 4 | `float` | `bbox_x_min` | 字形轮廓包围盒最小 X（`em`） |
| 36 | 4 | `float` | `bbox_y_min` | 字形轮廓包围盒最小 Y（`em`） |
| 40 | 4 | `float` | `bbox_x_max` | 字形轮廓包围盒最大 X（`em`） |
| 44 | 4 | `float` | `bbox_y_max` | 字形轮廓包围盒最大 Y（`em`） |

`CFTGlyph.flags` 位定义：

| 位 | 掩码 | 常量名 | 语义 |
| ---: | :--- | :--- | :--- |
| 0 | `0x00000001` | `CFT_GLYPH_FLAG_EMPTY` | 置位表示空白字形（如空格 `0x20`），无任何轮廓或曲线段，仅保留 `advance_x` 等排版度量 |
| 1..31 | `0xFFFFFFFE` | — | 保留位，写入必须为 `0` |

对于空白字形，写入端必须将 `first_contour`、`contour_count`、`first_curve`、`curve_count`、`lsb` 及 `bbox_*` 字段全部写为 `0`。

对于非空字形：

- `first_contour + contour_count <= header.contour_count`。
- `first_curve + curve_count <= header.curve_count`。
- 所有属于该字形的 `CFTContour` 的曲线下标区间必须按序首尾相接、互不重叠，且完整覆盖 `[first_curve, first_curve + curve_count)`。
- `bbox_*` 必须包络该字形内所有曲线段的控制点紧致极值（或曲线实际极值；至少不得漏包曲线上任何真实点）。

### 轮廓描述项（CFTContour）

`CFTContour` 固定为 **16 字节**。

| 偏移 | 长度 | 类型 | 字段名 | 语义说明 |
| ---: | ---: | :--- | :--- | :--- |
| 0 | 4 | `uint32_t` | `first_curve` | 在曲线段表中的起始下标 |
| 4 | 4 | `uint32_t` | `curve_count` | 该轮廓包含的曲线段数量，必须大于 `0` |
| 8 | 4 | `uint32_t` | `flags` | 轮廓级标志位，见下文标志表 |
| 12 | 4 | `uint32_t` | `reserved` | 保留字段，必须为 `0` |

`CFTContour.flags` 位定义：

| 位 | 掩码 | 常量名 | 语义 |
| ---: | :--- | :--- | :--- |
| 0 | `0x00000001` | `CFT_CONTOUR_FLAG_CLOSED` | 置位表示闭合轮廓；v1.0 中所有输出轮廓必须置位 |
| 1..31 | `0xFFFFFFFE` | — | 保留位，写入必须为 `0` |

闭合轮廓内任意相邻两段曲线必须满足首尾精确相等：对所有 `0 <= i < curve_count`，第 `i` 段的终点 `(p2_x, p2_y)` 必须等于第 `(i + 1) % curve_count` 段的起点 `(p0_x, p0_y)`。

### 曲线段（CFTCurve）

`CFTCurve` 固定为 **32 字节**（对齐为两个 128 位通道，便于 GPU 缓冲直接映射）。

| 偏移 | 长度 | 类型 | 字段名 | 语义说明 |
| ---: | ---: | :--- | :--- | :--- |
| 0 | 4 | `float` | `p0_x` | 起点 X（`em`） |
| 4 | 4 | `float` | `p0_y` | 起点 Y（`em`） |
| 8 | 4 | `float` | `p1_x` | 控制点 X（`em`） |
| 12 | 4 | `float` | `p1_y` | 控制点 Y（`em`） |
| 16 | 4 | `float` | `p2_x` | 终点 X（`em`） |
| 20 | 4 | `float` | `p2_y` | 终点 Y（`em`） |
| 24 | 4 | `uint32_t` | `type` | 曲线段类型枚举 |
| 28 | 4 | `uint32_t` | `reserved` | 保留字段，必须为 `0` |

曲线段类型枚举：

| 数值 | 常量名 | 数学定义 | 写入约束 |
| ---: | :--- | :--- | :--- |
| `0` | `CFT_CURVE_LINE` | 直线段 `P(t) = (1 - t)P0 + tP2` | `p1` 必须写入中点 `0.5f * (p0 + p2)` |
| `1` | `CFT_CURVE_QUAD` | 二次贝塞尔 `P(t) = (1 - t)^2 P0 + 2t(1 - t)P1 + t^2 P2` | 源轮廓为三次贝塞尔时，必须按 `curve_tolerance` 细分降阶 |

由于直线段同时满足中点退化二次贝塞尔表达式，解析端可以按需要二选一处理：

- 统一路径：忽略 `type` 字段，将全部条目作为二次贝塞尔求值。
- 优化路径：检测 `type == CFT_CURVE_LINE` 时走直线快速分支。

### 字距修正项（CFTKernPair）

`CFTKernPair` 固定为 **16 字节**。全部条目必须先按 `left_codepoint` 升序、再按 `right_codepoint` 升序排列，且组合 `(left_codepoint, right_codepoint)` 唯一。修正量等于 `0.0f` 的组合应当省略。

| 偏移 | 长度 | 类型 | 字段名 | 语义说明 |
| ---: | ---: | :--- | :--- | :--- |
| 0 | 4 | `uint32_t` | `left_codepoint` | 左侧字符 Unicode 标量值 |
| 4 | 4 | `uint32_t` | `right_codepoint` | 右侧字符 Unicode 标量值 |
| 8 | 4 | `float` | `advance_delta_x` | 水平步进修正量（`em`），负值表示收紧字距 |
| 12 | 4 | `uint32_t` | `reserved` | 保留字段，必须为 `0` |

## 曲线降阶规则

源字体包含三次贝塞尔段 `C(t) = (P0, P1, P2, P3)` 时，写入端必须将其转换为误差不超过 `header.curve_tolerance` 的一段或多段二次贝塞尔曲线。

推荐采用递归 de Casteljau 中点细分搭配二次逼近误差判据：

1. 对当前三次段 `(P0, P1, P2, P3)`，构造对称端点切线交点/平均逼近控制点：
   `Q1 = 0.75f * (P1 + P2) - 0.25f * (P0 + P3)`。
2. 衡量逼近二次曲线 `(P0, Q1, P3)` 与原三次曲线 `(P0, P1, P2, P3)` 的精确最大偏差上界：`d = ||P0 - 3*P1 + 3*P2 - P3|| * (sqrt(3) / 36)`（约 `0.048113f * ||P0 - 3*P1 + 3*P2 - P3||`；可使用保守系数 `0.05f` 避免开方）。
3. 若上界小于等于 `curve_tolerance`（或达到合理防无限递归深度上限），输出单段 `CFT_CURVE_QUAD(P0, Q1, P3)`。
4. 否则用 de Casteljau 在 `t = 0.5` 处将三次段一分为二，保持共享中点坐标完全一致，分别递归处理左右半段。

零长度退化直线段（`p0 == p2` 且为直线）应当丢弃；若某轮廓丢弃退化段后剩余 `0` 段，该轮廓不得写入轮廓表。

## 完整性校验

`.cft` 采用标准 **IEEE 802.3 CRC-32**（初始种子 `0`，多项式 `0xEDB88320` 反射形式，与 `CrystalStd` 中的 `cc_crc32` 一致）：

- `payload_crc32`：
  - 当 `file_size > 128` 时，为文件字节区间 `[128, file_size)`（含段间零填充字节）的 CRC-32。
  - 当 `file_size == 128` 时，必须为 `0`。
- `header_crc32`：固定为文件头前 124 字节 `[0, 124)` 的 CRC-32。

## C 语言映射定义

以下定义与本规范各字段偏移严格一一对应：

```c
#ifndef _INCLUDE_CFT_FORMAT_H_
#define _INCLUDE_CFT_FORMAT_H_

#include <stdint.h>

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
    uint8_t  magic[4];
    uint16_t version_major;
    uint16_t version_minor;
    uint32_t flags;
    uint32_t header_size;
    uint64_t file_size;
    uint32_t units_per_em;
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
    uint32_t glyph_count;
    uint64_t glyph_offset;
    uint32_t contour_count;
    uint32_t curve_count;
    uint64_t contour_offset;
    uint64_t curve_offset;
    uint32_t kern_pair_count;
    uint32_t reserved0;
    uint64_t kern_offset;
    uint32_t payload_crc32;
    uint32_t header_crc32;
} CFTHeader;

typedef struct cft_glyph
{
    uint32_t codepoint;
    uint32_t flags;
    uint32_t first_contour;
    uint32_t contour_count;
    uint32_t first_curve;
    uint32_t curve_count;
    float    advance_x;
    float    lsb;
    float    bbox_x_min;
    float    bbox_y_min;
    float    bbox_x_max;
    float    bbox_y_max;
} CFTGlyph;

typedef struct cft_contour
{
    uint32_t first_curve;
    uint32_t curve_count;
    uint32_t flags;
    uint32_t reserved;
} CFTContour;

typedef struct cft_curve
{
    float    p0_x;
    float    p0_y;
    float    p1_x;
    float    p1_y;
    float    p2_x;
    float    p2_y;
    uint32_t type;
    uint32_t reserved;
} CFTCurve;

typedef struct cft_kern_pair
{
    uint32_t left_codepoint;
    uint32_t right_codepoint;
    float    advance_delta_x;
    uint32_t reserved;
} CFTKernPair;

_Static_assert(sizeof(CFTHeader) == 128, "CFTHeader size mismatch");
_Static_assert(sizeof(CFTGlyph) == 48, "CFTGlyph size mismatch");
_Static_assert(sizeof(CFTContour) == 16, "CFTContour size mismatch");
_Static_assert(sizeof(CFTCurve) == 32, "CFTCurve size mismatch");
_Static_assert(sizeof(CFTKernPair) == 16, "CFTKernPair size mismatch");

#endif
```

## 解析端校验步骤

合规解析端在加载 `.cft` 文件时必须依次执行以下检查，任一项失败均应当拒绝加载并返回错误：

1. **长度校验**：实际文件字节数必须大于等于 `128`。
2. **魔数与版本校验**：`magic` 必须为 `{'C', 'F', 'T', '\0'}`；`version_major` 必须等于 `1`；`header_size` 必须等于 `128`；`file_size` 必须等于实际文件字节数。
3. **CRC 校验**：计算 `[0, 124)` 的 CRC-32 并与 `header_crc32` 比对；若 `file_size > 128`，计算 `[128, file_size)` 的 CRC-32 并与 `payload_crc32` 比对；若 `file_size == 128`，`payload_crc32` 必须为 `0`。
4. **全局度量校验**：`units_per_em > 0`；`curve_tolerance > 0.0f`；所有浮点字段为有限值。
5. **段边界校验**：使用无溢出算术检查各非空段的 `offset >= 128`、`offset % 16 == 0` 且 `offset + count * sizeof(entry) <= file_size`；各空段 `offset == 0`；非空段之间不得发生字节重叠，且满足固定顺序 `glyph -> contour -> curve -> kern`。
6. **标志一致性校验**：`(flags & CFT_HEADER_FLAG_HAS_KERN) != 0` 当且仅当 `kern_pair_count > 0`。
7. **索引与排序校验**（完整加载模式推荐执行）：
   - `CFTGlyph` 数组按 `codepoint` 严格升序；各非空字形轮廓与曲线区间合法且连续。
   - `CFTContour` 数组 `curve_count > 0` 且区间合法。
   - `CFTCurve` 数组 `type` 仅取 `0` 或 `1`，坐标有限；若 `type == CFT_CURVE_LINE`，`p1` 为 `p0` 与 `p2` 中点。
   - `CFTKernPair` 数组按 `(left_codepoint, right_codepoint)` 严格升序。

## 兼容演进规则

- **次版本递增（`version_minor`）**：仅允许在保留字段、标志位或文件尾部追加向后兼容的扩展结构；v1.0 解析端应当能通过 `header_size` 与各段显式偏移忽略未知扩展。
- **主版本递增（`version_major`）**：当既有结构体布局、坐标系方向、曲线语义或校验算法发生不兼容变更时必须递增主版本；解析端必须拒绝主版本不同的文件。
