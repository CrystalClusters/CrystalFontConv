# CrystalFontConv

`CrystalFontConv` 是水晶簇体系的命令行矢量字体转换工具，通过 FreeType 2.14.1 读取 `.ttf`、`.otf`、`.ttc` 字体，生成 CFT v1.0 二进制字体文件，并对生成文件执行完整结构校验。

## 能力范围

- 输出归一化字形度量、闭合二次贝塞尔轮廓、空白字形记录和可选旧式 `kern` 格式 0 字距表
- 按全部 Unicode charmap、码点范围和 UTF-8 文本选择导出字符集
- 支持 TTC Face 索引、三次贝塞尔曲线自适应降阶和曲线容差配置
- 提供 `--info` 完整解析校验，核验文件头、段布局、双索引连续性、闭合轮廓、排序规则和两级 CRC-32
- 仅构建 Windows amd64 与 Linux amd64 本机目标

二进制布局见 [CFT 矢量字体文件格式规范](docs/cft-format.md)，命令行参数见 [命令行契约](docs/cli-usage.md)。

## 目录结构

```text
CCMake/build_files/     CCMake 平台配置和构建脚本
depends/                CrystalStd 1.1.1 与 FreeType 2.14.1 离线依赖
docs/                   格式规范、命令行文档和测试规格
src/                    转换器源码
tests/                  自动化验证程序
build.bat               Windows amd64 构建入口
build.sh                Linux amd64 构建入口
```

## 依赖组件

仓库已预置构建所需的预编译静态库、头文件和 `CCMake` 可执行文件，无需额外联网拉取依赖：

| 组件 | 版本 | 仓库路径 | 来源 | 许可证 |
| :--- | :--- | :--- | :--- | :--- |
| `CrystalStd` | `v1.1.1` | `depends/CrystalStd-v1.1.1/` | [CrystalClusters/CrystalStd](https://github.com/CrystalClusters/CrystalStd) | 见上游仓库 `LICENSE` |
| `CCMake` | 预置二进制 | `CCMake/` | [CrystalClusters/CCMake](https://github.com/CrystalClusters/CCMake) | 见上游仓库 `LICENSE` |
| `FreeType` | `2.14.1` | `depends/freetype-2.14.1/` | [www.freetype.org](https://www.freetype.org) | FTL / GPLv2 双许可 |

## 构建环境配置

本仓库不包含编译器工具链（`toolchain/`），构建前需在系统上安装 `x86_64` 的 `gcc` 并确保命令行可直接调用。

### Windows 环境

1. 安装 **MinGW-w64（x86_64 / `win64`）** 工具链，例如从 [WinLibs](https://winlibs.com/) 获取压缩包并解压到本地目录（如 `D:\mingw64`），或通过 MSYS2 安装 `mingw-w64-x86_64-gcc`。
2. 将工具链的 `bin` 目录（例如 `D:\mingw64\bin`）加入系统环境变量 `PATH`。
3. 重新打开终端（`cmd.exe` 或 PowerShell），验证 `gcc` 为 `x86_64` 目标：

```bat
where gcc
gcc --version
gcc -dumpmachine
```

`gcc -dumpmachine` 输出应当包含 `x86_64`（例如 `x86_64-w64-mingw32`）。

### Linux 环境

1. 安装 `gcc`、`bash` 及基础 C 开发环境：

```bash
# Debian / Ubuntu
sudo apt update && sudo apt install -y build-essential bash

# Arch Linux
sudo pacman -S --needed gcc glibc bash

# Fedora
sudo dnf install -y gcc glibc-devel bash
```

2. 验证编译器和 `glibc` 版本：

```bash
gcc --version
gcc -dumpmachine
ldd --version
```

`depends/freetype-2.14.1/lib/{debug,release}/linux/x64/` 中的预编译 `libfreetype*.a` 引用了 `__isoc23_strtol`，因此 Linux 构建主机和目标运行环境要求 **glibc ≥ 2.38**（例如 Ubuntu 24.04、Debian 13、Fedora 39 及更高版本）。在更低 `glibc` 版本的系统上构建时，需使用本机工具链重新编译 FreeType 2.14.1 并替换对应静态库。

## 构建方式

Windows amd64：

```bat
build.bat
build.bat release
```

Linux amd64：

```bash
bash build.sh
bash build.sh release
```

构建产物为：

```text
out/windows_amd64_bin/CrystalFontConv.exe
out/linux_amd64_bin/CrystalFontConv
```

## 测试方式

构建生成 `CrystalFontConvTests`。测试程序接收三个真实字体路径和工作目录参数：

```bat
out\windows_amd64_bin\CrystalFontConvTests.exe <font.ttf> <font.otf> <font.ttc> out\test_tmp
```

Linux 下调用同名无后缀测试程序。测试规格见 [CFT 转换工具测试规格](docs/tests/cft_conv.md)。

## 开源许可证

本项目源码基于 [MIT License](LICENSE) 发布（Copyright (c) 2026 水晶簇-CrystalClusters）。

### 第三方版权声明

本软件静态链接了 FreeType（依据 FreeType License，FTL，或 GPLv2 双许可分发）：

> Portions of this software are copyright © 1996-2025 The FreeType Project (www.freetype.org). All rights reserved.

`CrystalStd` 与 `CCMake` 为水晶簇组织开源项目，按其各自仓库根目录 `LICENSE` 条款分发。
