# CapEDA 工业级 PCB 画板规则固化与人工审图自进化架构白皮书（v1.7.0）

> **核心目标**：将资深硬件工程师十年踩坑沉淀的画板铁律**全面代码化、门禁化、自动修复化**，并打通「人工专家修正 → 平台自动差异学习 → 规则库晋升沉淀 → 反哺 AI 画板与确定性自愈」的正向飞轮，让 AI 能代替人工快速画出**零冒烟、一次打样即成功、可直接送厂加工**的量产电路板。

---

## 一、 人工审核修正 CapEDA 画错的板子，应该上传什么到平台？

很多传统审图服务只让专家发几张微信截图或几句文字批注，**AI 根本无法从中真正学会画板**。CapEDA 制定了标准化、最小摩擦、机器可直接学习的 **「人工修正 4 件套（HumanFixPackage）」** 协议：

| 序号 | 上传内容 | 必需性 | 工程师工作量 | 平台自动用途 |
|---:|---|:---:|:---:|---|
| **1** | **修正后的设计文件（二选一）**：<br>• 路线 A：修改后的 **`.ceda`** 声明式电路代码（增补保护件/约束/升级 4 层板）<br>• 路线 B：硬件工程师在桌面 **KiCad 8/9/11** 里直接手工改好后导出的 **`fixed.kicad_pcb`**（及可选 `.kicad_sch`） | **必需** | 正常改板（0 额外负担） | 平台直接拿原始 `before` 与修正后 `after` 跑结构化几何 + 电路 Diff，自动识别每一处改了什么 |
| **2** | **结构化归因标签（`review_attribution.json` / 网页勾选）**：<br>• 领域大类（9 选 1，如 `USBC_PD` / `RF_ANTENNA` / `POWER_TREE`）<br>• 严重级别（`CRITICAL_SMOKE` / `HIGH_FUNCTIONAL` / `MEDIUM_DFM`）<br>• 一句话根因与修复要点 | **必需** | ~30 秒勾选 | 决定新规则的严重度、分类与 AI 避坑提示词文案 |
| **3** | **改前 vs 改后结构化差异快照** | **自动生成** | 0 秒（系统自动跑） | 由 `capeda learn-fix` 自动量化（如：电源线宽失败数 `3→0`、差分偏斜失败 `4→0`、过孔数 `+18`、新增实心 `In1.Cu` 铺铜、补齐双 `5.1kΩ` CC 电阻与 `USBLC6` ESD） |
| **4** | **真实样机通电验证凭证（`hw_verified: true`）** | 可选（强烈推荐） | 上传通电实测 / 5 台样机视频 | 一旦确认经过真实打样通电验证，该规则直接晋升为最高级 **`MANDATORY_GATE`**（阻断发厂红线） |

---

## 二、 平台如何吸收这些规则、沉淀积累并实现「自我进化」？

CapEDA 不依赖昂贵且易忘的 LLM 微调，而是用纯 CP 构建了 **4 级确定性知识蒸馏与自进化闭环**（毫秒级执行、零幻觉、100% 可审计）：

```
[AI 生成初版 .ceda / .kicad_pcb]
          │
          ▼
[人工资深硬件专家审图并上传 fixed.ceda / fixed.kicad_pcb]
          │
          ▼  ① 自动差异挖掘 (`capeda learn-fix` / MCP `eda_learn_human_fix`)
[对比 before vs after：自动提取 12 类电路与铜箔几何改进动作 → 结构化 LearnedRule]
          │
          ▼  ② 持久化知识库 & 4 级生命周期晋升 (`oss/rules/learned_rules.jsonl` + SQLite)
   CANDIDATE (首次捕获)
       ──(被 ≥2 次人工修正复现)──▶ VERIFIED (默认强制检查)
       ──(实测打样验证或 CRITICAL_SMOKE)──▶ MANDATORY_GATE (阻断发厂红线)
       ──(固化进确定性修复器 / 布线器)──▶ AUTO_FIXED (永不再犯同类错！)
          │
          ├───────────────────────────────┐
          ▼                               ▼
 ③ 反哺路径 A：动态 AI 避坑指南       ④ 反哺路径 B：确定性规则检查 + 1ms 自动自愈
 (`capeda pitfall-guide` /            (`capeda rule-check` + `capeda auto-fix` /
  MCP `eda_pitfall_guide`)             MCP `eda_rule_check` + `eda_auto_fix_ceda`)
 每次 AI 画板前自动注入最高频避坑清单   直接修补劣质 .ceda（2L→4L/补电源/净空/GPIO）
```

