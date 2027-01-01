# 荣耀 Play（COR-AL00 / Hi3670）Balong 765 模组驱动移植说明

本文记录本目录（vendor `drivers/hisi/modem` 的 AP 侧部分，外加 `taf/`、`oam/`、
`ims/`、`ps/`）移植到主线 7.2.5 的做法、Balong 765 固件的来源与安装位置，以及
把 modem 从"能加载"做到"开机自动跑起来且不打断 USB 控制台"的完整过程。

---

## 1. 组成与分工

| 部分 | 运行位置 | 说明 |
| --- | --- | --- |
| AP 侧驱动（本目录） | A 核 Linux | 负责加载固件、解复位 CCPU、维护 ICC/DIAG/SOCP/IPF/PSAM 通道、提供 rmnet/字符设备等 |
| Balong 765 CCPU 固件 | 模组 CCPU | 协议栈本体，由 AP 通过 TEEK（TEEOS SECBOOT）加载 |
| NV / NV 备份 | UFS GPT 分区 | `modemnvm_img` 等，驱动按分区卷名读取 |
| 日志区 | UFS GPT 分区 | `modem_om`，挂到 `/modem_log` |
| 安全区 | UFS GPT 分区 | `modem_secure`，只读挂载 |

驱动本身不再编成 `.ko`，而是作为**单一内建复合对象** `balong_765_modem` 编进
内核（`CONFIG_HISI_BALONG_MODEM=y`），开机 initcall 阶段完成初始化。

---

## 2. 固件从哪来、放到哪

### 2.1 来源

固件来自刷机包里的 vendor 分区镜像，工作目录中保存为：

```
kirin970-cor-al00/vendor/modem/modem_fw/
```

（文件时间 2019-04-30，即出厂 EMUI 9.1 的 Balong 765 固件。）

### 2.2 安装位置

复制到 initramfs 的 `/lib/firmware/modem/`（打包源目录
`rootfs/initrd-mnt/lib/firmware/modem/`），四个文件与 md5：

| 文件 | 大小 | md5 | 内容 |
| --- | --- | --- | --- |
| `sec_lphy.bin` | 3,492,160 | `631210f90cd4709fc32579e00d87bdd2` | LPHY（低层物理层）镜像 |
| `sec_xphy_mcore.bin` | 1,300,672 | `c7fd5e441a5343d90dc935c5bacf0de7` | XPHY / MCORE 镜像 |
| `sec_modem_dt.img` | 5,713,920 | `b037ef6e792e0992d660c4b5990a50e5` | 模组侧设备树（CCPU 用） |
| `sec_balong_modem.bin` | 16,408,000 | `e4010e5c09ddf1670520bc73522bb230` | Balong 765 协议栈主镜像 |

四个文件都是 SECBOOT 格式（`is_sec: 1`），驱动不会直接执行它们，而是把镜像
逐 1 MB 通过 TEEK 的 `SECBOOT_CMD_ID_COPY_DATA` 搬进 CCPU 侧内存，再由 TEEK
校验后启动。

驱动里的路径是写死的：`drv/loadm/load_image.c` 的 `modem_dir_init()` 使用
`/lib/firmware/modem/`，文件名分别为 `sec_lphy.bin`、`sec_xphy_mcore.bin`、
`sec_modem_dt.img`、`sec_balong_modem.bin`（见 dmesg
`get_file_name: loading /lib/firmware/modem/...`）。

> 固件不放 vendor 分区挂载点，也不依赖 Android 的 `/vendor`：主线里 vendor
> 分区不挂载，直接从镜像提取后按主线惯例放进 `/lib/firmware`，由 initramfs
> 一起打包，升级镜像即升级固件。

### 2.3 与固件分开的 NV

`nv.bin` 不在固件目录里，而在 GPT 分区 `modemnvm_img` 中，运行时挂到
`/mnt/modem/mnvm2:0`，驱动读取 `/mnt/modem/mnvm2:0/modem_nv/nv.bin`。
`modem_nv_delay()` 还会用 GPT 卷名等待 `modemnvm_backup`、`modemnvm_dload`、
`modemnvm_system`、`modemnvm_default` 等分区出现。分区名到 `/dev/sddNN` 的解析
由 `block/kirin_partition.c` 新增的按 GPT 卷名（`bd_meta_info->volname`）查找
完成——主线没有 Android 的 `by-name` 符号链接。

