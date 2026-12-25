# CapEDA 架构与性能基准测试报告（v1.6.0）

> **平台域名**：`eda.capdux.app` ｜ **运行时底座**：CP 语言 + Capdux 容器（`Dux` 编排）+ 独立 OS Worker 进程池 + 无头 KiCad 11 + 纯 Rust Sculta 3D 引擎  
> **1 号标杆作品**：`Voice Puck S31`（Ø76×39 mm CNC 6063 铝管 + PA12 透波顶盖，双 Ø68 mm 4 层圆形板：ESP32-S31-WROOM-3U + 120° 3 麦环 + 无开孔电容触摸 `VOL+/-`）  
> **2 号标杆作品**：`CapHost S76 Pocket`（84×84×28 mm R12 无风扇 0 dBA CNC 铝壳 + PA12 RF 天窗，76×76 mm 8 mm 切角 4 层 RK3576 核心板载板：双 24P USB 3.2 Type-C、CH224K 12V PD、TPS565201 5V/5A、4 通道 Mini-HDMI 2.1、M.2 2242 NVMe、Wi-Fi 6 / BT 5.4）

---

## 一、 内存占用与吞吐对比：CapEDA vs. 传统桌面 EDA/CAD

| 评测指标 | 传统桌面 KiCad + OpenCASCADE 3D | CapEDA 无头独立 Worker 池 + 纯 Rust Sculta | 提升幅度 |
| :--- | :---: | :---: | :---: |
| **3D 引擎二进制体积** | ~250–600 MB（OpenCASCADE + Qt/wxWidgets） | **3.5 MB**（`bin/sculta` LTO；`zstd -19` 仅 **1.26 MB**，零 GPU） | **缩小 70–170 倍** |
| **无头 KiCad 11 内核** | ~1.2–2.0 GB 桌面完整安装 | **47.6 MB**（`zstd -19`，剥离 GUI/OCCT/ngspice） | **缩小 25–40 倍** |
| **空闲租户驻留内存** | 400–900 MB RSS / 常驻实例 | **0 MB**（空闲超时自动回收归零） | **闲置内存省 100%** |
| **单活跃 Worker 私有内存** | 450–1,200 MB / 会话 | **~38 MB USS** / Worker（只读代码段共享） | **内存降低 >10 倍** |
| **3D 外壳建模 + 四格式导出**（`.glb`/`.step`/`.3mf`/4视图 `.png`） | 8–25 秒（OCCT 冷启动 + 虚拟帧缓冲） | **0.86 秒**（`testStage4Sculta.cp` 实测） | **提速 10–25 倍** |
| **一键发厂工程打包**（`capeda build`） | 人工/脚本串行耗时数小时 | **~4.2 秒**（真实 KiCad 11 ERC+DRC+铺铜+Gerber+SI+SHA-256） | **秒级 AI 闭环自愈** |

---

## 二、 真实 KiCad 11.0.0 权威门禁与高速 SI 实测汇总

三大标杆量产板全部通过 **真实无头 KiCad 11.0.0**（`kicad-cli sch erc`、`kicad-cli pcb drc --refill-zones --save-board`、RS-274X Gerber + Excellon 钻孔）及 **`capeda audit`** 高速差分对与 IPC-2152 电源线宽审计：

| 标杆电路板 | 焊盘数 | 45° 走线 | 过孔数 | KiCad 11 ERC | KiCad 11 DRC | 断线 / 重孔 / 直角 | In1.Cu 铺铜 | IPC-2152 电源轨 | 高速差分对 |
| :--- | :---: | :---: | :---: | :---: | :---: | :---: | :---: | :---: | :---: |
| **Voice Puck S31 — 主控板**（Ø68 mm 4 层） | 272 | 1,100 | 231 | **0 错 / 0 功能告警** | **0 错** | **0 / 0 / 0** | 实心铺满 | **6 / 6 PASS** | **2 / 2 PASS**（**100/100 放行**） |
| **Voice Puck S31 — 3 麦顶板**（Ø68 mm 4 层） | 100 | 457 | 147 | **0 错 / 0 功能告警** | **0 错** | **0 / 0 / 0** | 实心铺满 | **4 / 4 PASS** | 0 对（**100/100 放行**） |
| **CapHost S76 — RK3576 载板**（76×76 mm 切角 4 层） | 334 | 2,749 | 408 | **0 错 / 0 功能告警** | **0 错** | **0 / 0 / 0** | 实心铺满 | **7 / 7 PASS** | **10 / 12 PASS**（4/4 HDMI 2.1、PCIe `REFCLK`/`RX`/`TX_SOM`、`USB_CAM_TX`、2/2 USB2，**`96/100`**） |

---

## 三、 全仓测试套件与工程红线门禁

Linux x86_64 下运行 `cap test -m --jobs 4`（启用 `DebugAllocator` 内存泄漏检测）：

