# Open705CN 研究笔记

[返回首页](../../README.md) · [基线提交](https://github.com/sq6emm/open705/commit/30599e056d0e8dd3b6aeb00895af7cebaf924d87)

本次源码快照对应日版 J140 beta v1.11.54。公开部分可按[编译指南](BUILD.md)生成双系统升级 ZIP 或单独的 ARM 静态库。本文把**可以只用本仓库复跑的检查**和**配套实验机工程的历史测量**分开记录。没有用这些数字给实机灵敏度、功率、帧率或延时定标。

## .54 变更记录

2026-12-31 · 日版 J140 实验基线 · [与上游 v0.12 至 v0.18 的差异对照](https://github.com/sq6emm/open705/compare/v0.12...v0.18)

本分支选择性移植相关变化，保留自己的双系统、接收配置、频谱、数字语音和 ATV 路径。下表按来源区分，在完整配套工程中验证的内容未必可以仅用公开库重放。

| 来源 | 本次代码变化 | 核验边界 |
| --- | --- | --- |
| Open705CN | [前台像素处理](../../main/firmware/rtcore/atv_pixels.inc)与[亮度 RTL](../../research/atv/rtl/atv_luma.v)，黑白和彩色都保留图声同收和独立伴音 | ARM 回放覆盖 27 组画面、8 组并行图声。实机运动细节、持续伴音和操作响应仍需测量 |
| v0.13 | 蓝牙配对窗口 120 秒、CI-V、关机充电和 CW Ultimatic | 模型检查配对、断开与读频。充电和外设兼容性未实测 |
| v0.14 | CESSB 默认开启、默认电平 6 dB，保留已存配置。引入 WAV 相关源码 | 未开放任意 WAV 调试发射 |
| v0.15 | EEPROM 校准分组回退、缺 PA 偏置时提示并阻止发射 | 使用合成异常组回放，未对实机重新标定 |
| v0.16–v0.17 | Po 映射、可选功率表校正、AM 载波比例。接收态仍按目标功率预置，区分手咪、数字和 USB 路径 | 表校正默认关闭。未放宽保护，实际功率、起速和过冲未验 |
| v0.18 | [FreeDV RADE 带通 NEON](../../main/rade/port/rade_bpf_neon.c)和权重对齐 | 模型中与 C 参考输出逐位一致，不等于实机空口验证 |

The J140 beta v1.11.54 source snapshot includes ATV pixel processing with audio, selected upstream radio and calibration updates, and RADE optimizations. It is intended for offline research. No installable release accompanies this update.

## 代码导航

| 想了解的问题 | 代码入口 |
| --- | --- |
| 如何在 480 × 272 上同时排布中文、频率、状态和触控区 | [文字与合成](../../main/firmware/app/bi.c) · [状态](../../main/firmware/app/bi_status.inc) · [按压反馈](../../main/firmware/app/bi_touch.inc) |
| 指针表、频谱、波段和滤波器如何绘制 | [仪表](../../main/firmware/app/bi_smeter.inc) · [频谱](../../main/firmware/app/bi_scope.inc) · [波段](../../main/firmware/app/bi_band45.inc) · [通带](../../main/firmware/app/bi_pbt.inc) |
| 数字语音解码时怎样观察播放队列和频谱 | [语音模块](../../main/modules/ownvoice/) · [实时核](../../main/firmware/rtcore/owner_voice.c) · [显示](../../main/firmware/app/owner_voice.inc) |
| 如何从 ADC 样本得到图像和声音 | [ATV RTL](../../research/atv/rtl/atv_luma.v) · [625 行处理](../../main/firmware/rtcore/atv625.c) · [PAL](../../main/firmware/rtcore/atvpal.inc) · [伴音](../../main/firmware/rtcore/atvfm.inc) · [面板](../../main/firmware/app/bi_atv.inc) |
| 如何区分启动成功和实际接收就绪 | [健康确认](../../main/firmware/rtcore/bi_health.c) · [更新](../../main/firmware/rtcore/bi_ota.c) · [引导与恢复研究](../../research/boot/) |

## 离线测试

Linux 下从仓库根目录运行。前四项需要 Python 3、Bash、GNU Make、GCC 和常用 Unix 工具。最后一项还需要 Verilator 5 和支持 C++17 的编译器。无需连接设备或提供电台固件。

```sh
python3 -B tools/owner_translation_test.py
bash tools/26_light_check.sh
bash tools/owner_digi/sstv_scan.sh
make -s -C main/firmware boundary
bash research/atv/check.sh
```

| 检查 | .54 源码检查结果 | 不能由此推断 |
| --- | --- | --- |
| 中英文菜单 | 253 个名称、173 个选项值通过查表、顺序与非空检查 | 所有语言都能完整排版 |
| 背光 | 模拟活动、计时回绕、关屏与唤醒 | 环境光传感器标定 |
| SSTV | 23 种 VIS 扫描结果完成，输出在 `evidence/digi` | 弱信号下实际解码率 |
| 应用依赖 | Makefile 的 boundary 检查通过 | 整机可构建或可刷写 |
| ATV 数据通路 | 黑白和彩色各搭配 M、B/G、I、D/K。8 组各输入 273 个零输入块，检查同步标记、PCM 位、伴音电平字和输出长度，错位计数均为 0 | 零输入不验证彩色还原、伴音音质或射频接收 |

## 图声同收

亮度路径以 7.168 MS/s 采样。按每行约 52 µs 的有效区计算，约有 373 个采样点映射到 363 × 272 的图像区。样点数只是预算，实际清晰度还受通带、噪声、行定时和重采样影响。侧栏 IF48k 是找峰显示，不能用它推算视频带宽。

PAL 色副载波约 4.434 MHz。+4.5 MHz 伴音与之很近，实验中曾出现亮度锁定而无彩色的情况。比较时应固定同一组彩条、图像载频和接收增益，只改变伴音偏移。525 行路径的历史回放只覆盖单色，不能据此认定 NTSC 彩色可用。

在配套工程的 G7 对照中，黑白和彩色使用相同的 PAL D/K 亮度输入和 +6.5 MHz 伴音。每路输入 1.2 秒，均绘制 14 幅，开始送音后得到 48,000 个 48 kHz 样本。两路 PCM 逐字节相同。这个对照只检查两条路径的一致性，未测真实扬声器延时。

## 数字语音与启动

- **数字语音**　DMR、YSF、P25、D-STAR、NXDN 分别回放中英文界面，旧台架寄存器环境载入该版 ARM 代码和模块，共 1,296 帧。输入是合成 IQ 和模拟频谱。后续测试应分别记录解码开始、首个音频样本、播放缺样、频谱生成和实际显示，不能把菜单设定的帧率当成实测帧率。
- **启动**　用相同的 .52 已确认 OTA B 槽比较引导改动。长按 POWER 到菜单首帧，从 233,924,332 降至 11,709,651 条模拟 ARM 指令。常规启动到 Open 入口从 441,298,092 降至 410,062,778 条。选择 Open 后仍检查已提交的应用槽。指令数不等于开机秒数。
- **恢复**　配套 .53 实验跑过 80 项常规和 12 项终态回放。应用安装中断与恢复中断由模型注入，不覆盖刷写引导本身时断电，也不能外推到其他地区或引导布局。

## 公开源码与实验机的差别

- [日版构建](BUILD.md)包含主控、模块及引导配套源码，并校验固定的 FPGA 与 DSP 输入。引导按 `research/boot` 覆盖层编译，不可直接用上游的一体化刷机脚本替代。
- 不提供 Icom 原厂文件、成品整机 DAT、OTA 签名私钥、私有台架输入或真机录音。历史私测回放与本次公开构建验证分别记录。
- 公开构建内置[开放字体点阵](../../tools/j140/assets/)和[生成程序](../../tools/j140/atlas.py)。若单独研究[字符清单](../../tools/cn-glyphs.txt)，需要 Pillow、覆盖中文的字形文件和支持所列私用区码位的 [Material Design Icons](https://pictogrammers.com/library/mdi/) 字体。替换字体后必须复查基线、宽度和内存占用。以下只演示字形编码与校验。

```sh
python3 tools/cn_font.py "$CJK_FONT" "$ICON_FONT" > /tmp/cn-font.inc
python3 tools/pack_ink.py /tmp/cn-font.inc > /tmp/bi_ink.h
```

- APRS 保留 D-PRS 资源编号、叠字和绘制逻辑。未随源码分发电台图像或[逐项授权不同的补充图案](https://github.com/hessu/aprs-symbols/blob/f2286a9cd43eb6ba4501250b4c39fff111e3796c/COPYRIGHT.md)，构建时从固定的公开版本读取补充图案，核对摘要后在本地生成。
- 截图来自 480 × 272 固件台架。波段和滤波器为 .48。星云 FM、引导、主题、菜单、APRS、地图、语音和 ATV 等为 .54 的回放。图像不代表实测收发性能。地图数据来自 [© OpenStreetMap contributors](https://www.openstreetmap.org/copyright)，遵循 ODbL，仓库没有附带地图数据库。
