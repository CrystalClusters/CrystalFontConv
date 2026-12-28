# CFT 转换工具测试规格

## CFT-FORMAT-001 定长结构体布局符合规范

- 状态：自动
- 前置：`src/cft_format.h` 可独立编译
- 步骤：编译包含 `CFTHeader`、`CFTGlyph`、`CFTContour`、`CFTCurve`、`CFTKernPair` 的静态断言，并核对各字段偏移
- 预期：五个结构体尺寸依次为 `128`、`48`、`16`、`32`、`16` 字节，全部字段偏移与 `docs/cft-format.md` 一致
- 真值来源：规范（`../cft-format.md`“数据结构定义”）
- 平台：Windows amd64、Linux amd64
- 级别：quick
- 代码：[test_cft_conv.c](../../tests/test_cft_conv.c)

## CFT-CHARSET-001 字符集合并去重并保持升序

- 状态：自动
- 前置：测试进程可调用字符集模块
- 步骤：叠加相互重叠的十进制范围、十六进制范围、UTF-8 文本和重复 Unicode 标量，再执行最终排序去重；另输入代理区标量、越界标量和非法 UTF-8 序列
- 预期：合法输入得到严格升序且唯一的 Unicode 标量数组；代理区标量、越界标量和非法 UTF-8 序列被拒绝
- 真值来源：规范（`../cft-format.md`“字形索引项”）
- 平台：Windows amd64、Linux amd64
- 级别：quick
- 代码：[test_cft_conv.c](../../tests/test_cft_conv.c)

## CFT-CURVE-001 三次曲线细分保持端点连续

- 状态：自动
- 前置：测试进程可调用三次曲线降阶函数
- 步骤：对固定三次贝塞尔曲线分别以宽松容差和严格容差降阶，检查输出曲线数量、段类型、端点链和采样误差
- 预期：严格容差产生更多二次段；所有相邻段首尾坐标逐位相等；采样误差不超过指定容差
- 真值来源：规范（`../cft-format.md`“曲线降阶规则”）
- 平台：Windows amd64、Linux amd64
- 级别：quick
- 代码：[test_cft_conv.c](../../tests/test_cft_conv.c)

## CFT-CONVERT-001 TTF 转换保留排版数据

- 状态：自动
- 前置：提供含旧式 `kern` 表的 TTF 字体及输出目录
- 步骤：提取 `0x20-0x7E`，写出 `.cft` 文件，执行完整解析校验，并分别以默认模式和 `--no-kern` 模式转换
- 预期：输出通过完整校验；`0x20` 置位 `CFT_GLYPH_FLAG_EMPTY` 且仅保留 `advance_x`；默认模式字距数量非零并置位 `CFT_HEADER_FLAG_HAS_KERN`；`--no-kern` 模式清空字距段并清除标志
- 真值来源：规范（`../cft-format.md`“字形索引项”“字距修正项”）
- 平台：Windows amd64、Linux amd64
- 级别：full
- 代码：[test_cft_conv.c](../../tests/test_cft_conv.c)

## CFT-CONVERT-002 OTF 三次轮廓完成降阶输出

- 状态：自动
- 前置：提供含三次轮廓的 OTF 字体及输出目录
- 步骤：提取 `0x41-0x5A`，写出 `.cft` 文件并执行完整解析校验
- 预期：输出通过完整校验，存在非空字形和二次曲线，全部轮廓闭合且索引连续
- 真值来源：规范（`../cft-format.md`“曲线降阶规则”）
- 平台：Windows amd64、Linux amd64
- 级别：full
- 代码：[test_cft_conv.c](../../tests/test_cft_conv.c)

## CFT-CONVERT-003 TTC 面索引选择指定字体

- 状态：自动
- 前置：提供具有多个 Face 的 TTC 字体及输出目录
- 步骤：分别使用 `face_index = 0` 和 `face_index = 1` 转换同一字符范围，并尝试越界面索引
- 预期：两个合法索引均产出可校验文件且度量或轮廓存在差异；越界索引返回明确失败
- 真值来源：规范（`../cft-format.md`“文件头”）
- 平台：Windows amd64、Linux amd64
- 级别：full
- 代码：[test_cft_conv.c](../../tests/test_cft_conv.c)

## CFT-GEOMETRY-001 字形轮廓满足拓扑连续性

- 状态：自动
- 前置：存在通过校验的非空 `.cft` 文件
- 步骤：逐个读取 `CFTGlyph`、`CFTContour`、`CFTCurve`，核对全局区间覆盖、轮廓区间衔接及每条轮廓的闭合端点
- 预期：所有非空字形完整覆盖轮廓表和曲线表，轮廓区间按序无重叠，所有相邻曲线及首尾曲线端点逐位相等
- 真值来源：规范（`../cft-format.md`“文件整体布局”“轮廓描述项”）
- 平台：Windows amd64、Linux amd64
- 级别：quick
- 代码：[test_cft_conv.c](../../tests/test_cft_conv.c)

## CFT-VALIDATE-001 完整校验接受合规文件

- 状态：自动
- 前置：存在由工具写出的合规 `.cft` 文件
- 步骤：读取文件字节并执行内存校验与文件校验
- 预期：两种校验均返回成功，文件头字段、段数量、载荷 CRC 与文件头 CRC 均可读取
- 真值来源：规范（`../cft-format.md`“完整性校验”）
- 平台：Windows amd64、Linux amd64
- 级别：quick
- 代码：[test_cft_conv.c](../../tests/test_cft_conv.c)

## CFT-VALIDATE-002 损坏字节触发完整校验拒绝

- 状态：自动
- 前置：存在一份合规 `.cft` 文件的内存副本
- 步骤：分别篡改魔数、文件头 CRC 覆盖字段、载荷 CRC 覆盖字节、段偏移和文件长度
- 预期：每种损坏样本均被拒绝，错误信息指出对应校验类别
- 真值来源：规范（`../cft-format.md`“解析端校验步骤”）
- 平台：Windows amd64、Linux amd64
- 级别：quick
- 代码：[test_cft_conv.c](../../tests/test_cft_conv.c)

## CFT-MEMORY-001 转换流程退出后无分配残留

- 状态：自动
- 前置：Debug 构建启用 `ccalloc` 泄漏审计
- 步骤：连续执行字体提取、写入和校验，显式释放全部模块句柄后退出进程
- 预期：进程正常退出，诊断输出不存在 `[ccalloc] leak` 记录
- 真值来源：仓库内存分配契约
- 平台：Windows amd64、Linux amd64
- 级别：full
- 代码：[test_cft_conv.c](../../tests/test_cft_conv.c)
