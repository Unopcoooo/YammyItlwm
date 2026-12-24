# YammyItlwm C286 共存开发说明

这份源码快照用于研究同一张 Intel Wireless-AC 9560 同时维持普通 Wi-Fi 和原生 AWDL 的表现。实机覆盖 macOS Sequoia 15.8.1（24H32，x86_64）、IWM API 46 和 Intel 蓝牙 8087:0AAA。其他系统构建和网卡的行为仍需单独验证。

[安装、配置与回退](install-c286.md) · [测试机与分方向速度](../README.md#测试机与传输速度)

## 代码来源与贡献

- 基础驱动沿用 [OpenIntelWireless/itlwm](https://github.com/OpenIntelWireless/itlwm) 和 [laobamac/itlwm](https://github.com/laobamac/itlwm) 的 AirportItlwm 工作。Yammy 的 GitHub 仓库延续 laobamac/itlwm 的派生关系。
- 共存设计重点参考 [retropineaple/ForbiddenItlwm](https://github.com/retropineaple/ForbiddenItlwm)。[监听 Binding 的构造](../itlwm/awdl/ForbiddenListenerBinding.hpp) 改编自 [3e8d16c3 的 ItlIwx.cpp](https://github.com/retropineaple/ForbiddenItlwm/blob/3e8d16c326018e1fad22afcddf10fc1d2949699a/itlwm/hal_iwx/ItlIwx.cpp) 中的 awdlCoexListener。原有版权和许可声明保留在源码内。
- [监听上下文](../itlwm/awdl/ListenerContextTrial.hpp) 和 [站点建立](../itlwm/awdl/ListenerStationLease.hpp) 参考 Forbidden 的上下文与发送初始化顺序，在 IWM 上使用相应的固件命令。详见[设计记录](listener-independent-phy.md)和[队列试验](listener-queue-trial.md)。后续对照还包括 [Forbidden v0.8.0-alpha.2](https://github.com/retropineaple/ForbiddenItlwm/tree/v0.8.0-alpha.2)。
- Yammy 在 AC 9560 上维护原生发现、对端时隙调度、Block Ack 收发和系统接收辅助工具。系统私有布局的适配见 [NativeAbi.hpp](../itlwm/awdl/NativeAbi.hpp)。历史试验记录描述各自当时的版本。
- 蓝牙目录保留基于 [Acidanthera/BrcmPatchRAM](https://github.com/acidanthera/BrcmPatchRAM) 的 BlueToolFixup 修改。随此快照提供 B01 源码，分开处理 24H32 上的 AirDrop 接收适配和蓝牙低功耗命令。从源码构建时，BTLEAdvFixup 0.9.15 需要从上游单独获取。预编译包附带该组件及对应源码。
- 许可见 [LICENSE](../LICENSE) 和各文件中的原作者声明。感谢上述项目的作者、维护者和测试者。

## 验证范围

已有实机记录包含双向隔空投送，以及从 Mac 唤起并连接同账号 iPhone 热点。发现耗时和吞吐量有波动。切回普通 Wi-Fi 再连接热点有时会在蓝牙连接、加密或建立数据通道时失败。不能据此保证重连稳定，也未验证 Apple Watch 自动解锁。

测量隔空投送速度时，请单独记录发现、邀请和文件传输时间，并确认文件流量经过 awdl0。USB 和普通局域网传输应分开统计。日志公开前请去除设备标识和网络信息。

## 开发与检查

使用 Xcode、Python 3 和 MacKernelSDK。将 SDK 放在仓库根目录的 MacKernelSDK 下。以下命令分别运行主机回归和构建 Wi-Fi 驱动。蓝牙组件与辅助工具单独维护。

```sh
python3 scripts/test-coexistence-observation.py
python3 scripts/test-awdl-beta.py
xcodebuild -project itlwm.xcodeproj -scheme AirportItlwm-Sequoia -configuration Release ARCHS=x86_64 CODE_SIGNING_ALLOWED=NO
```

主机测试无法验证真实无线环境、固件行为、系统私有接口兼容性或热点重连。[Beta 2 预编译包](beta2.md) 单独发布，不含本机 EFI 或私人采样。早期 Beta 的独占模式安装步骤不适用于本版。
