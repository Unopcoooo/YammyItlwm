# BlueToolFixup B01 · C286

本分支使用 B01。构建与 OpenCore 组合见 [C286 安装指南](../../docs/install-c286.md)。启用 `-btlfxadv24h32` 并检测到 `-btleadv` 时，B01 保留 sharingd 的 AirDrop 接收修正，由外部 BTLEAdvFixup 处理低功耗蓝牙命令。以下 E2CB 内容记录早期版本和代码来源，旧版哈希不适用于 B01。

## Historical E2CB source

Base: crazyhulk/BlueToolFixup-FixA2DP-BLE commit d8bd62a781d04f5593d03258f4092ec9403e7805, retaining upstream BrcmPatchRAM attribution and this directory's LICENSE. The 24H32 patterns were independently relocated and checked against the tested local x86_64 bluetoothd. No Apple system binary is distributed.

Five patches select standard advertising sets, LE5 event mask, per-set random address, extended scans, and the actual extended-create-connection input. Both file-page offsets and full original bytes must match; the Build check is deferred until bluetoothd page validation. The initial fifth-patch getter attempt failed on hardware and is not in this release. E2CB is the corrected result.

Place a pinned MacKernelSDK checkout and a compatible Lilu.kext development SDK in this directory (same dependency layout as BrcmPatchRAM), then build the BlueToolFixup target in BrcmPatchRAM.xcodeproj with Release and CODE_SIGNING_ALLOWED=NO. The tested Lilu runtime was1.7.2. Do not mix arbitrary newer binary patterns or OS Builds with this package.

Host test `test-advsets.cpp` requires a matching original/unpatched 24H32 bluetoothd input. Reading the running system file may expose already modified cached pages, so its hash is not a reliable unpatched input. No unpatched Apple binary is included. The frozen E2CB binary SHA-256 and runtime identity are in docs/awdl-beta-manifest.json at the repository root.

## C102 receiver-interest compatibility (24H32 x86_64)

The existing `-btlfxadv24h32` profile also corrects sharingd receiver-interest ownership during BLE address rotation. The receiver-only insert/remove call sites use `CBDevice.btAddressData`; all other callers retain the original four-hash byte order and Data value, including contact authentication and zero-hash Found filtering. A missing address falls back to the original hash key. No advertised BLE identity is changed. Off, logout and teardown still clear the native set.

The complete 258-byte function at universal-file offset 0x424b20 must match before one code-signing page is changed; Apple files on disk are not written. The original RBP unwind frame is preserved. `AirDropKey24H32Applied=1` reports application. Reboot is required so the kernel patch and fresh sharingd ownership set start together; do not hot-load this change into a running receiver.

The readable assembly, byte generator, executable Foundation/ABI regression harness, page guards and native unwind check are archived in `reports/shared-discovery-lifecycle-c102-20261117/native-key-candidate/` at the development project root. The whole sharingd binary is neither included nor replaced. This correction is an experimental compatibility candidate; it does not constitute hardware residence acceptance or a throughput change.