---

## 3. 驱动是怎么编进来的

- 339 个目标文件合成一个复合对象 `balong_765_modem.o`：
  - `Makefile` 里 `obj-$(CONFIG_HISI_BALONG_MODEM) += balong_765_modem.o`，
    成员列表与**逐对象编译选项**来自 `balong_mods.mk`（从 vendor 参考构建的
    kbuild `.cmd` 里抓出来的 339 项 `CFLAGS_<obj>`，这是 vendor 各子目录
    Makefile 里条件分支的结果）；
  - `balong_init.c` 按 vendor 顺序调用 45 个 init 钩子（core/arch/arch_sync/
    subsys/device/late 六档，同档按 build-in 链接顺序），替代原来散落在各文件
    里的 50 个 `module_init`/`module_exit`（已删除，38 个钩子改为外部可见）；
  - vendor 的递归对象树（`drv/ oam/ ps/ taf/ ims/` 直接 `obj-y`）已关闭，
    否则同一批目标会被链接两次。
- `Kconfig` 由 `bool` 改成 `tristate`，当前配置为 `=y`。
- 主线 API 适配均为**直接改源码**（没有 shim 头）：
  `sched_set_fifo()` 取代 `sched_setscheduler`、`kern_path()/vfs_*`、
  `proc_ops`、`kernel_read/write`、`timer_setup`、`class_create`、
  `strscpy/kstrto*`、去掉 `get_fs/set_fs` 等。
- 日志全部主线化：`ccflags-y += -D'pr_fmt(fmt)=KBUILD_MODNAME ": " fmt'`，
  模块内 57 个 `.c` 的 `printk(KERN_*)` 改为 `pr_*`，各 vendor 日志宏
  （`bsp_trace`、`nv_printf`、`dump_*`、`diag_*`、`RNIC_*` 等）改为对应
  `pr_*` 级别，模块前缀统一显示为 `balong_765_modem: `。

---

## 4. 设备树

`arch/arm64/boot/dts/hisilicon/hi3670-modem.dtsi`（数值均取自本机 `sys-fdt.dts`）：

- `reserved-memory`：`mdmlog` 50 MB @ `0xdce00000`（SOCP 日志环，nomap）；
  `mperf` 区按出厂状态保持 `disabled`。
- 根节点 `hisi_mdmlog { time = <0x3c>; }`：`socp_memalloc_probe()` 是按**节点名**
  找它的（不是 compatible），缺了会直接 `-1`。
- IPC：`ipc_balong_app`、`ipc_balong_app_s`、`ipc_v230_app`（CCPU 侧消息通道，
  缺 `ipc_v230_app` 会导致 `ipc_msg_init()` 失败）。
- SOCP、`watchdog_app`（CP dump 钩子）、`smntn_type`、`ap_sec_access` 等
  CCPU 消费节点原样保留；定时器补上 `timer21`（om_timer, request_id 8）和
  `timer22`（softtimer_nowake, request_id 3）。

板级 `hi3670-cor-al00.dts`：

- 使能 `rdr` / `rdr_ap_adapter` / `exceptiontrace` / `dfx_partition`，新增
  `hisifb`（`fpga_flag = 0`，用来关掉 bootup keypoint）；否则模组注册
  exception 时打印 `rdr node is disabled, skip blackbox`。
- 使能 `/soc/hwspinlock`（ABB 时钟投票需要 hwspinlock 9）。
- Type-C 连接器恢复 `power-role = "dual"`、`data-role = "dual"`、
  `try-power-role = "sink"`（自动模式）。

`hi3670.dtsi`：新增 `clk_ap_ppll3`（PPLL3 AP 投票）与 `clk_abb_usb_vote`
（ABB 192M AP 投票）两个时钟节点，dwc3 的 `ref` 时钟改挂到 vote 时钟上。

---

## 5. 与主线衔接时修掉的问题（按现象→根因→改法）

