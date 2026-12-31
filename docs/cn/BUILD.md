# 在本机编译 Open705CN

[首页](../../README.md) · [研究与测试](RESEARCH.md) · [安装前必读](INSTALL.md)

## 能编译出什么

公开分支 `cn` 提供 **Cortex-A9 静态库**、离线测试和一张频谱底图。以 J140 beta v1.11.54 对应源码为例，脚本编译 145 个目标文件，包括菜单、主屏、接收、数字语音接口、ATV 行处理和部分驱动。无需连接电台，也不需要下载原厂固件。

## Linux / WSL Debian

在 Linux 文件系统中使用新的工作目录。以下工具组合用 GCC Arm Embedded 12.2.1 验证过。建议预留数百 MB 构建空间，工具链安装另计。

```sh
sudo apt update
sudo apt install git build-essential python3 gcc-arm-none-eabi binutils-arm-none-eabi libnewlib-arm-none-eabi
git clone --branch cn --single-branch https://github.com/BI1BIF/Open705CN.git
cd Open705CN
git rev-parse HEAD
bash tools/build-cn.sh
```

内存较小时可运行 `JOBS=1 bash tools/build-cn.sh`。检查最后一行的目标数量以及以下输出。

```sh
cd build/cn-source
arm-none-eabi-ar t libopen705cn.a | wc -l
grep -E '^(atv625|view|radio|menu|owner_voice|sdhi)\.o$' objects.txt
cmp tf-card/OPEN705/WALL/SCOPE.BMP ../../tf-card/OPEN705/WALL/SCOPE.BMP
cd ../..
```

- `libopen705cn.a` 是编译出的 ARM 对象归档。可用 `arm-none-eabi-size` 查看各对象大小，不能将总和视为最终固件占用。
- `objects.txt` 列出归档成员。构建复用固件 Makefile 的 J140 条件编译选项，让收发两侧共用的声明一致。脚本没有连接硬件、运行目标代码、生成密钥或写入设备的步骤。
- `tf-card/` 只含可选的默认星云。请勿把静态库、对象文件或源代码 ZIP 放到电台更新目录。

## 继续验证

```sh
python3 -B tools/owner_translation_test.py
bash tools/26_light_check.sh
bash tools/owner_digi/sstv_scan.sh
make -s -C main/firmware boundary
# 需要 Verilator 5 和支持 C++17 的编译器
sudo apt install verilator
bash research/atv/check.sh
```

可对照[每个测试的范围](RESEARCH.md#离线测试)。测试脚本会在本地生成构建或证据文件。若缺少 Verilator 5，可先独立完成 ARM 构建。

## 距离可安装固件还有哪些步骤

[编译目标](../../tools/cn-source.mk)明确排除了启动汇编、镜像、模块表、依赖字库的单元和信任配置。完整工程还需生成授权字库和资源、匹配 FPGA 位流和 DSP 镜像、编译模块并配对引导与恢复文件，再完成地区与布局检查、链接、签名和整包验收。当前公开分支没有提供完成上述步骤所需的全部输入。不能靠将静态库改名、拼入上游固件或直接运行上游安装脚本得到 CN 刷机包。
