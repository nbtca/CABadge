# CABadge · 计协电子吧唧

基于 ESP32-S3 的开源圆屏电子徽章：戴在身上，随时切换动态壁纸、社团名片和小应用。

<a href="LICENSE"><img src="docs/images/badge-license.svg" alt="MIT 许可证" /></a>
<a href="https://github.com/nbtca/CABadge/actions/workflows/repository.yml"><img src="docs/images/badge-ci.svg" alt="查看 GitHub 运行检查的实时状态" /></a>
<a href="https://github.com/nbtca/CABadge/releases/latest"><img src="docs/images/badge-release.svg" alt="最新正式 Release v1.2.0" /></a>

<p align="center">
  <img src="docs/images/poster-wordmark.webp" width="900" alt="蓝色 Badge 字标与圆屏电子吧唧横幅" />
  <br />
  <sub>宣传图 · Badge 字标</sub>
</p>

<table align="center">
  <tr>
    <td align="center"><a href="docs/images/cabadge-front.webp"><img src="docs/images/cabadge-front.webp" width="280" alt="手持电子吧唧正面，圆屏显示蓝色计协图案" /></a><br /><sub>实物照片 · 亮屏正面</sub></td>
    <td align="center"><a href="docs/images/cabadge-button.webp"><img src="docs/images/cabadge-button.webp" width="200" alt="电子吧唧斜侧实物，展示白色外壳、蓝色边框和侧键" /></a><br /><sub>实物照片 · 侧边按键</sub></td>
    <td align="center"><a href="docs/images/cabadge-profile.webp"><img src="docs/images/cabadge-profile.webp" width="200" alt="电子吧唧侧面实物，展示白色外壳轮廓" /></a><br /><sub>实物照片 · 侧面轮廓</sub></td>
  </tr>
</table>