1. **TEEK 加载固件卡死 / 超时**
   根因：SECBOOT 的 `COPY_DATA` 要求暂存缓冲位于 32 位物理地址。
   改法：`drv/loadm/load_image.c` 用
   `__get_free_pages(GFP_KERNEL | GFP_DMA32, get_order(1MB))` 分配暂存区；
   IMM 零拷贝 skb（`include/ps/gups/acore/ImmInterface.h`）改用
   `__dev_alloc_skb(len, GFP_ATOMIC | __GFP_DMA32)`，保证 ADS/IPF 的 skb 和
   数据都在 4 GiB 以下。

2. **按分区名找不到 NV 分区**（主线没有 `/dev/block/by-name`）
   改法：`block/kirin_partition.c` 新增 `ptn_devname_by_label()`，遍历
   `block_class` 用 GPT 卷名匹配，返回真实 `/dev/sddNN`。

3. **模组驱动要用的符号没导出**：`bsp_reset_core_notify`
   （`drivers/firmware/hisilicon/hisi-load-image.c`）、
   `get_efuse_chipid_value/kce/dieid`（`drivers/nvmem/hisi_efuse.c`）、
   `memcpy_s/memset_s/...`（`lib/hisilicon/securec/`）补 `EXPORT_SYMBOL`。

4. **SIM 初始化阶段 TEE 回调链表 Oops**
   根因：`tz_spi_init()` 只在 TEE 客户端初始化时才建立回调链表，模组驱动
   在此之前注册回调会走未初始化的 list head。
   改法：`drivers/tee/hisilicon/tz_spi_notify.c` 增加
   `tz_callback_list_ensure_init()` 惰性初始化。

5. **RDR/blackbox 未启用、日志是安卓风格**
   改法：DT 节点改为 `okay`；37 个 rdr `.c` 加 per-file `pr_fmt`；`rdr_print.h`
   的 `BB_PRINT_*` 改为 `pr_info/pr_err/pr_debug`；`rdr_logmonitor_core.c` 的
   "wait partiton[...] fail. use [%d]'s" 改成
   `"rdr: partition %s not ready after %d ms, skipping"`；
   `include/linux/hisi/hisi_log.h` 不再用 `[tag]:` 覆盖 `pr_fmt`，改为
   `KBUILD_MODNAME`。

6. **内建后 SOCP 不使用 50 MB mdmlog 预留区**
   现象：`modem_socp_memalloc socp-mem: probe ... failed with error -1`、
   `socp_logbuffer_dmalloc ... size 0xa00000`。
   根因：`drv/socp/socp_ind_delay.c` 里 `#ifdef MODULE` 才默认
   `ulLogCfg = SOCP_RESERVED_TRUE`，内建走 `#else` 分支，等 cmdline 的
   `modemlog_enable=`，而我们的启动参数并不带它。
   改法：默认值改为 `SOCP_RESERVED_TRUE`（`early_param` 仍可覆盖），内建与
   模块行为一致，恢复 `base 0xdce00000 size 0x3200000` 与 mmap 接口。

