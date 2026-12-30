# Open705CN

**IC-705 中英文实验固件 · 源码与接收研究**  
[研究笔记与离线测试](docs/cn/RESEARCH.md) · [界面源码](main/firmware/app/) · [ATV 研究](research/atv/) · [上游 SQ6EMM/open705](https://github.com/sq6emm/open705)

| 中文主屏 · 星云与频谱 | English · 暖光指针表 |
| :---: | :---: |
| ![中文主屏，紫蓝星云底图与青绿色频谱](docs/cn/screens/nebula.png) | ![English home screen with an analogue meter](docs/cn/screens/meter.png) |

Open705CN 由 **BI1BIF** 基于 **SQ6EMM** 的开源项目开发。我们在 IC-705 的 480 × 272 屏幕上重新安排频率、仪表和操作入口，同时研究数字语音、频谱刷新、模拟电视图声同收与双系统启动。

> [!WARNING]
> **实验阶段，只公开研究和代码。** 本仓库不提供完整刷机包、OTA 更新或可直接安装的 Release。**不保证接收或发射性能**，包括灵敏度、频率准确度、功率、杂散、频谱纯度和保护动作。请先阅读[风险说明](#风险说明)。

Experimental bilingual firmware research for the Icom IC-705, forked from [sq6emm/open705](https://github.com/sq6emm/open705). **Source only. No firmware downloads. No warranty or assurance of RX/TX performance.** The screenshots below include simulated signals. This is an independent project.

## 界面一览

图片来自 beta v1.11.48 至 v1.11.53 的机内界面台架，均保留 480 × 272 原始像素。点图可看原图。信号、呼号、传播提示及彩条含模拟输入，不能据此判断实机指标。

| FUNCTION · 常用功能 | 模式 · 数字语音直达 |
| :---: | :---: |
| ![图标与中英文标签组成的快捷键](docs/cn/screens/function.png) | ![模拟和数字模式选择](docs/cn/screens/mode.png) |
| **波段选择 · 传播提示** | **滤波器 · 通带示意** |
| ![按波段选择常用频率](docs/cn/screens/bands.png) | ![FM 滤波器选项与通带曲线](docs/cn/screens/filters.png) |
| **短波 · 常用模式分布** | **DMR · 通话信息与频谱** |
| ![40 米波段和 FT8 频点](docs/cn/screens/hf.png) | ![DMR ID、通话组与频谱](docs/cn/screens/dmr.png) |
| **ATV · PAL 彩条回放** | **ATV · 图像与伴音设置** |
| ![模拟电视彩条与接收侧栏](docs/cn/screens/pal.png) | ![ATV picture and sound settings](docs/cn/screens/av-menu.png) |

## 从哪里开始

- **默认分支 `cn`** 源自 [open705 v0.12](https://github.com/sq6emm/open705/tree/30599e056d0e8dd3b6aeb00895af7cebaf924d87)，首次公开整理以日版 J140 的 beta v1.11.53 为研究基线。这里的版本号用于追溯实验，不表示公开发布。
- **`main`** 保留建立 Fork 时的上游代码。两个分支的版本、模块、引导和安装方式不可混用。[上游原文](UPSTREAM.md)仅作历史参考。
- **本地复现** 可从[离线测试](docs/cn/RESEARCH.md#离线测试)开始。仓库没有配套整机镜像、签名材料或完整资源包，无法直接复刻测试机上的整包。
- 欢迎在 [Issues](https://github.com/BI1BIF/Open705CN/issues) 提交复现步骤。请写明分支与提交、机型地区、模式和频谱跨度，遮挡位置、设备序列号和网络凭据。

## 风险说明

1. 自行构建或写入实验固件可能造成无法启动、配置或校准数据丢失、设备损坏。请保留原始备份与可行的恢复手段。
2. 不能依赖实验代码中的禁发、限功率、驻波或温度保护。接收实验请保持禁发。发射测试须具备相应资格、符合当地频率与功率规定，并使用合适的假负载、衰减和测量保护。
3. 请勿将本项目用于应急通信或安全关键用途。使用者自行评估并承担实验风险。软件按现状提供，担保与责任限制见 [LICENSE](LICENSE)。
4. 本项目独立维护，与 Icom 无隶属关系。中文分支的修改与维护由本项目负责，不代表上游作者或设备厂商。

## 致谢与许可

感谢 [Dawid · SQ6EMM](https://github.com/sq6emm) 和 open705 贡献者。Open705CN 的项目代码沿用 **GPL-3.0-or-later**。第三方组件、图标和数据按各自许可使用，详见 [NOTICE](NOTICE) 和[数字语音组件来源](main/modules/ownvoice/PROVENANCE.md)。
