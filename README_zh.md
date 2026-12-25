# CapEDA (`eda.capdux.app`)

[English](README.md) | [性能基准测试](doc/BENCHMARK_zh.md) | [36 条画板铁律与自进化白皮书](doc/PCB_RULES_AND_EVOLUTION_zh.md) | [1 号 Voice Puck S31](oss/examples/voice-puck-s31/VOICE_PUCK_SPEC.md) | [2 号 CapHost S76](oss/examples/caphost-s76/CAPHOST_S76_SPEC.md) | [3 号 CapSense P1](oss/examples/capsense-p1/CAPSENSE_P1_SPEC.md) | [4 号 CapDrive M1](oss/examples/capdrive-m1/CAPDRIVE_M1_SPEC.md)

**面向 AI 与普通人的无头原生电子硬件设计平台（AI-Native Headless EDA + 纯 Rust 3D 外壳 + 付费专家审图 + 验证后拼单）**。采用 **Open-Core 双层架构**（开源引擎/DSL/积木生态 + 闭源商业云平台），基于纯血 **CP** 与 **Capdux 容器（`Dux` 调度体系）** 构建，通过**独立 OS Worker 进程池**封装剥离 GUI/OCCT 的 **KiCad 11 无头内核**与纯 Rust 超轻量 3D/STEP 引擎 **Sculta**，让普通人也能用 AI 做出可量产、通电不冒烟的硬件产品。

## 四大生产级开源标杆作品——「听·算·感·动」具身 AI 全家福（已上线 [`eda.capdux.app`](https://eda.capdux.app)）

1. **1 号作品（听）— `Voice Puck S31`**：Ø76×39 mm CNC 6063 阳极氧化铝管 + PA12 射频天窗顶盖，双 Ø68 mm 4 层圆形板（`ESP32-S31-WROOM-3U`、`ES7210`+`ES8311`+`NS4150`、120° 3 麦环、6 颗 WS2812B DOA 灯环、免开孔电容触摸 `VOL-`/`VOL+` 弹簧）。双板实测真机 KiCad 11 **`ERC = 0（0 功能告警）/ DRC = 0 / 0 断线 / 0 直角`**。
2. **2 号作品（算）— `CapHost S76 Pocket`**：84×84×28 mm R12 零风扇 0 dBA CNC 一体铝壳 + PA12 双天线天窗，76×76 mm 8 mm 切角 4 层 `RK3576` 核心板载板（双 24 脚 USB 3.2 Gen1 Type-C、`CH224K` 12V PD Sink、`TPS565201` 5V/5A 同步降压、完整 4 通道 Mini-HDMI 2.1、`M.2 2242` NVMe、`RTL8852BS` Wi-Fi 6 / BT 5.4、`HYM8563` RTC）。实测真机 KiCad 11 **`ERC = 0（0 功能告警）/ DRC = 0 / 0 断线 / 0 直角`** + **7/7 IPC-2152 电源轨 100% PASS** + **IEC 62368-1 无风扇铝壳稳态 41.7 °C PASS**。
3. **3 号作品（感）— `CapSense P1`**：68×54 mm 4 层工业环境与存在感知节点（`ESP32-S3-WROOM-1`、Bosch `BME688` VOC/温湿气压、24GHz 毫米波雷达口、`SP3485EN` RS-485/Modbus + `120 Ω` 端接 + `SM712` ESD）。实测真机 KiCad 11 **`7/7 满分认证（DFM 100/100、EMC 100/100、ERC = 0、DRC = 0、Qty100 仅 ¥24.33）`**。
4. **4 号作品（动）— `CapDrive M1`**：68×54 mm 4 层具身 AI 机器人关节执行器与 CAN-FD 节点（`ESP32-S3-WROOM-1`、`DRV8833` 双 H 桥 + 上电防误转下拉、`TJA1051T/3` 5Mbps CAN-FD + `120 Ω` 端接 + `PESD1CAN` ESD、`AS5600` 12-bit 磁编码器）。实测真机 KiCad 11 **`7/7 满分认证（DFM 100/100、EMC 100/100、ERC = 0、DRC = 0、Qty100 仅 ¥26.36、MTBF 618.3 年）`**。

## 核心亮点