7. **起 modem 后 USB 串口（ttyGS0）断开、拔插不恢复**（最花时间的一个）
   现象：`/mod.sh start` 后约 4 s，第三次 `mdrv_set_modem_state state 1` 的瞬间
   USB gadget 链路消失，内核仍活着、屏幕日志继续。
   根因：USB PHY 的参考时钟来自共享的 **ABB 192 MHz**。它的使能投票在
   SCTRL `SCBAKDATA12`（`0xfff0a000 + 0x43c`）：bit0 = AP、bit1 = LPM3，
   另有 PMU 门控 `0xfff34000 + 0xdc` bit0。开机时 `sctrl43c = 0x2`
   （只有 LPM3 持有），模组 PS 初始化掉电 RF/MSCC 时 LPM3 撤销自己的投票
   （`0x3 -> 0x1`），主线从未写过 AP 的 bit0，ABB 因此被关，USB PHY 失去参考
   时钟。PPLL3 本身有 AP 投票且锁定，所以只看 PLL 是正常的。
   改法（三块，都是按 vendor `drivers/clk/hisi/` 源码规范重写的主线驱动）：
   - `drivers/clk/hisilicon/clk-hi3670-abb.c`（`hisilicon,hi3670-abb-clk-vote`）：
     透明投票时钟，`prepare/unprepare` 在 **hwspinlock 9** 保护下读写
     `0x43c` 的 AP 位、必要时同时打开 PMU 门；引用计数交给 clk 框架。
     dwc3 的 `ref` 时钟改挂它，只要 USB 控制器持有参考时钟，AP 投票就在。
     （注意：provider 里不能用 `-EPROBE_DEFER` 等 hwspinlock——整批
     device_initcall 结束后才重试，会把 ttyGS0 推迟到 5 s 才出现；
     改为注册即成功、锁在 `prepare` 里惰性获取。）
   - `drivers/clk/hisilicon/clk-hi3670-ppll.c`（`hisilicon,ppll-ctrl`）：
     PPLL3 的 AP 投票（`PEREN0[27]`、`PEREN11[20]`），锁定状态读 PMCTRL
     `0x030 + (n<<3)` bit26。
   - `drivers/clk/hisilicon/clk-kirin-mailbox.c`：LPM3 MBX13 代理消息
     （`0xd0002 0x03` / `0xd0102 0x03`），供上述时钟与 LPM3 协商。
   验证：修复后 dmesg 里 `sctrl43c` 在 PS 初始化时仍是 `3 -> 1`（LPM3 撤票、
   AP 持仓），USB 控制台不再断开。

8. **其他日志/格式收敛**：TEE `tc_ns_log.h` 的 `tlog*` 宏从
   `(pid, comm)func:` 改为 `KBUILD_MODNAME` 前缀；`rdr_hisi_ap_cleartext.c`
   等文件的 CRLF 统一为 LF。

---

## 6. 内建后的启动时序（实测）

```
[0.31 s] balong_765_modem: modem_sysboot_wait_start in        # initcall 注册 his_modem
         balong_765_modem: reserved mdmlog buffer ... 0xdce00000
[5.39 s] balong_765_modem: modem NV storage mounted, starting modem (waited 5 s)
         modem_rfile_init / modem_nv_init / bsp_nvm_core_init: reload success
         VOS_ModuleInit → bsp_load_modem_images（TEEK 逐 1 MiB 搬 4 个 SECBOOT 镜像）
[7.11 s] balong_765_modem: send ipc to unreset ccore succeed
[8.8 s]  Balong_power ... set state 1（MODEM_READY）
         rmnet0..rmnet_tun14、psam 等设备就绪
```

- 自动启动由 `drv/loadm/loadm_phone.c` 的 `modem_auto_start`（默认 1）控制：
  `modem_sysboot_start` 线程最多等 60 s 让 `/mnt/modem/mnvm2:0`（或 `/mnvm2:0`）
  出现，然后自己调用 `modem_sysboot_start_init()`；置 `modem_sysboot_done`
  后，再写 sysfs 只会打印 `modem already started`。
  关闭方式：内核参数 `balong_765_modem.modem_auto_start=0`。
- initramfs `init` 在 `/dev/sdd` 出现后执行 `sh /mod.sh fs` 挂载
  `modem_om(/modem_log)`、`modemnvm_img(/mnt/modem/mnvm2:0)`、
  `modem_secure(ro)`——这就是"NV 可用"的信号。
- `sh /mod.sh start` 仍可手工触发（已启动会被忽略）；`/mod.sh status` 看设备
  节点与 dmesg。

---

## 7. 现状与后续

- 目前机器**卡托/SIM 缺失**，PS 能正常起来但 `AT_RcvAtMmaUsimStatusInd`
  报 `CardStatus: 0`（无卡），所以暂不接 ModemManager 做数据连接测试。
- 后续需要联网时，要在 AP 侧接上 Balong 的数据通道（vendor 走 QMI/AT 桥接，
  本目录只提供 rmnet 网卡和字符设备，尚未实现 QMI 用户态接口）。
- 可继续清理的调试项：SOCP mdmlog 的用户态 mmap 接口、RDR 的 `/data` 等待
  分支（initramfs 没有 `/data`，会打印一次 skip 日志）。
