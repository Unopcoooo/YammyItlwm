# C10：复用原生IWM的无帧发送队列启停

基于已实测C9b站点生命周期，管理员action8（--queue）增加队列2的实际启用和停用。默认关闭，须同代次/DMA内先通过action5。成功仅验证无帧生命周期；没有TX_CMD、数据缓冲映射、BSD接入或自动AirDrop会话。

复用原生tx.cpp::iwm_enable_txq的寄存器、调度窗口和固件配置；采用原生monitor参数STA2/queue2、BE FIFO1、SSN0、TID8、非聚合，静态断言FRAME_LIMIT64/MAX_TID_COUNT8。不重写硬件配置。站点构造沿用C9从IWM monitor及ForbiddenItlwm 3e8d16c3 awdlCoexTxSetup适配的代码，C10显式映射queue2位。停用借鉴现有IbssPeerRuntime::disableQueue的显式站点构造，不调用写死STA0的通用iwm_disable_txq。

撤回顺序复用Forbidden及现有IWM，创建顺序以IWM原生为准：PHY/MAC/Binding→队列启用→站点（声明队列映射）→队列停用→站点删除→Binding/MAC撤回→PHY恢复。成功十条命令是诊断容量，不是帧数或会话次数限制。

C9的QueueWriter仍拒绝其他访问者。只有当前线程持有MAC票据、MAC/Binding真实存在、站点已知缺席、队列2全槽空闲、预期完整SCD命令与固定原生参数一致时，才允许所有者进入native helper。进入第一个写入前即把队列置为Unknown；作用域退出不释放主机保留。借用不会清掉其他代次的新保留，普通STA/AUX队列不走该所有者通道。

SCD命令不套Binding status0或ADD_STA SUCCESS1。严格关联命令槽、唯一回复、ID、flags、原生返回值和代次/DMA；按原生同步完成校验空ACK，或if_iwmreg.h::iwm_scd_txq_cfg_rsp定义的token/STA/TID/queue四字节回显。非零非匹配回显、重复、错误或陈旧回复均拒绝。具体本机回复形状仍需实机留证，不能把结构定义当作已观测结果。

启用已写硬件而完成不明时，不自动尝试撤回或释放；保持站点/队列与上下文归属到实际硬件停止证明。只有停用明确完成、所有环槽仍空闲，才允许删除站点并释放CPU保留。NIC获取失败且尚未写入可判未提交并局部退回。不得以Wi-Fi联网替代DMA安全。

八组资源测试覆盖所有者/非所有者写入、真实native adapter门禁、启停状态转换、未知状态禁止释放、命令回显/空完成/错扩展、错回显/重复拒绝及旧代次保护。原生代码对照仅允许明确钩子与所有者参数；旧IBSS独占成功路径保留。

C10尚待实机验证。下一次启动先确认空闲资格、action5，再action8；不需要手机、原生Mac或发送文件。通过无帧队列生命周期后再接原有管理帧编码、调度和完成/取消路径。

## C10b顺序修正

C10实机在ADD_STA（tfd_queue_msk=4）阶段返回ENXIO，代次/DMA发生变化，尚未提交SCD启用；设备自动恢复。C9b零队列掩码曾两轮成功。源码直接证据：power.cpp::iwm_add_aux_sta和mac80211.cpp的monitor初始化先调用iwm_enable_txq，再ADD_STA声明该队列；Forbidden IWX的站点在前不能照搬到IWM。这是明确的驱动顺序差异，与故障位置一致，但没有完整固件断言快照，不能称为已确认唯一复位原因或固件不支持共存。

C10b保持已知缺席的站点2主机保留，允许在MAC/Binding已建、站点尚未创建时配置其队列；仅限同票据、线程和完整原生命令匹配，不允许未知站点状态借用。启用成功后才ADD_STA带映射；退役仍先明确停用队列，再删站点。action7的零队列站点路径不变。action8开头复用已有awdlIbssPassiveTraceStart，避免故障表因生命周期记录未开启而缺失；不新增硬件读取。当前不再试验旧C10，C10b需重启验收。
