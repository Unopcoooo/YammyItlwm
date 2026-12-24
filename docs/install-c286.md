# AC 9560 共存版 C286 安装与回退

[返回项目首页](../README.md) · [开发记录与来源](coexistence-c286.md) · [独占 Beta 1](https://github.com/Unopcoooo/YammyItlwm/tree/awdl/sequoia-ac9560-preview)

本文记录一台 Intel AC 9560、蓝牙 8087:0AAA 测试机的 OpenCore 配置。适用范围为 **macOS Sequoia 15.8.1，构建 24H32，x86_64**。需要能够自行编译驱动、维护 EFI 并从备用引导恢复。需要预编译包请看 [Beta 2 快速安装](beta2.md)。以下为手动构建路线。

## 1. 先确认环境

```sh
sw_vers
uname -m
uname -r
system_profiler SPAirPortDataType SPBluetoothDataType
```

测试机的 Darwin 版本是 24.6.0。多个 macOS 构建可共用这个版本号，仍需核对 `sw_vers -buildVersion`。蓝牙适配和系统接收工具涉及私有接口，其他构建请勿照搬。升级系统前先恢复已验证的普通驱动组合。

- 备份当前可启动的整个 EFI，另备能独立启动的介质。保留原始 `config.plist`、启动参数、驱动和现有接收服务的启用状态。
- 确认基础 Wi-Fi 和蓝牙已正常工作。远程使用时请先准备其他可用网络，切换驱动或热点可能中断连接。
- 从独占版迁移时不要使用旧版 `install-helper.py`、`bridge.py` 或冻结的 `hashes.json`。它们与独占版 UUID 绑定。下文仅用共存版的系统接收服务。
- 所有编译在普通用户下进行。命令按仓库根目录执行，使用完整 Xcode、命令行工具及 Python 3。先检查本机 `/usr/bin/python3` 可运行。

## 2. 获取源码和依赖

```sh
git clone --branch awdl/coexistence-c286 https://github.com/Unopcoooo/YammyItlwm.git
cd YammyItlwm
git clone https://github.com/acidanthera/MacKernelSDK.git MacKernelSDK
git -C MacKernelSDK checkout 3f750085caa17ec3a7880f11c11bf4f48cd6a164
ln -s ../../MacKernelSDK bluetooth/BlueToolFixup/MacKernelSDK
```

SDK 固定点沿用项目原有构建说明。构建 B01 还需在 `bluetooth/BlueToolFixup/Lilu.kext` 放置 [Lilu 1.7.2](https://github.com/acidanthera/Lilu/releases) 的开发包，检查其中有 `Contents/Resources/Headers` 和 `Contents/Resources/Library`。EFI 里使用运行版 Lilu。

本机另用 [IntelBluetoothFirmware 2.4.0](https://github.com/OpenIntelWireless/IntelBluetoothFirmware/releases) 与 [Forbidden 发布页](https://github.com/retropineaple/ForbiddenItlwm/releases/tag/v0.8.0-alpha.2) 的 `BTLEAdvFixup-0.9.15-Sequoia.zip`。只取该蓝牙组件，不要同时装入 Forbidden 的 Wi-Fi 驱动。核对下载包的 SHA-256，测试所用 ZIP 为 `5404cbca2c8575baef593d78e561dc98362ec086fd446517c4d1eccc1362065a`。

## 3. 编译和检查

逐条执行，遇到错误先停下。构建脚本只在本地生成文件，不会修改 EFI 或加载服务。

```sh
xcodebuild -project itlwm.xcodeproj -scheme AirportItlwm-Sequoia \
  -configuration Release ARCHS=x86_64 CODE_SIGNING_ALLOWED=NO \
  SYMROOT="$PWD/build/wifi" OBJROOT="$PWD/build/wifi-obj" -jobs 3 build

xcodebuild -project bluetooth/BlueToolFixup/BrcmPatchRAM.xcodeproj \
  -target BlueToolFixup -configuration Release ARCHS=x86_64 CODE_SIGNING_ALLOWED=NO \
  SYMROOT="$PWD/build/bt" OBJROOT="$PWD/build/bt-obj" build

bash tools/awdl-receive-switch/build-system-receive.sh
python3 tools/awdl-receive-switch/test-system-receive.py
```

| 产物 | 用途 |
| --- | --- |
| `build/wifi/Release/Sequoia/AirportItlwm.kext` | C286 无线驱动 |
| `build/bt/Release/BlueToolFixup.kext` | B01，复制到 EFI 时将外层目录命名为 `BlueToolB01.kext` |
| `build/system-receive/` | 三个工具、Python 服务、驱动 UUID 和 launchd 配置 |

接收服务按驱动 UUID 检查是否匹配。每次重建 Wi-Fi 驱动后也要重建并更新服务文件。不要用手填其他版本 UUID 的方式跳过检查。接收设置观察程序使用系统私有 Sharing 框架和权限，构建成功仍需实机检查能否读取设置。

## 4. 配置 OpenCore

把驱动复制到备用 EFI 的 `EFI/OC/Kexts`，在 `Kernel → Add` 中按下表顺序设置。保留本机其他必需驱动。每项使用 `PlistPath = Contents/Info.plist`，`ExecutablePath` 为 `Contents/MacOS/` 加表中可执行文件名。只让这组实验组件在目标系统生效。可将实验项的 MinKernel 和 MaxKernel 同设为 `24.6.0`，仍须手动确认 24H32。

| BundlePath | 可执行文件 | 用途 |
| --- | --- | --- |
| Lilu.kext | Lilu | 基础依赖，已有时不要重复添加 |
| IntelBluetoothFirmware.kext | IntelBluetoothFirmware | Intel 蓝牙固件 |
| BlueToolB01.kext | BlueToolFixup | 保留 24H32 的 AirDrop 接收适配 |
| BTLEAdvFixup.kext | BTLEAdvFixup | 官方 0.9.15 Sequoia 蓝牙适配 |
| AirportItlwm.kext | AirportItlwm | 此分支构建的 C286 |

**检查冲突**　目标系统只加载一个 Wi-Fi 驱动。停用原版 AirportItlwm、itlwm 和 ForbiddenItlwm 的其他条目。蓝牙侧不要同时加载 IntelBTPatcher 与 BTLEAdvFixup，也不要让原版 BlueToolFixup 与 B01 同时生效。多系统引导请保留其他系统所需的原有配置。

以下两组参数来自 C286 切换到完整 Forbidden 前的实机记录。将所需参数合并到 `NVRAM → Add → 7C436110-AB2A-4BBB-A880-FE41995C9F82 → boot-args` 的同一个字符串中，保留本机其他必要参数并去重。不要带入其他驱动的共存开关。

**Wi-Fi**

```text
-itlwm_awdl_probe -itlwm_awdl_nobootcreate -itlwm_awdl_engine itlwm_awdl_engine_channel=6 -itlwm_awdl_template_tx -itlwm_awdl_mgmt -itlwm_awdl_rxtrace
```

`itlwm_awdl_engine_channel=6` 是引擎启动配置，实际文件传输还会根据对端时隙调度。按需创建模式下，开机早期可能没有活动的 awdl0。

**蓝牙，仅对应上表组合**

```text
-btlfxa2dpcheck -btlfxadv24h32 -btleadv -btleadvlocalkeys -btleadvirklist -btleadvswirk -btleadvnodupfilter
```

B01 检测到 `-btleadv` 时把低功耗蓝牙命令交由 BTLEAdvFixup 处理，同时保留 AirDrop 接收适配。不要将这些参数用于旧 Beta 的蓝牙包。保存后用与 OpenCore 配套的 ocvalidate 检查配置，再从备用 EFI 测试。

## 5. 安装系统接收服务

先从配置好的 EFI 启动。检查普通网络可用，并确认下列第一条命令打印的 UUID 出现在第二条命令的 AirportItlwm 行。若不匹配，先排查引导选择、旧驱动或构建产物。

```sh
cat build/system-receive/driver-uuid
/usr/bin/kmutil showloaded --list-only | grep -Ei 'AirportItlwm|IntelBluetooth|BlueToolFixup|BTLEAdvFixup|IntelBTPatcher|ForbiddenItlwm'
```

旧 Beta 用户应在切换前先关闭隔空投送，记录原服务状态。仅当旧服务已经安装时执行以下命令。未运行的服务可能在 bootout 时提示找不到服务。

```sh
sudo launchctl disable system/org.unopco.awdl-receive-switch
sudo launchctl bootout system/org.unopco.awdl-receive-switch
```

下一段仅用于**首次安装**。请先审阅[启动配置](../tools/awdl-receive-switch/org.unopco.awdl-system-receive.plist)和[服务源码](../tools/awdl-receive-switch/system-receive.py)。服务由系统启动，观察程序在当前登录用户的身份下运行。已有同名服务时，先备份整个工具目录和 plist，按第 7 节停用并将旧文件移到备份位置，避免混用。

```sh
(
  set -eu
  label=org.unopco.awdl-system-receive
  dst="/Library/PrivilegedHelperTools/$label"
  plist="/Library/LaunchDaemons/$label.plist"
  cd build/system-receive
  if [ -e "$dst" ] || [ -L "$dst" ] || [ -e "$plist" ] || [ -L "$plist" ]; then
    echo "Existing helper or plist found. Back it up before proceeding."
    exit 1
  fi
  /usr/bin/kmutil showloaded --list-only | grep -i AirportItlwm | grep -Fi "$(cat driver-uuid)"
  sudo install -d -o root -g wheel -m 755 "$dst"
  sudo install -o root -g wheel -m 755 listener-context-trial native-search-probe system-mode-watch "$dst/"
  sudo install -o root -g wheel -m 644 driver-uuid system-receive.py "$dst/"
  sudo install -o root -g wheel -m 644 "$label.plist" "$plist"
  sudo launchctl enable "system/$label"
  sudo launchctl bootstrap system "$plist"
)
```

若安装部分完成，先核对已复制的文件及服务状态。不要反复覆盖同名目录。

## 6. 验收和排查

```sh
sudo launchctl print system/org.unopco.awdl-system-receive
sudo /Library/PrivilegedHelperTools/org.unopco.awdl-system-receive/listener-context-trial --system-status
ifconfig awdl0
```

1. 先确认普通网络能联网、蓝牙配件可用。打开访达的隔空投送页面，在系统中开启接收。观察服务是否持续运行、会话是否启动、两端能否看到对方。
2. 保持普通 Wi-Fi 连接，拔掉设备 USB 线，用相同文件分别测试发送和接收。记录发现、邀请、传输和保存四个阶段。检查接收文件能否打开，条件允许时核对文件散列。
3. `awdl0` 存在不等于文件由它承载。可在本机查看活动监视器、系统日志和接口流量，并用文件连接的接口记录交叉确认。不能确认路径时不要计入 AWDL 测速。
4. 测试即时热点时，分别记录开机首次连接和手动切回普通 Wi-Fi 后的再次连接。核对是否获得网络地址并能联网。菜单图标变化只代表连接有进展。

| 现象 | 优先检查 |
| --- | --- |
| 系统服务反复退出 | 检查 `driver-uuid`、实际加载驱动、工具权限、Python 和系统版本。 |
| 普通 Wi-Fi 可用但没有发现 | 核对实际启动参数、接收模式及是否混用了两代服务。系统版本不匹配时保留驱动的布局检查。 |
| 看到手机但无法连接热点 | 核对蓝牙组件是否重复加载。分别记录连接、加密、数据通道和 Wi-Fi 关联阶段。 |
| 文件传完仍显示等待 | 检查接收端是否完成保存，保留两端时间点。请勿凭进度条判断成功。 |

## 7. 回退

先关闭隔空投送，然后停用共存服务。以下命令保留文件，便于复查。

```sh
sudo launchctl disable system/org.unopco.awdl-system-receive
sudo launchctl bootout system/org.unopco.awdl-system-receive
```

从备份恢复原 EFI、启动参数和原驱动组合，重新启动。若当前引导无法启动，使用备用介质恢复。确认原驱动已加载后，再恢复原来启用的服务与对应版本文件。只有原先使用独占 Beta 且旧版文件仍完整时，才重新启用其接收服务。

**验证边界**　本次检查覆盖了两套驱动的源码构建、接收工具构建、配置文件格式及离线测试。新编译的文件没有经过一次全新安装和完整重启验收。测试机之前运行的接收脚本与仓库版在首次会话恢复判断上有差异，不能据此保证新安装表现完全相同。