### 已沉淀的首批 6 条真实打样级人工学习规则（`oss/rules/learned_rules.jsonl`）
1. **`HLR-2026-001` [`AUTO_FIXED`, hits=4]**：Voice Puck S31 硬件工程师审图指出 90° 直角走线隐患 → 已固化进 45° 多层波前布线器，全板 `free_90deg = 0`。
2. **`HLR-2026-002` [`MANDATORY_GATE`, hits=3]**：CapHost S76 12V→5V 主降压从 3A 升级为 5A `TPS565201` + `22µF` 储能电容，防止 RK3576 + NVMe 瞬态峰值拉死掉电。
3. **`HLR-2026-003` [`MANDATORY_GATE`, hits=5]**：USB-C 绝不允许共用单颗 5.1kΩ 电阻拉 CC1+CC2（接 5A 带 E-Marker 线的 PD 充电器会 0V 死机），必须两颗独立 `5.1kΩ`（`C25905`）或 `CH224K`。
4. **`HLR-2026-004` [`MANDATORY_GATE`, hits=4]**：CNC 铝合金外壳若无 PA12 透波天窗及板级 15mm 天线净空区，Wi-Fi 6 / BLE 信号衰减超 25 dB。
5. **`HLR-2026-005` [`VERIFIED`, hits=3]**：外露 USB-C / RS-485 / CAN-FD 接口必须在 18mm 内紧贴接口放置低容值 TVS/ESD 防护管。
6. **`HLR-2026-006` [`MANDATORY_GATE`, hits=2]**：板载非密封 MEMS 麦克风严禁水洗/超声波清洗，自动触发 `NO-WASH` 免洗 SAC305 回流焊工艺红线。

---

## 三、 固化进 CapEDA 内核的 36 条工业级 PCB 画板黄金铁律（9 大领域）

所有规则均固化在 [`src/rules/catalog.cp`](../src/rules/catalog.cp) 并由 [`src/rules/ruleChecker.cp`](../src/rules/ruleChecker.cp) 实时执行：

1. **电源树与保护（`PWR-001 ~ PWR-004`）**：3.3V 必须经独立 LDO/Buck 稳压隔离、输入端 `≥10µF` 抗热插拔储能、IPC-2152 电源线宽（5V/12V `≥0.40mm`）、高电流 Buck 输出 `≥22µF` LC 滤波。
2. **启动、复位与 Strapping（`BOOT-001 ~ BOOT-004`）**：MCU/SoC `EN/RESET` 10k+电容延时、I2C 强制 `2.2k–10k` 上拉、电机驱动上电防误转 `10k` 下拉、工厂烧录口与同步 `gpio` 绑定。
3. **USB-C 与 PD 协议（`USBC-001 ~ USBC-004`）**：双独立 `5.1kΩ` CC1/CC2、低容值 `USBLC6-2SC6` ESD、连接器靠板边 `≤14mm` 齐平外壳、USB 3.2 `100nF` 交流耦合与 90Ω 差分。
4. **高速信号完整性与端接（`SI-001 ~ SI-004`）**：RS-485 / CAN-FD 必配 `120Ω` 终端电阻、RF/高速板强制 4 层叠层、差分对长度偏斜限值、可控阻抗半固化片选型（`JLC04161H-3313` / `7628`）。
5. **RF、Wi-Fi 6 与天线净空（`RF-001 ~ RF-004`）**：PCB 天线强制 `≥12–15mm` 全层禁铜净空、RF 模组靠板边放置、金属 CNC 外壳必配 PA12 天窗、RF 屏蔽地缝合过孔。
6. **去耦与精密布局（`DEC-001 ~ DEC-004`）**：去耦电容数 `≥` 芯片数、`≤5mm` 贴近芯片电源脚约束、MEMS 音频远离 Buck 电感 `≥10mm`、晶振/RTC 超短回流环路。
7. **多层板 45° 几何布线（`GEO-001 ~ GEO-004`）**：0 自由 90° 直角、0 断线飞线、铜皮距板边 `≥0.50mm`、最小过孔钻孔 `≥0.20mm`（嘉立创免费工艺区间）。
8. **EMC、ESD 与安全爬电（`EMC-001 ~ EMC-004`）**：外露接口 TVS 全覆盖、ESD 管距接口 `≤18mm`、IPC-2221B 电压爬电/电气间隙、连续无割裂 `In1.Cu` 实心参考地平面。
9. **嘉立创 DFM 与 SMT 良率（`DFM-001 ~ DFM-004`）**：100% 真实有效 LCSC `C*` 料号、MEMS 禁水洗红线、丝印防碰撞 + 3 角光学 Mark 点、阻容优先收敛至嘉立创基础库（省 ¥20/颗换料费）。

---

## 四、 命令行与 MCP 实战闭环

```bash
# 1. 查看全量 36 条内置黄金规则 + 已吸收的人工学习规则
./bin/capeda rules-list

# 2. 对任意 .ceda 或真实 KiCad .kicad_pcb 执行工业规则体检
./bin/capeda rule-check oss/examples/caphost-s76/caphost_s76_carrier.ceda
./bin/capeda rule-check temp/caphost-s76/carrier/board.kicad_pcb

# 3. 人工改完板子后，一键吸收修正经验并晋升写入知识库（支持 .ceda 或桌面 KiCad .kicad_pcb！）
./bin/capeda learn-fix before.ceda after.ceda
./bin/capeda learn-fix before.kicad_pcb fixed_by_expert.kicad_pcb

# 4. 对 AI 画出的有缺陷草稿执行 1ms 零幻觉确定性自动修复
./bin/capeda auto-fix flawed_draft.ceda healed_ready.ceda

# 5. 编译最新 AI 画板避坑指南（供 CapClaw / Claude Code / AGY 画板前自动注入）
./bin/capeda pitfall-guide
```