- **无头超轻与 100% 故障隔离**：彻底剥离 KiCad 11 的 wxWidgets GUI、OpenCASCADE 3D 与 ngspice，运行在 **Capdux 容器**监督的独立 OS Worker 进程池中（单 Worker ~38 MB USS、闲置 0 MB、C++ 异常绝不带崩主服务，合规隔离 GPL-3.0）。
- **1.26 MB（`zstd`）纯 Rust 3D 引擎**：采用零 GPU **Sculta** 直接解析 `.kicad_pcb` 板框与接口坐标，自动生成水密整机 3D、发厂分体 CNC/MJF/SLA `.step`/`.3mf`/`.glb` 及 4 视图质检 `.png`。
- **Code-as-Circuit 防幻觉 + 45° 多层波前布线 + 高速 SI 审计**：AI 组合经核验的 `@eda/*` 硬件积木与嘉立创/乐鑫真封装，全 45° 倒角自动布线 + Clipper2 `In1.Cu` 实心铺铜，内置高速差分对偏斜（mm/ps）与 IPC-2152 电源线宽自动审计器。
- **一键发厂打包（`capeda build`）**：同步输出嘉立创 **Gerber + 钻孔 + BOM + 旋转角校准 CPL**、同步固件 **`board_pins.h`**、**`SI_AUDIT.md`** 与逐文件 SHA-256 **`MANUFACTURING_MANIFEST.json`**。

## 快速开始