- **测试套件**：**66 / 66 全部 PASS**（Stage 0–7、P0–P3、Voice Puck S31、CapHost S76、CapSense P1 三号标杆 [2D 7/7 满分认证 + Sculta 3D]、CapDrive M1 四号标杆 [DRV8833 + TJA1051 5Mbps CAN-FD + AS5600，7/7 满分认证 + Gerber CAM + Sculta 3D]、CapChat Bridge v1、高速 SI 审计与 23 文件一键打包、AI DFM 顾问与 45° 蛇形等长调谐、原生 MCP JSON-RPC 2.0 服务 [50 大实机工具]、语义硬件 ECO 变更引擎、电源树与无风扇铝壳散热审计、嘉立创 4 层可控阻抗堆叠求解器、嘉立创 BOM/LCSC 与 SMT 换料费阶梯审计、PCB-外壳 CNC 公差与干涉校验器、统一 7 维量产硬件认证引擎、`@eda/*` 积木依赖与电压域预检器 [17 积木]、自然语言 → `.ceda` 零幻觉硬件综合引擎 [6 平台]、零冒烟上电 Bring-Up 与 5 台样机工厂 QA 清单引擎、三端软硬同步固件生成器、FCC/CE/SRRC EMC & ESD 预合规审计器、供应链 AVL Pin-to-Pin 二供替代矩阵、嘉立创 SMT 自动拼板良率引擎、零依赖矢量 PCB SVG 蓝图渲染器、发厂包 SHA-256 密码学防篡改校验器、中英双语 PCB/SMT + 铝合金 CNC 工厂发盘询价单引擎、生产级 ICT 弹簧顶针治具与 FCT 产测规划引擎、多板整机 FPC/B2B 逐脚互连审计引擎、Telcordia SR-332 & Arrhenius MTBF 可靠性预测引擎、OSHWA/RoHS/UN38.3/模组化 RF 全球合规包引擎、PDN 直流压降与上电时序审计器、SMT 钢网开孔与 SAC305 回流焊工艺卡片顾问、整机物理重量与全球拼单物流核算器、电池续航与 7×24 年度电费分析器、8 引擎一页纸总览决策书、自动化板级产测自检脚本生成器、零依赖离线交互式 HTML BOM 焊接定位助手、模拟电路物理与 SPICE 3f5 网表审计引擎、PCB 丝印/Pin-1 极性/光学 Mark 点审计器、独立 RS-274X Gerber & Excellon 钻孔 CAM 体检器、出版级开源硬件产品规格书生成器、2D PCB 有限差分热力图与过孔优化器、整机配对线束 BOM 核算器、GitHub Actions & CapGit 硬件 CI/CD 生成器、BOM 与 SMT 换料费降本优化器、RF 链路预算与室内 Wi-Fi 6 / BLE 覆盖距离测算器、CNC 激光镭雕标牌与序列号生成器、CNC/MJF/SLA 机械结构 BOM 核算器、IPC-2221B 爬电间隙与 ESD 保护管距离审计器、硬件版本发布说明生成器、四状态固件功耗与锂电容量建模器、五层整机拼单财务与盈亏平衡引擎、可编译 Linux/ESP-IDF 固件脚手架生成器、Right-to-Repair 现场维修手册生成器、12 引擎统一 0–1000 硬件量产就绪总评分器 [HRI DIAMOND]）
- **内存安全**：全仓 66 套件 **0 字节内存泄漏**（142 / 142 `.cp` 模块 Strict-RAII 零违规）
- **Strict-RAII 静态门禁**：**100% PASS**（`raw_alloc: 0`、`zig_unmanaged: 0`、`var: 0`、`anyopaque: 0`）
- **模块化文件行数规范**：**全仓 100% `.cp` 文件严格 ≤ 1,500 行**
- **Open-Core 开源脱敏门禁（`scripts/export_oss.py`）**：**0 泄漏、0 越界私有路径、0 违禁底层术语**

---

## 四、 存储体积与 `capdux.org` 防爆仓分发效率

| 资产类型 | 体积 | 分发策略 |
| :--- | :---: | :--- |
| 真实核验嘉立创 SQLite 索引 + `@eda/*` 积木包 | 索引 `zstd` 仅 **98 KB** + 轻量 `@eda/*` 薄包 | 托管于 `capdux.org`（支持 `public`/`private`/`paid`） |
| 纯 Rust Sculta 二进制（`@cap/sculta`） | **1.26 MB**（`zstd -19`） | GitHub Releases + SHA-256 验签 |
| 无头裁剪 KiCad 11（`@cap/kicad`） | **47.6 MB**（`zstd -19`） | GitHub Releases + `capdux.org` 轻量 manifest |
| 全量 `kicad-packages3D` 与生僻 LCSC 器件（5–7 GB） | **0 MB 随包打包** | 运行时按单文件（几十 KB）按需懒加载至 `~/.cap/eda-cache` |
