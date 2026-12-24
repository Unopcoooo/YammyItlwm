# YammyItlwm Beta 2 · C286 快速安装

[下载 Beta 2 ZIP](https://github.com/Unopcoooo/YammyItlwm/releases/download/ac9560-coexistence-beta-2-c286/YammyItlwm-AC9560-C286-Beta2.zip) · [发布记录和校验值](https://github.com/Unopcoooo/YammyItlwm/releases/tag/ac9560-coexistence-beta-2-c286) · [独占 Beta 1](https://github.com/Unopcoooo/YammyItlwm/releases/tag/ac9560-awdl-beta-1-r26)

仅面向 Intel AC 9560、Intel USB 蓝牙 8087:0AAA、macOS Sequoia 15.8.1 **24H32** 和 x86_64 OpenCore。实测基础依赖为 Lilu 1.7.2 和 IntelBluetoothFirmware 2.4.0，两者需事先安装并启用。系统需可运行 `/usr/bin/python3`，必要时先安装 Apple 命令行工具。不需要自行编译驱动。

这是实验性、未公证的安装包。先核对发布页 SHA-256，不要关闭系统安全保护。若系统阻止运行或缺少依赖，请先暂停安装，参阅[手动配置及构建](https://github.com/Unopcoooo/YammyItlwm/blob/ac9560-coexistence-beta-2-c286/docs/install-c286.md)。

## 1　生成备用引导配置

1. 备份可启动的完整 EFI。用副本准备一个能独立启动的备用引导盘，保留原盘不动。关闭隔空投送。升级独占版时先按下文停用旧服务。
2. 解压后打开 **01-Prepare.command**，在选择框选中备用盘的 **EFI/OC** 文件夹。工具只读取原目录，在用户主目录下生成私有的 `Yammy-C286-…/OC` 副本并在访达定位它。副本含本机引导信息，请勿上传。
3. 比较生成的 config.plist，用匹配版本的 ocvalidate 检查。确认无误后，用生成的整个 OC 文件夹替换**备用盘**的 EFI/OC，避免合并文件或重新快照启用冲突条目。从备用盘重启。

自动配置仅供单系统使用。多系统、Vault、特殊驱动命名、非标准启动参数或已有自定义蓝牙补丁的机器请手动配置。工具不挂载 EFI，也不会自动重启或替换当前启动盘。它保留其他配置，替换同名的三个目标驱动，停用目标系统中冲突的标准条目，并重新配置 AWDL 和相关蓝牙参数。它不会修改固件中已经持久化的启动参数，启动后请核对实际是否生效。

## 2　安装接收服务

确认普通 Wi-Fi 与蓝牙正常，再打开 **02-Receiver.pkg**，安装到当前运行的系统。安装器核对 24H32 和 C286 驱动 UUID，安装并启动 `org.unopco.awdl-system-receive`。旧版接收服务如已安装，会被停用并保留文件。安装完成后打开访达的隔空投送，开启接收，分别发送和接收一个小文件。通常无需第二次重启。

- **已有 C286 服务**　安装器拒绝覆盖同名文件。若已在这台机器上使用过匹配的 C286，先检查下方 UUID 和服务状态。原服务只是被停用且文件齐全时可直接恢复原服务，跳过 pkg。要换用本包服务，请停用后将原目录和 plist 移到备份位置。
- **从独占 Beta 迁移**　旧版服务与共存版不兼容。仅在装过旧版时，先执行 `sudo launchctl disable system/org.unopco.awdl-receive-switch`，再重启进入共存版。保留旧文件以便回退。
- **从 Forbidden 迁移**　不要同时加载两个 Wi-Fi 驱动。已用同版 BTLEAdvFixup 的用户仍应检查 B01、启动参数和接收服务，避免混用不同项目的参数。

## 核对和恢复

```sh
sw_vers -buildVersion
/usr/bin/kmutil showloaded --list-only | grep -Ei 'AirportItlwm|ForbiddenItlwm|IntelBTPatcher|BlueToolFixup|BTLEAdvFixup'
sudo launchctl print system/org.unopco.awdl-system-receive
```

本包 AirportItlwm UUID 为 `14D13CDD-6695-36A8-B804-51B6CAF61D96`。若没有该驱动，或仍加载 ForbiddenItlwm、IntelBTPatcher，请先排查引导配置。仅在已有匹配服务、确认尚未运行时，可恢复原服务。

```sh
sudo launchctl enable system/org.unopco.awdl-system-receive
sudo launchctl bootstrap system /Library/LaunchDaemons/org.unopco.awdl-system-receive.plist
```

**回退**　若无法启动，直接从未改动的原 EFI 引导。可操作系统时先关闭隔空投送，停用本包服务，再切回原 EFI。恢复原版所用的驱动、参数和服务状态。原先使用 Forbidden 时保持两项 Yammy 服务停用。

```sh
sudo launchctl disable system/org.unopco.awdl-system-receive
sudo launchctl bootout system/org.unopco.awdl-system-receive
```

以上命令保留服务文件。要移除本包服务，可在停用后将以下两项移到备份位置。

- `/Library/PrivilegedHelperTools/org.unopco.awdl-system-receive`
- `/Library/LaunchDaemons/org.unopco.awdl-system-receive.plist`

## 包内容与已知限制

- 两个 Yammy 构建为 AirportItlwm C286 和 BlueToolFixup B01（外层目录名 BlueToolB01.kext）。另附 [ForbiddenItlwm v0.8.0-alpha.2](https://github.com/retropineaple/ForbiddenItlwm/releases/tag/v0.8.0-alpha.2) 的官方 BTLEAdvFixup 0.9.15 Sequoia，采用 GPL-3.0-only，源码、构建脚本和许可在包内 Source 目录。其余许可见 Licenses 及[对应版本源码](https://github.com/Unopcoooo/YammyItlwm/tree/ac9560-coexistence-beta-2-c286)。
- AirDrop 已有双向成功记录，仍可能发现慢、等待、掉速或收尾超时。即时热点重连不稳定。尚未验证手表解锁。
- 已核对历史实机驱动哈希和服务驱动标识，验证配置生成、包内容与离线测试。新安装器未完成独立机器从安装到重启的端到端实测。