点击实物照片可查看大图；照片不代表每个硬件修订均已验收，设计版本与验证状态见[下方版本表](#版本与资料对应)。

CABadge is an open-source, round-screen electronic badge built on ESP32-S3.\
It displays still or animated wallpapers, a club card, and touch-controlled mini apps.\
The repository includes firmware, PCB projects, printable enclosure files, and desktop tools.\
See the [build guide](docs/BUILD.md) and [installation guide](docs/REPRODUCE.md).

[固件下载](https://github.com/nbtca/CABadge/releases/tag/v1.2.0) · [PCB 工程](hardware/pcb/current/README.md) · [外壳文件](hardware/enclosure/releases/V11_V2_1_20261020/README.md) · [使用与复刻](docs/REPRODUCE.md)

## 项目状态

> [!IMPORTANT]
> **BOM 仍为 DRAFT；V2.1 暂无配套制造 ZIP；实板验证进行中。** V2.1 制造资料需从实际选用的工程导出，不能用 V1 冻结制造包代替。进度见[首板测试记录](docs/hardware/首板测试记录.md)和[实板复测跟踪（Issue #10）](https://github.com/nbtca/CABadge/issues/10)。

## 重要提醒

> [!WARNING]
> **自行编译请使用 `main`。** `v1.3.0-rc.1` 标签自动生成的 `Source code (zip)` 是旧源码快照，与该 Release 的 7.9.23 固件附件不对应。[下载说明](docs/REPRODUCE.md#1-下载固件与配套硬件)列出了各文件的用途。

<p align="center">
  <img src="docs/images/poster-slogan.webp" width="780" alt="电子吧唧标语海报，彩色丝带环绕徽章，写着小而有趣、大有可玩" />
  <br />
  <sub>宣传图 · 小而有趣，大有可玩</sub>
</p>

## 我刚拿到一块徽章

1. **安装固件**：已经能正常开机就不用重刷。需要安装或升级时，先核对板卡和固件版本，再按[烧录步骤](docs/REPRODUCE.md#5-烧录所选版本固件)操作。电脑端可打开 [NBTCA Badge TOOL](firmware-v7/run.cmd)（Windows 启动脚本；macOS / Linux 见[工作台与发布](docs/BUILD.md#工作台与发布)）。
2. **上传壁纸**：在工作台用 USB 上传，或在吧唧上打开「连接 → 手机管理」，按[无线与壁纸管理](firmware-v7/usb_screen/README.md#使用)用手机上传并应用。
3. **切换应用**：用触屏从主页打开应用抽屉，点选想用的功能。各应用见[应用说明](firmware-v7/APPS.md)。

## 可以做什么

- **壁纸与名片**：浏览、切换静态壁纸、EAF 动态壁纸和协会名片。
- **内容管理**：用 USB 或本地 HTTP 上传壁纸；支持 Wi-Fi、BLE 连接管理，并提供原生 NBTCA Badge TOOL。
- **日常交互**：调亮度、用姿态或动作唤醒、按需显示 FPS。
- **小应用**：Grok 表情、MC 二维地图、奶蛙矿工、重力小球；测试版还有 FluidBox、TimeTiles 和 BLE 心率。见[应用说明](firmware-v7/APPS.md)。

GIF 和视频需先在电脑端转为 EAF，设备不会直接播放原文件。其他限制见[已知限制](docs/KNOWN_ISSUES.md)。

<p align="center">
  <img src="docs/images/poster-dynamic-card.webp" width="700" alt="动态名片主题海报，圆屏电子吧唧置于蓝色 Badge 字样之间" />
  <br />
  <sub>宣传图 · 随身动态名片</sub>
</p>

## 快速入口

| 你想做什么 | 从这里开始 |
| --- | --- |
| 已有设备，安装或使用固件 | [正式固件](https://github.com/nbtca/CABadge/releases/tag/v1.2.0)、[测试固件](https://github.com/nbtca/CABadge/releases/tag/v1.3.0-rc.1)、[安装步骤](docs/REPRODUCE.md#5-烧录所选版本固件)、[无线与壁纸管理](firmware-v7/usb_screen/README.md) |
| 自己制作一块 CABadge | [V2.1 PCB](hardware/pcb/current/README.md)、[BOM 与采购资料](hardware/bom/README.md)、[V11 外壳与装配](hardware/enclosure/releases/V11_V2_1_20261020/README.md)、[完整复刻流程](docs/REPRODUCE.md) |
| 查看单个应用源码 | [应用源码目录](apps/README.md)：宝可梦、TimeTiles、Grok、MC 实时地图，各自单独保存 |
| 修改源码或参与开发 | [构建环境](docs/BUILD.md)、[开发约定](docs/DEVELOPMENT.md)、[界面架构](docs/architecture/UI_ARCHITECTURE_V7.md) |

## 版本与资料对应

固件、PCB 与外壳独立编号，请按用途选择配套文件。

| 资料 | 当前版本 | 下载或说明 |
| --- | --- | --- |
| 正式固件 | v1.2.0 / 7.9.16-eaf-transition | [正式 Release](https://github.com/nbtca/CABadge/releases/tag/v1.2.0)，工作台默认安装此版 |
| 测试固件 | v1.3.0-rc.1 / 7.9.23-timetiles-fix | [测试 Release](https://github.com/nbtca/CABadge/releases/tag/v1.3.0-rc.1) |
| 公开源码 | [7.9.23-timetiles-fix](firmware-v7/version.json) | `main` 分支；[自行编译](docs/BUILD.md) |
| 当前 PCB | V2.1 GEK100 / 星火计划 | [工程说明](hardware/pcb/current/README.md)：[嘉立创EDA原生重画版](hardware/pcb/current/easyeda/CABadge_V2_1_GEK100.epro2)（2026-10-27）与 [KiCad 原工程](hardware/pcb/current/kicad/CABadge_V2_1.kicad_pro)（2026-10-20），两者不自动同步 |
| 配套外壳 | V11 一体杯壳 + V11_Button_R2 | [打印件与装配](hardware/enclosure/releases/V11_V2_1_20261020/README.md)、[SolidWorks / STEP](https://github.com/nbtca/CABadge/releases/tag/enclosure-v11-cup-button-20261029)，仅 Cup + Button |
| 历史硬件 | V1 首板 c7c59dff，仅 KiCad | [V1 归档](hardware/pcb/archive/V1_c7c59dff/README.md)；冻结制造包属于此版 |

## 硬件概览

| 部分 | 设计规格 |
| --- | --- |
| 主控与存储 | ESP32-S3R8，8 MB Octal PSRAM；W25Q128JVSIQ，16 MB Flash |
| 显示与输入 | 360 × 360 圆形 ST77916 屏幕、触摸输入、SC7A20 运动传感器 |
| 电源与充电 | SGM62117 升降压至 3.3 V；TP4056-MS 及外围供电分配、充电使能电路 |
| PCB | 直径 50 mm、四层板、名义板厚 1.6 mm |
| 电池 | 装配参考为 450 mAh、42 × 30 × 4 mm，这是电池尺寸，不是整机尺寸；厂家型号、保护参数和允许充电电流待补充（TODO）。见[BOM 装配说明](hardware/bom/README.md#两版共同的装配约定) |
| 续航 | 待补充（TODO：记录不同亮度、无线与动态壁纸设置下的实测） |
| 成品尺寸 | V11 CAD 名义杯壳外径 62 mm、含屏总厚 13.2 mm；成品实测待补充（TODO）。见[外壳设计](hardware/enclosure/releases/V11_V2_1_20261020/README.md) |
| 成品重量 | 待补充（TODO：整机装配后称重） |

<p align="center">
  <img src="docs/images/poster-views.webp" width="780" alt="宣传渲染展示电子吧唧的正面、斜侧面和背面" />
  <br />
  <sub>宣传图 · 多角度外观，不代表实物测量结果</sub>
</p>

**带标注的实物照片：待补充（TODO，标出按键、USB 口和天线位置）。**

## 如何开始复刻

1. **选定版本**：从上方表格分别选择 PCB、外壳与固件。
2. **准备器件和板子**：按[BOM 说明](hardware/bom/README.md)核对采购，从所选 PCB 工程导出并检查制造文件。
3. **焊接与上电**：按[分阶段检查表](docs/hardware/焊接与分阶段上电检查_首板.md)调试；V2.1 新增电路的检查要求见[完整复刻说明](docs/REPRODUCE.md#4-分阶段焊接与首次上电)。
4. **安装固件**：按[烧录步骤](docs/REPRODUCE.md#5-烧录所选版本固件)核对版本、备份需要的数据并安装；已有同版设备可从这一步开始。
5. **验证与装配**：检查显示、触摸、壁纸及连接，再按[外壳装配说明](hardware/enclosure/releases/V11_V2_1_20261020/ASSEMBLY.md)完成组装。

BOM 保留 `DRAFT` 状态；V2.1 尚未附配套制造 ZIP，需从实际选用的工程导出。V1 冻结制造包不能用于制作 V2.1。具体器件、打样、分区及升级注意事项见[复刻与安装](docs/REPRODUCE.md)。

> [!CAUTION]
> 焊接或返修充电电路前，拔掉 USB 并断开电池；不要直接焊电芯极耳，也不要让裸露引线短接。接电池前用万用表确认焊盘极性、无短路，并按实际电芯资料核对保护和允许充电电流。分阶段上电；首次充电不要无人看管，发现异常发热或电池鼓包，立即停止使用。见[分阶段上电检查](docs/REPRODUCE.md#4-分阶段焊接与首次上电)及[电池厂商安全指引](https://www.fdk.com/product_e/lithium_e/caution/)。

## 继续开发

板端使用 ESP-IDF / PlatformIO 与 LVGL 9.4.0。构建工具支持 Windows / macOS / Linux，需要 Python 3.10+ 和 PowerShell 7。通过 `tools/bootstrap.ps1` 准备环境，工具目录可用 `CABADGE_BUILD_ROOT` 指定；板端编译以[构建说明](docs/BUILD.md)为准，改动前也可查看[开发约定](docs/DEVELOPMENT.md)。

| 目录 | 内容 |
| --- | --- |
| `firmware-v7/` | 公开固件、UI、工作台、协议与宿主检查 |
| `hardware/` | PCB 工程、V1 归档、BOM、制造包与外壳 |
| `tools/` | 环境安装、烧录、仓库检查与发布工具 |
| `docs/` | 使用、复刻、构建、架构及已知问题 |

[完整文档索引](docs/INDEX.md) · [已知问题](docs/KNOWN_ISSUES.md) · [第三方来源与许可](docs/THIRD_PARTY.md)

## 参与贡献

- 开始前读[贡献指南](CONTRIBUTING.md)。
- 在 [Issues](https://github.com/nbtca/CABadge/issues) 提报问题、分享实板记录或建议功能。涉及漏洞请按[安全说明](SECURITY.md)私下报告。
- 联系方式：待补充（TODO）。

## 致谢

感谢 **[嘉立创](https://www.jlc.com/)** 和 **[华秋](https://www.hqpcb.com/)** 提供的免费打板支持，也感谢组织成员 **[m1ngsama](https://github.com/m1ngsama)** 提供的 Pro 账号。这些支持为本项目的开发提供了极大的帮助。

## 许可

本项目原创内容采用 [MIT License](LICENSE)。第三方字体、库、模型和素材仍遵循各自许可；字体许可见 [FONT-LICENSE.txt](firmware-v7/ui/FONT-LICENSE.txt)。
