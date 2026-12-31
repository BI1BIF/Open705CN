# Open705CN

**IC-705 中英文实验固件** · [自己编译](docs/cn/BUILD.md) · [首次安装与 TF 卡](docs/cn/INSTALL.md) · [研究记录](docs/cn/RESEARCH.md) · [上游项目](https://github.com/sq6emm/open705)

| 中文 · 70 cm 调频 | English · 40 m USB |
| :---: | :---: |
| ![中文分格表、星云与频谱](docs/cn/screens/nebula.png) | ![English home screen with a warm analogue meter](docs/cn/screens/meter.png) |

Open705CN 由 **BI1BIF** 基于 **SQ6EMM** 的 [open705](https://github.com/sq6emm/open705) 开发。我们为 IC-705 的 **480 × 272** 屏幕重排了主屏、触控菜单和实体键入口，加入中英文切换、仪表组合、星云底图、APRS 小地图、模拟电视图声同收和双系统引导。

> [!WARNING]
> **Releases 不提供成品固件。** 本地可构建日版双系统升级包。单系统机器请勿使用。实验固件不保证收发性能，包括灵敏度、频率准确度、输出功率、杂散、频谱纯度和保护动作。使用前请阅读[风险说明](#风险说明)。

Experimental bilingual firmware research for the Icom IC-705. **Source only. No flashable release or warranty of RX/TX performance.** The gallery shows native firmware renders with simulated inputs.

## 自行构建日版升级包

准备原厂日版 `705J140.dat`、Git、Python 3.10+ 和本地 Docker。在 Linux 或 WSL2 中克隆本仓库的 `cn` 分支后运行以下命令。

```sh
python3 tools/j140/build.py "/path/to/705J140.dat"
```

输出在 `dist/`，内含 DAT、恢复程序、可选星云底图和校验表。仅适用于**左侧 Icom 1.40、右侧 Open705CN .52 或 .53** 的既有日版双系统。原厂文件只是构建输入。请先看[完整步骤和校验值](docs/cn/BUILD.md)及[安装限制](docs/cn/INSTALL.md)。

Local J140 dual-boot upgrade build only. Supply the original Japanese 1.40 DAT locally. Do not use on a stock-only radio.

## 选颜色，也选仪表

从 **MENU → 显示** 切换语言、主题色、主屏样式和 S 表。可选分格表或三种指针表，轻触表盘选择接收和发射时分别查看的项目。主题色用于频谱和选中项，接收、禁发和电池状态保留独立颜色。

| 显示 → 主题色 | 频谱 → 频谱底图 |
| :---: | :---: |
| ![主题色列表与五条预览色带](docs/cn/screens/theme.png) | ![底图开关、文件、亮度与读取状态](docs/cn/screens/wall.png) |
| **蓝色 · 7.074 MHz** | **琥珀黄 · 同一频点** |
| ![蓝色频谱与 FT8 频点标识](docs/cn/screens/blue.png) | ![琥珀黄色频谱与 FT8 频点标识](docs/cn/screens/amber.png) |

**使用默认星云**　下载 [SCOPE.BMP](tf-card/OPEN705/WALL/SCOPE.BMP) 原文件，按仓库 `tf-card/` 下的目录结构放到卡根目录的 `OPEN705/WALL/SCOPE.BMP`。在 **MENU → 频谱 → 第 4 页** 选择文件，打开底图并调整亮度。想保留自己的背景，可将星云另存为 `SCOPE1.BMP` 或 `SCOPE2.BMP` 再选用。支持 480 × 96、24 位无压缩 BMP。底图用于二维接收频谱，不覆盖瀑布和地图。

## 从常用操作到深度设置

**MENU** 按用途分成五页，依次是常用设置、数字通信、电键与解码、连接与系统、仪表与音效。**FUNCTION** 保留两页图标快捷键，常用收听控制放在第一页，地图、ATV 和解码工具放在第二页。

| MENU · 常用设置 | MENU · 数字通信 |
| :---: | :---: |
| ![显示、音频、收发、频谱和波段](docs/cn/screens/common.png) | ![数字语音、FT8 与 FT4、APRS、地图和上报](docs/cn/screens/digital.png) |
| **FUNCTION · 收听控制** | **FUNCTION · 地图与解码** |
| ![前置放大、衰减、滤波和频谱](docs/cn/screens/function1.png) | ![地图、收包记录、ATV 与数字解码快捷入口](docs/cn/screens/function.png) |

## 调谐与数字语音

波段页将业余频段、广播和航空入口放在一起。通带图显示滤波器宽度和边界。短波频谱上方标出常用模式区间，数字语音可从模式面板直接选择。

| 波段与传播提示 | 滤波器通带 |
| :---: | :---: |
| ![波段面板，传播提示正在等待时钟](docs/cn/screens/bands.png) | ![FM 三档带宽和半宽](docs/cn/screens/filters.png) |
| **40 m · FT8 频点** | **模式选择** |
| ![短波频谱上的数据区间与 FT8 标记](docs/cn/screens/hf.png) | ![数字语音、模拟模式、ATV 与数字解码入口](docs/cn/screens/mode.png) |
| **DMR · 呼叫信息** | **YSF · 接收回放** |
| ![DMR ID、通话组、色码和频谱](docs/cn/screens/dmr.png) | ![YSF 接收信息与频谱](docs/cn/screens/ysf.png) |

## APRS 消息与离线地图

收到位置报文时，主屏弹窗同时给出对方位置、距离、方向和备注。可以直接快捷回复，或进入台站详情。离线地图需要另备地图数据。

| 收包弹窗 · 小地图与快捷回复 | 离线地图 · 台站位置 |
| :---: | :---: |
| ![模拟 APRS 位置包、距离和方位](docs/cn/screens/aprs.png) | ![北京台架示例，台站图标和缩放控制](docs/cn/screens/map.png) |

地图数据 © [OpenStreetMap contributors](https://www.openstreetmap.org/copyright) · ODbL。示例呼号和坐标是测试输入。

## ATV 模拟电视接收

左侧留给 4∶3 画面，右侧显示频率、增益和锁定状态。可以选择图像与伴音、仅图像或仅伴音。PAL 色同步和伴音偏移的实验记录见[图声同收](docs/cn/RESEARCH.md#图声同收)。

| PAL 彩条 · 接收回放 | 图像与伴音设置 |
| :---: | :---: |
| ![PAL 彩条及侧边状态栏](docs/cn/screens/pal.png) | ![图声同收、伴音制式、微调和输出选择](docs/cn/screens/av-menu.png) |

## 双系统引导与首次安装

| Bootloader · 选择系统 | Open705CN · 启动进度 |
| :---: | :---: |
| ![左侧 Icom J1.40，右侧 Open705CN](docs/cn/screens/boot.png) | ![启动 Open705CN](docs/cn/screens/starting.png) |

**第一次安装先看[起点对照表和 TF 卡目录](docs/cn/INSTALL.md)。** 图中的日版机器已有双系统。左侧原厂 Icom 1.40 是本例的更新入口。仅有原厂系统的机器需要匹配的首装包，不能照用双系统升级文件。

## 源码与复现

- 默认分支 `cn` 起于 [open705 v0.12](https://github.com/sq6emm/open705/tree/30599e056d0e8dd3b6aeb00895af7cebaf924d87)。本次对应 **J140 beta v1.11.54**，已[选择性移植 v0.13–v0.18 的改动](docs/cn/RESEARCH.md)。`main` 保留上游代码，两套安装流程不可混用。
- [Linux / WSL 编译教程](docs/cn/BUILD.md)包含完整升级包的本地构建、离线复现及独立 ARM 静态库测试。
- 图集来自 .48 至 .54 的原生固件台架，点击可查看 480 × 272 原图。信号、报文和彩条含模拟输入，不能据此推断实机性能。
- [反馈问题](https://github.com/BI1BIF/Open705CN/issues)时请写明提交、地区、模式和复现步骤，遮挡位置、设备序列号和网络凭据。

## 风险说明

1. 自行构建或写入实验固件可能造成无法启动、配置或校准数据丢失、设备损坏。请保留原始备份与可行的恢复手段。
2. 不能依赖实验代码中的禁发、限功率、驻波或温度保护。接收实验请保持禁发。发射测试须具备相应资格、符合当地频率与功率规定，并使用合适的假负载、衰减和测量保护。
3. 请勿将本项目用于应急通信或安全关键用途。使用者自行评估并承担实验风险。软件按现状提供，担保与责任限制见 [LICENSE](LICENSE)。
4. 本项目独立维护，与 Icom 无隶属关系。中文分支的修改与维护由本项目负责，不代表上游作者或设备厂商。

## 致谢与许可

感谢 [Dawid · SQ6EMM](https://github.com/sq6emm) 和 open705 贡献者。Open705CN 的项目代码沿用 **GPL-3.0-or-later**。第三方组件、图标和数据按各自许可使用，详见 [NOTICE](NOTICE) 和[数字语音组件来源](main/modules/ownvoice/PROVENANCE.md)。
