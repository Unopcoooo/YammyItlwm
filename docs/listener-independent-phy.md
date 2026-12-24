# C8：STA 旁独立 LISTENER PHY 的最小验证

这是默认关闭的资源生命周期候选，不是已经实现的 AirDrop / Wi-Fi 共存。

## 直接复用与适配

`ForbiddenListenerBinding.hpp` 的独立 Binding 构造移植自 [ForbiddenItlwm 固定提交的 awdlCoexListener](https://github.com/retropineaple/ForbiddenItlwm/blob/3e8d16c326018e1fad22afcddf10fc1d2949699a/itlwm/hal_iwx/ItlIwx.cpp#L15197) 的 multi 分支：仅含 LISTENER 的独立 Binding，ADD/REMOVE，其他 MAC 槽为 INVALID。保留来源文件 GPL / BSD 版权与许可说明。该项目 IWX 的固件命令、站点、队列、BA 和自动启动策略没有移植到 IWM。

IWM 固件 API46 的 PHY 布局由 capability48 单独选择：无该位为36字节，有该位为40字节UHB。本机固定9000-46固件启用了该位，应使用40字节；该名称不表示AC9560支持6 GHz。Binding CDB是另一能力，本机仍使用24字节Binding v1、LMAC0。C8初版误将PHY固定为36字节，在提交前被拒绝；C8b修正双布局，不改Binding格式。复用现有 ResourceLedger、真实命令槽 ACK、Binding 状态、线程票据、DMA 代次、局部撤回和硬件停止证明；PSF/MIF 包封计数复用已有 `ActionFrame.hpp::inspect`。新增代码仅处理 IWM 的独立 PHY 所有权、恢复和诊断。

## 实际事务

保留 STA 使用的 MAC0 / PHY0 / Binding0。只有实测开机库存已知、普通 Wi-Fi 已关联并授权、没有扫描 / TE / 独占会话、未使用的 PHY1 和 Binding1 已知时，才能申请 MAC1 / TSF B / PHY1 / Binding1。

PHY1 开机时已经存在，所以这里只修改其配置，不创建或删除它。原始完整 PHY 载荷来自真实开机命令及 ACK；不从软件 `phy.ref==0` 猜测固件空闲。引用计数、颜色、所有 Binding 资格都要同时核对。

成功事务最多六条命令：

1. 无 Binding 引用时，将 PHY1 MODIFY 到已登记的信道149 / 20 MHz。
2. ADD LISTENER MAC1 / TSF B。
3. ADD Binding1，仅包含 MAC1、指向 PHY1。
4. REMOVE Binding1。
5. REMOVE MAC1。
6. 将无 Binding 引用的 PHY1 MODIFY 回原始载荷（仅 action 从 ADD 改为 MODIFY）。

不改软件 `sc_phyctxt[1].channel`，不改 STA PHY，不建数据站点 / 队列，不发送管理或数据帧，不接 BSD 数据面，不修改 IBSS 成功路径。这里只监听，不以被动信道可接收推导允许发送。

每条命令等待后重查票据、代次、DMA、资源状态；PHY 字节布局必须匹配固件能力和原始库存；只有收到精确匹配的原生 ACK 后才能推进受保护 revision。未知完成不当作失败后释放，保留归属以供显式清理或经实际硬件停止撤销。借用 PHY 的 revision 不允许因本试验改变。

## 显式接口与验收顺序

管理员单属性 `AWDLListenerContextTrial` 增加 action5 / action6；action1..4 原语义保留。无启动、计时器、Finder 或 helper 自动调用。

- `listener-context-trial --separate`（5）：只做独立资源创建 / 撤回，不驻留；先验证 Wi-Fi 关联和网关保持、六条证据及 PHY 精确恢复。
- 同一固件代次和 DMA 中 action5 成功后，才允许 `--separate-rx`（6）：在同样资源中使用受限管理 / 组播过滤驻留5秒，随后同样撤回。无 PROMISC。AWDL 特征帧按现有签名隔离，不能仅靠 MAC mask=0 路由。
- `--cleanup`（2）：只按已拥有的票据清理，不授予新试验权限。成功可在同次开机重复；不设置单次启动次数限制。

六条是本次事务的诊断存储容量，五秒是单次观测时长，都不是硬件吞吐 / 帧数上限。

提交前拒绝将保留 STA 六字段和 `AdmissionReasons`：1控制器、2gate、4管理状态、8关联授权、16 BSS身份、32硬错误/关机/RFKILL、64扫描/TE、128 STA MAC/PHY身份、256 STA账本、512 PHY/搜索占用、1024动态配额、2048ABI/库存/独占资格、4096目标PHY使用状态、8192目标信道、16384资源保留失败。不可仅以 NotReady 推断扫描。

## 证据边界

离线测试覆盖四 / 六命令事务、多次复用、每一步不确定完成隔离、关联变化时撤回、禁止修改 STA PHY / 被 Binding 引用的 PHY、禁止更改原 PHY 其他字段、36/40字节布局及保留位精确恢复后才释放、伪成功与陈旧代次、RX 包封计数及内核模式编译。完整 Release 和 Beta 回归另行归档。

尚无 C8 固件接收或实际信道驻留证据；要以实机六条原生凭据及接收信道、PSF/MIF 阳性计数判定。观察到合法包封不等于协议语义全部有效，更不等于 Peer、ACK、双向数据或 AirDrop 共存成功。原生 Mac 的实际信道需只读核对；未匹配信道或没有流量时，零计数不能证明硬件不支持。

C8b另发布 `PhyWireBytes` 和 `UltraHbLayout`，用于直接核对运行时选择；40字节布局的信道是32位小端字段，band/width/ctrl位于下一字，其保留字节必须原样保存。
