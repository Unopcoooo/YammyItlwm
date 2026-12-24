# YammyItlwm

**让 Intel Wireless-AC 9560 在连接普通 Wi-Fi 时，也能使用 macOS 原生隔空投送。**

[下载 Beta 2 · C286](https://github.com/Unopcoooo/YammyItlwm/releases/tag/ac9560-coexistence-beta-2-c286) · [快速安装](docs/beta2.md) · [手动配置](docs/install-c286.md) · [测试与代码来源](docs/coexistence-c286.md) · [独占 Beta 1](https://github.com/Unopcoooo/YammyItlwm/tree/awdl/sequoia-ac9560-preview) · [测试与反馈](#测试与反馈)

> **当前默认分支是共存版 Beta 2（C286）。** 实机范围仅覆盖一台运行 macOS Sequoia 15.8.1（24H32）的 x86_64 电脑。请下载 Beta 2 的 YammyItlwm-AC9560-C286-Beta2.zip。Beta 1 安装工具只适用于独占版。

YammyItlwm is an experimental native AirDrop driver for Intel AC 9560 on macOS Sequoia 15.8.1 (24H32). C286 shares the radio with regular Wi-Fi. The older Beta 1 uses exclusive mode and has its own installer.

## 选择版本

| 版本 | 普通 Wi-Fi 与隔空投送 | 获取方式 |
| --- | --- | --- |
| **C286 共存开发版** | 同一张网卡分时工作，使用隔空投送时可保持普通 Wi-Fi 连接 | [预编译包与配置](docs/beta2.md) |
| [独占 Beta 1](https://github.com/Unopcoooo/YammyItlwm/tree/awdl/sequoia-ac9560-preview) | 使用 AWDL 期间会断开普通 Wi-Fi | [原版说明](https://github.com/Unopcoooo/YammyItlwm/blob/awdl/sequoia-ac9560-preview/README.md) |

AWDL 是苹果设备之间建立近距离无线连接的链路。C286 在普通 Wi-Fi 和 AWDL 之间调度同一块无线电。两者仍会争用传输时间，特别是在不同信道上工作时。

## 已经做到什么

| 功能 | 实机观察与限制 |
| --- | --- |
| 原生隔空投送 | 可从访达和系统分享面板发起，也能在 Mac 上接收。开发过程中与 iPhone、iPad 和 Mac 均有双向成功记录，覆盖同账号及不同账号场景。 |
| 接收与发现 | 后台服务跟随系统隔空投送接收设置，管理 AWDL 会话。开机首次发现有时较慢，部分会话需要恢复。 |
| Wi-Fi 共存 | 维持普通网络连接时可收发文件。切换网络、后台扫描或多个设备连续传输时仍可能出现延迟和掉速。 |
| 无线传输 | 已在符合条件的会话中观察到 VHT80 双流、A-MPDU 聚合与 Block Ack 批量确认。实际速率取决于对端时隙、链路质量和重传情况。 |
| 即时热点 | 指定蓝牙组合下，Mac 有成功唤起并连接同账号 iPhone 热点的记录。切回普通 Wi-Fi 后再连仍可能失败。 |

这些记录来自项目开发期间的实机测试。尚未在每个版本、设备和系统组合上重复验证全部功能。

## 测试机与传输速度

| 项目 | 实机配置 |
| --- | --- |
| 处理器与内存 | Intel Core i5-9300H，2.40 GHz，24 GiB |
| 无线网卡 | Intel Wireless-AC 9560，PCI 8086:A370，子系统设备 0034，IWM 固件 API 46 |
| 蓝牙 | Intel USB 8087:0AAA |
| 系统 | macOS Sequoia 15.8.1，构建 24H32，x86_64 |
| 测试对端 | 原生 Mac、主力 iPhone、iPhone 12 mini、iPad |

下表的 **Yammy 主机** 指上面这台黑苹果。单位为十进制 **MB/s**。每个方向只取已归档、确认文件数据经由 `awdl0` 的成功样本。历史最快一列覆盖 C200 至 C278 期间可核实的记录。C278 列展示同一轮连续测试，方便比较。

| 发送端 | 接收端 | 历史最快 MB/s | 版本 | C278 同轮 MB/s |
| --- | --- | ---: | :---: | ---: |
| Yammy 主机 | 原生 Mac | 2.761 | C255 | 0.838 |
| 原生 Mac | Yammy 主机 | 6.317 | C243 | 3.371 |
| Yammy 主机 | 主力 iPhone | 2.878 | C277 | 1.477 |
| 主力 iPhone | Yammy 主机 | 5.403 | C267 | 3.131 |
| Yammy 主机 | iPhone 12 mini | 2.092 | C277 | 1.883 |
| iPhone 12 mini | Yammy 主机 | 6.505 | C223 | 4.814 |
| Yammy 主机 | iPad | 0.626 | C202 | — |
| iPad | Yammy 主机 | 2.700 | C202 | — |

**如何读表**　每笔采用文件阶段的平均速度，发现设备、等待接受和连接握手另计。测试常用约 7.92 MB 的文件，设备距离、信道、可用时隙及协议会变化。已排除经 USB、普通 Wi-Fi、有线网络传输和路径不明的记录。C278 当轮未测 iPad。C286 尚无同条件全方向复测，不能将这组历史数据当作 C286 的保证速度。

## 还存在哪些问题

- **发现和邀请**　设备可能延迟出现或短暂消失。偶尔长时间等待、显示已拒绝，或需要重新发起邀请。
- **速度和收尾**　不同方向的吞吐量可能相差很大。曾出现进度条走完、接收端仍未确认完成的情况。请以接收端实际保存并能打开文件为准。
- **个人热点**　能看到手机只说明发现成功。后续蓝牙连接、加密、数据通道建立和 Wi-Fi 关联均可能失败。尚未确认所有失败都有相同原因。
- **兼容性**　驱动与接收工具依赖 macOS 私有接口。其他系统构建、其他网卡、长期睡眠唤醒，以及 Apple Watch 自动解锁、随航和 iPhone 镜像均未完成验证。

## 安装与配置

[Beta 2 快速安装与回退](docs/beta2.md) · [源码构建与手动配置](docs/install-c286.md)

已有 Lilu、IntelBluetoothFirmware 和可用的系统 Python 3 时，无需自行编译。请先备份完整 EFI。

1. 运行 `01-Prepare.command`，选择备用 EFI 的 OC 文件夹。工具生成包含驱动、加载顺序和启动参数的新副本。检查后换到备用盘并从它重启。
2. 确认普通 Wi-Fi 和蓝牙正常，再运行 `02-Receiver.pkg` 安装共存版接收服务。已装旧版或切换自 Forbidden 时请先阅读迁移说明。

## 测试与反馈

[主机回归方法](docs/coexistence-c286.md)可用于检查代码行为。实机测速时请确认文件数据经由 `awdl0`，并分开记录等待邀请和传输文件的时间。USB、普通 Wi-Fi 和有线网络可能提供其他传输路径。

提交问题时请附上提交号、系统构建、网卡及蓝牙型号、传输方向、文件大小、复现步骤和失败阶段。请隐去设备名、账户、网络名称、地址和配对信息，不要上传完整 EFI 或未经处理的日志。

## 项目来源与致谢

YammyItlwm 从 [laobamac/itlwm](https://github.com/laobamac/itlwm) 派生，延续 [OpenIntelWireless/itlwm](https://github.com/OpenIntelWireless/itlwm) 的工作。**共存方案重点参考了 [retropineaple/ForbiddenItlwm](https://github.com/retropineaple/ForbiddenItlwm)**。[监听上下文绑定](itlwm/awdl/ForbiddenListenerBinding.hpp) 的部分代码由该项目改编，具体提交及适配范围见[来源说明](docs/coexistence-c286.md)。

感谢 [Owly](https://github.com/t4t5/owly)、Broadcom 社区、[BrcmPatchRAM](https://github.com/acidanthera/BrcmPatchRAM) 和 [crazyhulk 的蓝牙适配](https://github.com/crazyhulk/BlueToolFixup-FixA2DP-BLE)。许可与原作者声明见 [LICENSE](LICENSE)、[蓝牙组件许可](bluetooth/BlueToolFixup/LICENSE) 及各源码文件。

## Credits

- [Acidanthera](https://github.com/acidanthera) for [MacKernelSDK](https://github.com/acidanthera/MacKernelSDK)
- [Apple](https://www.apple.com) for [macOS](https://www.apple.com/macos)
- [AppleIntelWiFi](https://github.com/AppleIntelWiFi) for [Black80211-Catalina](https://github.com/AppleIntelWiFi/Black80211-Catalina)
- [ErrorErrorError](https://github.com/ErrorErrorError) for UserClient bug fixes
- [Intel](https://www.intel.com) for [Wireless Adapter Firmwares](https://www.intel.com/content/www/us/en/support/articles/000005511/network-and-io/wireless.html) and [iwlwifi](https://wireless.wiki.kernel.org/en/users/drivers/iwlwifi)
- [Linux](https://www.kernel.org) for [iwlwifi](https://wireless.wiki.kernel.org/en/users/drivers/iwlwifi)
- [mercurysquad](https://github.com/mercurysquad) for [Voodoo80211](https://github.com/mercurysquad/Voodoo80211)
- [OpenBSD](https://openbsd.org) for [net80211, iwn, iwm, and iwx](https://github.com/openbsd/src)
- [pigworlds](https://github.com/OpenIntelWireless/itlwm/commits?author=pigworlds) for DVM devices support, MIRA bug fixes, and Tx aggregation for MVM Gen 1 devices
- [rpeshkov](https://github.com/rpeshkov) for [black80211](https://github.com/rpeshkov/black80211)
- [usr-sse2](https://github.com/usr-sse2) for implementing the usage of Apple RSN Supplicant and bug fixes
- [zxystd](https://github.com/zxystd) for developing [itlwm](https://github.com/OpenIntelWireless/itlwm)

## Acknowledgements

- [@penghubingzhou](https://github.com/startpenghubingzhou)
- [@Bat.bat](https://github.com/williambj1)
- [@iStarForever](https://github.com/XStar-Dev)
- [@stevezhengshiqi](https://github.com/stevezhengshiqi)
- [@DogAndPot](https://github.com/DogAndPot) for providing resources and help for system configuration
- [@Daliansky](https://github.com/Daliansky) for providing Wi-Fi cards