```bash
# 编译原生 capeda CLI (v1.0.0)
/root/.cap/bin/cap build

# 本地环境一键体检
./bin/capeda doctor

# 一键 7 维量产硬件认证（真实 KiCad 11 + 高速 SI + 电源树 + 铝壳散热 + 嘉立创 BOM + CNC 干涉 + FCC/CE EMC + SHA-256）
./bin/capeda certify oss/examples/caphost-s76/caphost_s76_carrier.ceda temp/cert-out

# 一键发厂打包（真实 KiCad 11 ERC/DRC + Gerber/钻孔 + BOM/CPL + 高速 SI + SHA-256 清单）
./bin/capeda build oss/examples/voice-puck-s31/voice_puck_mic.ceda temp/out

# 对任意 KiCad 8/9/11 .kicad_pcb 执行高速差分对与 IPC-2152 电源轨审计
./bin/capeda audit temp/caphost-s76/carrier/board.kicad_pcb

# 输出 0-100 AI 硬件 DFM 放行评分与精确补长/自愈修复建议
./bin/capeda review temp/caphost-s76/carrier/board.kicad_pcb temp/caphost-s76/carrier/real_erc.json temp/caphost-s76/carrier/real_drc.json

# 语义级硬件 ECO 变更对比（BOM 增删改/成本差、网表、固件 GPIO 影响与板框变更）
./bin/capeda diff base.ceda head.ceda

# 电源树稳压器电流余量与无风扇铝壳稳态散热结温校核（IEC 62368-1 <= 48 °C）
./bin/capeda thermal oss/examples/caphost-s76/caphost_s76_carrier.ceda

# 嘉立创 4 层可控阻抗堆叠线宽反演（50Ω RF / 85Ω PCIe / 90Ω USB / 100Ω HDMI）
./bin/capeda stackup JLC04161H-7628

# 嘉立创 BOM/LCSC 料号合规、基础/扩展库 SMT 换料费与 5/20/100 套阶梯落地成本审计
./bin/capeda bom-audit oss/examples/caphost-s76/caphost_s76_carrier.ceda

# PCB 与 CNC/MJF 外壳机械公差、内圆角切角净空、端口 Z 轴齐平与 RF 射频天窗干涉校核
./bin/capeda fit-check oss/examples/caphost-s76/caphost_s76_carrier.ceda

# 中英文自然语言需求 -> <1ms 零幻觉综合可量产 .ceda 源码（含实时 BOM 成本与壳温预估）
./bin/capeda synth "做一个 ESP32-S3 智能语音对话盒，支持 Type-C 充电、麦克风和功放喇叭"

# <1ms 预检 @eda/* 积木依赖、供电域、双主控冲突与 4 层板层数契约
./bin/capeda check-blocks oss/examples/caphost-s76/caphost_s76_carrier.ceda

# 自动生成零冒烟上电 Bring-Up（冷态阻值 / 程控限流 / I2C 地址 / 5 台样机热浸）与工厂 QA 清单
./bin/capeda bringup oss/examples/caphost-s76/caphost_s76_carrier.ceda

# 一键导出三端软硬同步固件引脚（Linux ARM64/RK3576 .dtsi + 原生 CP Strict-RAII boardPins.cp）
./bin/capeda firmware oss/examples/caphost-s76/caphost_s76_carrier.ceda

# 执行 7 项 FCC Part 15 / CE RED / SRRC EMC 与 ESD 暗室前预合规审计
./bin/capeda emc oss/examples/caphost-s76/caphost_s76_carrier.ceda temp/caphost-s76/carrier/board.kicad_pcb

# 生成供应链 AVL Pin-to-Pin 嘉立创 LCSC 二供替代矩阵与单源缺货风险表
./bin/capeda alternates oss/examples/caphost-s76/caphost_s76_carrier.ceda

# 自动计算嘉立创 SMT 最优拼板方案（<=250x250mm、邮票孔 vs V-Cut、5mm 工艺边、Mark 点与钢网）
./bin/capeda panelize oss/examples/caphost-s76/caphost_s76_carrier.ceda 100

# 零依赖纯 CP 将任意 KiCad 8/9/11 .kicad_pcb 渲染为高清矢量 SVG 蓝图（供 PR/卡片/文档嵌入）
./bin/capeda svg temp/caphost-s76/carrier/board.kicad_pcb temp/caphost_s76_blueprint.svg

# 发厂前独立复算全部 21 份量产产物 SHA-256 摘要并核查 4 层 Gerber/钻孔防篡改
./bin/capeda verify-bundle temp/verify-bundle-cli

# 一键生成中英双语嘉立创 PCB/SMT + 深圳铝合金 CNC/PA12 射频窗工厂发盘询价单
./bin/capeda rfq oss/examples/caphost-s76/caphost_s76_carrier.ceda

# 一键生成量产 ICT 弹簧顶针测试点表、自动化 FCT 产测节拍与 CNC 治具成本规范
./bin/capeda test-plan oss/examples/caphost-s76/caphost_s76_carrier.ceda

# 跨板审计双板 FPC/B2B 逐脚连通性、XY 机械同心度、GND 屏蔽比与防反插保护
./bin/capeda harness oss/examples/voice-puck-s31/voice_puck_main.ceda oss/examples/voice-puck-s31/voice_puck_mic.ceda

# 预测 Telcordia SR-332 FIT 与 Arrhenius 25°C/40°C 7×24 小时 MTBF 寿命与 3 年质保备件预留
./bin/capeda mtbf oss/examples/caphost-s76/caphost_s76_carrier.ceda

# 生成 OSHWA 开源硬件协议、RoHS/REACH 无铅、UN38.3 锂电空运与 FCC/CE/SRRC 模组化 RF 合规包
./bin/capeda compliance oss/examples/caphost-s76/caphost_s76_carrier.ceda

# 审计 PDN 电源完整性：1oz 铜箔直流 IR-Drop 压降（≤3%）、IPC-2152 铜温升与级联上电时序
./bin/capeda pdn oss/examples/caphost-s76/caphost_s76_carrier.ceda

# 生成 SMT 钢网开孔、SAC305 无铅回流焊炉温曲线与 MEMS 禁水洗红线工艺卡片
./bin/capeda reflow oss/examples/voice-puck-s31/voice_puck_mic.ceda

# 核算 PCBA + CNC 铝壳整机物理重量、ESD 彩盒包装与全球拼单物流运费
./bin/capeda weight-ship oss/examples/caphost-s76/caphost_s76_carrier.ceda

# 核算电池续航、快充耗时与 7×24 小时全年居民电费（CapHost S76 全年仅 ¥12.20）
./bin/capeda battery oss/examples/caphost-s76/caphost_s76_carrier.ceda

# 10ms 编排 8 大真实引擎一键生成一页纸硬件投产/拼单决策总览书
./bin/capeda dossier oss/examples/caphost-s76/caphost_s76_carrier.ceda

# 一键生成 RK3576 Linux ARM64 Bash 或 ESP-IDF C99 I2C 板级产测自检脚本
./bin/capeda diag-script oss/examples/caphost-s76/caphost_s76_carrier.ceda

# 导出单文件零依赖离线交互式 HTML BOM（ibom.html，支持 LCSC 搜索、焊接打卡与实时 PCB 定位高亮）
./bin/capeda ibom oss/examples/caphost-s76/caphost_s76_carrier.ceda temp/caphost_s76_ibom.html

# 自动校核模拟电路物理（复位 RC、I2C 400kHz 上升时间、Buck LC 滤波、RS-485 120Ω）并导出 SPICE 3f5 .cir 网表
./bin/capeda spice-check oss/examples/caphost-s76/caphost_s76_carrier.ceda

# 审计 PCB 丝印位号防碰撞、Pin-1 极性标识与 3 角 SMT 光学 Mark 点就绪度
./bin/capeda silk-audit oss/examples/caphost-s76/caphost_s76_carrier.ceda

# 发厂前独立校验真实 RS-274X 4 层铜箔 Gerber、板框、gbrjob 与 Excellon 钻孔最小孔径
./bin/capeda gerber-audit temp/capsense-p1-e2e/gerbers

# 一键生成零幻觉出版级开源硬件产品规格书（Datasheet）
./bin/capeda datasheet oss/examples/capsense-p1/capsense_p1.ceda

# 求解 2D PCB 铜箔横向导热热力图并导出矢量热力 SVG 与散热过孔阵列建议
./bin/capeda thermal-map oss/examples/caphost-s76/caphost_s76_carrier.ceda temp/caphost_thermal.svg

# 自动生成整机配对接插件、AWG 线径与深圳线束厂 Qty100 采购 BOM
./bin/capeda cable-bom oss/examples/capdrive-m1/capdrive_m1.ceda

# 一键生成 7 门禁 GitHub Actions & CapGit 硬件自动化 CI/CD 流水线
./bin/capeda init-ci oss/examples/capdrive-m1/capdrive_m1.ceda

# 量化嘉立创基础/扩展库 SMT 换料费与 Qty5→Qty500 降本行动路线图
./bin/capeda cost-opt oss/examples/capdrive-m1/capdrive_m1.ceda

# 计算 Friis + 室内多墙 Wi-Fi 6 / BLE 5.4 RF 链路预算、PA12 天窗损耗与 15m 衰落余量
./bin/capeda rf-link oss/examples/caphost-s76/caphost_s76_carrier.ceda

# 一键导出 CNC 铝壳激光镭雕合规铭牌 SVG（CE/FCC/RoHS/OSHWA）与 100 套序列号 CSV
./bin/capeda labels oss/examples/caphost-s76/caphost_s76_carrier.ceda temp/caphost_label.svg

# 自动生成 CNC 铝壳、PA12 MJF、SLA 导光件、导热硅胶垫与紧固件结构 BOM（Qty5→500）
./bin/capeda mech-bom oss/examples/caphost-s76/caphost_s76_carrier.ceda

# 审计 IPC-2221B 电压爬电/电气间隙与 IEC 61000-4-2 外部接口 ESD 保护管距离
./bin/capeda esd-check oss/examples/capdrive-m1/capdrive_m1.ceda

# 一键生成出版级开源硬件版本发布说明（Release Notes，融合 BOM/MTBF/合规）
./bin/capeda release-notes oss/examples/caphost-s76/caphost_s76_carrier.ceda v1.6.0

# 建模四状态固件功耗状态机（DEEP_SLEEP/IDLE/ACTIVE/PEAK）与 72h 离线锂电容量选型
./bin/capeda power-modes oss/examples/capsense-p1/capsense_p1.ceda

# 五层整机落地成本（PCBA+CNC+线束+包装物流+备件）、众筹定价、10% 创作者分成与盈亏平衡点测算
./bin/capeda kit-finance oss/examples/caphost-s76/caphost_s76_carrier.ceda

# 生成可直接编译的 Linux ARM64（Makefile+main.c）或 ESP-IDF（CMake+app_main.c）固件脚手架
./bin/capeda fw-scaffold oss/examples/caphost-s76/caphost_s76_carrier.ceda

# 生成 Right-to-Repair 现场可维修性手册（0-10 评分、故障树与热风返修曲线）
./bin/capeda repair-guide oss/examples/caphost-s76/caphost_s76_carrier.ceda

# 编排 12 大工程验证引擎输出 0-1000 统一硬件量产就绪总评分（HRI DIAMOND）
./bin/capeda scorecard oss/examples/caphost-s76/caphost_s76_carrier.ceda

# 多板整机合并 BOM 去重采购单（省重复扩展库换料费）+ 嘉立创 6 门禁 EQ 预检 + 叠层对比 + SMT 覆盖率
./bin/capeda system-bom oss/examples/voice-puck-s31/voice_puck_main.ceda oss/examples/voice-puck-s31/voice_puck_mic.ceda
./bin/capeda jlc-preflight temp/test-jlc-preflight-m1
./bin/capeda stackup-compare oss/examples/caphost-s76/caphost_s76_carrier.ceda
./bin/capeda smt-coverage oss/examples/caphost-s76/caphost_s76_carrier.ceda

# 36 条固化工业画板铁律 + 人工审图修正吸收 + 1ms 确定性自动自愈 + 动态 AI 避坑指南（详见 doc/PCB_RULES_AND_EVOLUTION_zh.md）
./bin/capeda rules-list
./bin/capeda rule-check oss/examples/caphost-s76/caphost_s76_carrier.ceda
./bin/capeda learn-fix before.ceda fixed_by_expert.ceda
./bin/capeda auto-fix flawed_draft.ceda healed_ready.ceda
./bin/capeda pitfall-guide

# 启动原生 stdio MCP (JSON-RPC 2.0) 硬件设计工具服务（59 大实机工具，详见 doc/MCP_INTEGRATION.md）
./bin/capeda mcp

# 全仓 4 重质量门禁（160 个 .cp 文件 Strict-RAII / ≤1500 行 / OSS 脱敏 / Web JS）与 59 工具 MCP E2E
python3 scripts/check_gates.py
python3 scripts/mcp_e2e_smoke.py
```
