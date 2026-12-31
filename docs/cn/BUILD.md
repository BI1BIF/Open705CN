# 在本机编译 Open705CN

[首页](../../README.md) · [研究与测试](RESEARCH.md) · [安装前必读](INSTALL.md)

## 一条命令生成日版双系统升级包

**J140 beta v1.11.54 · Source 17b8b934d252**。你只需自行准备未经修改的日版 Icom 1.40 文件 `705J140.dat`。无需旧测试包、项目私钥、Quartus、专用字库或连接电台。首次构建要联网获取工具链和三项公开依赖。

> [!WARNING]
> **构建输入和电台现有系统是两件事。** 可以用原厂 DAT 构建，但产物只针对已有日版双系统、左侧 Icom 1.40、右侧 Open705CN .52 或 .53 的布局。仅有原厂系统、其他地区、其他槽位布局或已是 .54 的机器请勿刷入。请先读[安装说明](INSTALL.md)。

在 x86-64 Linux 或 WSL2 Debian 安装 Git、Python 3.10+ 和 Docker，先用 `docker info` 确认当前账号可以运行本地 Linux 容器。在 Linux 文件系统中执行以下命令，把最后一行的路径换成你自己的 DAT 路径。

```sh
git clone --branch cn --single-branch https://github.com/BI1BIF/Open705CN.git
cd Open705CN
python3 tools/j140/build.py "/path/to/705J140.dat"
```

在 WSL 中，Windows 的下载目录通常在 `/mnt/c/Users/你的用户名/Downloads/`。有空格的路径请保留双引号。输入文件可以放在仓库外。使用本地 Docker 引擎，不要把原厂 DAT 提交到 GitHub。

成功后打开 `dist/Open705CN-J140-beta-v1.11.54-source.zip`。

| 文件 | 用途 |
| --- | --- |
| `IC-705/705J140B1-11-54.dat` | 双系统升级文件，含配套引导、应用和 12 个模块 |
| `OPEN705/BIRESC.BIN` | 与引导配对的卡上恢复程序 |
| `OPEN705/WALL/SCOPE.BMP` | 可选星云底图。已有自选底图可以跳过 |
| `README.txt`、`SHA256.txt`、`NOTICES/` | 在电脑上阅读和校验 |

脚本从当前 Git 提交导出源码并在临时目录构建。已跟踪的构建输入若有未提交修改会停止，未跟踪文件不会参与。原厂文件仅在本机读取。Docker 构建上下文只发送 Dockerfile，编译阶段容器断网。脚本不会写卡、刷机、签发 OTA 或上传产物。

## 校验和离线重建

| 文件 | SHA-256 |
| --- | --- |
| 输入 705J140.dat | `2522f62211ad5fdb313e793f94bb0574a22327660bdbde47ba9124f424114e45` |
| 输出 DAT | `04648147e3f34cdc9e57b8a20dda2fb5ea73ce4f7d72a5889a6df500b6726ccb` |
| BIRESC.BIN | `44ec59651cb3de5d8b92627db2f5e6c9f8af12c709b0ec0cfa796111aa8e8bc8` |

首次成功后保留本地 Docker 镜像和 `~/.cache/open705cn/j140/`，可以在新目录里重复构建。

```sh
python3 tools/j140/build.py "/path/to/705J140.dat" --offline --out dist/repeat
cmp dist/Open705CN-J140-beta-v1.11.54-source.zip dist/repeat/Open705CN-J140-beta-v1.11.54-source.zip
python3 -B tools/j140/test_build.py
```

- 文件尺寸、SHA-256 或地区不符时，请检查是否取错了 ZIP、改版文件或其他地区的 DAT。不要修改校验值。
- 脚本不覆盖已有 ZIP。网络不稳定时用 `--cache 新目录` 重新获取依赖。离线模式需要已缓存的依赖和镜像。
- 此入口复现锁定的版本。修改应用、资源或引导后，校验会拒绝生成未经复核的整包。开发验证可使用下面的静态库命令。

## 构建范围

- [构建脚本](../../tools/j140/build.py)固定使用[公开 v1.10.0 的转换差分及 APRS 图案源文件](https://github.com/BI1BIF/IC-705-Firmware/tree/30276c9209bda37010460f2716a631ce487dca7b)。构建时在内存中复原旧布局需要保留的区域，用户不必先安装 v1.10.0。APRS 原厂索引取自本机输入，补充图案见[逐项署名](../../tools/j140/assets/APRS-COPYRIGHT.md)。
- [编译过程](../../tools/j140/compile.sh)实际编译 Cortex-A9 主程序、模块、IF-DSP、Boot 0.1.0 ABI1 和恢复程序。主 FPGA、DV-DSP 采用上游 v0.12 配套文件，ATV 使用匹配的 FPGA 位流和 DSP 加载文件。这些组件连同字形资源由[清单](../../tools/j140/components.sha256)锁定，不执行 FPGA 布线。
- 公开构建使用 Nunito、Noto Sans SC 与 Material Design Icons 的点阵，保留 .54 的排版宽度。它与早期机主测试包同为 .54，字形和摘要不同。构建仅使用验签公钥。保留实验性手咪发射和需面板授权的 USB 调试，默认测试请关闭 VOX、自动发射和 USB 调试。
- 电脑回放覆盖 .52、.53 的两种槽位映射、原厂更新程序、Open 自动启动与长按进入 Icom。另从安装后的 B 槽回放中英文开机、主屏、蓝牙、收发和仪表菜单。未验证真机写入、射频性能、断电恢复、全部功能和全部界面。

## 可选 · 仅编译 ARM 静态库

只读源码或检查编译错误时，无需原厂 DAT 和 Docker。以下步骤单独生成 145 个 ARM 对象的归档，不会产出刷机包。已完成上文克隆时请跳过重复的克隆步骤。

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
