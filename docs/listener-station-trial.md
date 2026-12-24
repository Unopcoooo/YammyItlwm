# C9：LISTENER站点生命周期与队列2保留

这是默认关闭的站点实验，不是已经实现的发送队列或AirDrop共存。

## 复用来源与范围

沿用C8b已实测的STA旁独立PHY/Binding上下文。站点命令构造取自现有IWM `power.cpp::iwm_add_sta_cmd` 的monitor分支，并对照ForbiddenItlwm固定`3e8d16c326018e1fad22afcddf10fc1d2949699a`的`ItlIwx.cpp::awdlCoexTxSetup`：MONITOR_STA_ID2、GENERAL_PURPOSE、通配地址、20 MHz/SISO、禁用TID。原文件版权/许可说明保留于`ListenerStationLease.hpp`。

没有调用会修改`STA_ACTIVE`、`agg_queue_mask`、`agg_tid_disable`的普通站点创建/删除函数，没有复制IWX固件或队列API。C9将`tfd_queue_msk`保持为0，不配置队列、不发送帧；后续队列启用是另一项验收。

原生IWM按API_STA_TYPE bit30选择48字节v10或44字节v7。本机固定9000-46固件的API TLV index0为0xdd9bfffb，bit30置位，应发送48字节。两种格式均离线验证；PHY40/UHB、Binding24/v1继续保留，不与站点API混淆。

## 资格与所有权

只在已通过原有AC9560/固件启动资格的完整stop→regular ALIVE路径初始化“站点2初始缺席、队列2未被驱动使用”的主机证据。这不是查询固件，也不把任意空软件结构当作空闲。此后任何原生站点2命令、队列2或站点2队列写入都会撤销相应资格；未知格式保守拒绝后续借用。普通STA0、扫描AUX1及其队列继续使用原路径。

队列2的native enable helper在发送固件命令之前就会写寄存器；只保护`iwm_send_cmd`太迟。因此在`iwm_enable_ac_txq`、`iwm_enable_txq`和`iwm_tx`实际写入前加入小型原子作用域，覆盖整个函数，包括固件等待。它与队列2的主机保留互斥，不清除仍运行的旧writer；初始化也不能覆盖writer。非目标队列没有原子争用。

C9申请站点2/队列2的主机保留，需要同代次/DMA的MAC票据、已知初始资格、队列2的desc/cmd/scheduler存储存在，且queued/cur/read/tail及256槽m/in/commandPending均为空。此版本始终禁止保留期间启用队列2或向其提交数据，保留不等于固件队列已启用。

站点命令在真实发布边界再次要求线程作用域、票据、代次/DMA、MAC1/LISTENER/TSF B与Binding1成员关系、完整载荷/标志均匹配。站点保留尚存时，不能撤回对应Binding/MAC/PHY。退役先REMOVE_STA并证实，释放主机保留，再局部撤回上下文。

ADD_STA要求实际原生命令槽关联的唯一RX回复、4字节状态低8位SUCCESS=1；REMOVE_STA要求唯一的原生成功完成ACK；C9b兼容本机实测的四字节全零尾部及空ACK。命令返回0不构成成功证明。记录重复/错误/陈旧回复会导致未知，保留所有权；实际硬件停止与DMA撤回后才能撤销旧票据。已知站点存在且未提交删除时可以显式cleanup，不通过Wi-Fi已联网推导DMA安全。

## 显式实验

管理员单属性`AWDLListenerContextTrial`新增action7（客户端`--station`）。同一固件/DMA内先通过action5独立上下文资格，再执行7；无启动或Finder自动调用。

成功时八条命令：PHY1改149/20 → MAC1 ADD → Binding1 ADD → station2 ADD（队列掩码0）→ station2 REMOVE → Binding1 REMOVE → MAC1 REMOVE → PHY1原样恢复。八条是事务诊断容量，不是帧数、测试次数或硬件限制。成功可重复；此版本没有实际发送时隙。

诊断包含完整载荷/回复、命令队列槽、唯一回复次数、代次/DMA、每条命令前后STA六字段、站点初始证据与真实完成类别、队列2前后状态。AdmissionReasons bit32768表示站点/队列资格、DQA或队列空闲条件不满足；不得据此报告固件不支持。

顺带增加RX合法PSF/MIF包封的信道直方图，以及同一最后包封的信道/索引/源地址，复用既有ActionFrame解析。累计baseline与试验during仍分开，不用总计数猜归属。新计数为控制器内存成员，清零不构造大型内核栈临时对象。

## 离线验证与实机边界

八组ASan/UBSan、内核模式编译覆盖队列writer跨等待/初始化互斥、精确站点格式、禁用TID/零队列掩码、未知完成和重入复用、代次/DMA及旧票据拒绝。实际native adapter测试还验证MAC/Binding必须存在、异载荷/异标志/错站点拒绝、首次命令槽不能被后续命令覆盖、站点未退役禁止删除MAC。回复解析测试覆盖重复、拒绝、错槽、错ID、错误标志、截断和原生错误。旧Beta回归、六原生文件边界对照与完整Release编译另行归档。

C9实机ADD_STA已收到SUCCESS=1；REMOVE_STA实际返回12字节（含四个零尾字节），C9空ACK限定过严，保守保留了上下文。C9b只修正此回复形状，未将尾部命名为协议状态码；原生IWM power.cpp及Linux v5.4 sta.c的删除路径均采用无状态请求的同步pdu完成。C9b尚待重启验收完整撤回。C8b已有独立上下文和短时双信道接收成果，不等于C9通过；队列启用、TX、BSD交付和完整AirDrop共存均未实现或验证。首次运行无需手机或原生Mac，不应发送文件。
