# CapEDA 架构与性能基准测试报告

> **平台域名**：`eda.capdux.app` ｜ **运行时底座**：CP 语言 + Capdux 容器（`Dux` 编排）+ 独立 OS Worker 进程池 + 纯 Rust Sculta 3D 引擎  
> **1 号标杆项目**：`esp32-s3-voice-box`（4 层板、68×54 mm、19 颗核验器件、21 条网络、10 路同步 GPIO、严格水密 3D 外壳）

---

## 一、 内存占用与吞吐对比：CapEDA vs. 传统桌面 EDA/CAD

| 评测指标 | 传统桌面 KiCad + OpenCASCADE 3D | CapEDA 无头独立 Worker 池 + 纯 Rust Sculta | 提升幅度 |
| :--- | :---: | :---: | :---: |
| **3D 引擎二进制体积** | ~250–600 MB（OpenCASCADE + Qt/wxWidgets） | **5.5 MB**（`bin/sculta` release，零 GPU） | **缩小 50–100 倍** |
| **空闲租户驻留内存** | 400–900 MB RSS / 常驻实例 | **0 MB**（空闲超时自动回收归零） | **闲置内存省 100%** |
| **单活跃 Worker 私有内存** | 450–1,200 MB / 会话 | **~38 MB USS** / Worker（只读代码段共享） | **内存降低 >10 倍** |
| **3D 外壳建模 + 四格式导出**（`.glb`/`.step`/`.3mf`/4视图 `.png`） | 8–25 秒（OCCT 冷启动 + 虚拟帧缓冲） | **0.86 秒**（`testStage4Sculta.cp` 实测） | **提速 10–25 倍** |
| **全链路端到端编译**（`.ceda` → ERC/DRC=0 → 自动布线 → Gerber/BOM/CPL → `board_pins.h` → 3D 外壳） | 人工/脚本串行耗时数小时 | **1.12 秒**（`testStage5VoiceBoxE2e.cp` 实测） | **秒级 AI 闭环自愈** |

---

## 二、 Stage 0 ~ Stage 7 全阶段实测汇总

所有测试均在 Linux x86_64 环境下运行 `cap test -m --jobs 4`，全程启用 `DebugAllocator` 内存泄漏检测与 `cpc brief --strict-raii` 零违规静态门禁（**全套 0 字节泄漏**）：

| 阶段 | 核心模块与能力 | 实测耗时 | 内存泄漏 | Strict-RAII 门禁 |
| :--- | :--- | :---: | :---: | :---: |
| Stage 0 | 核心元数据、OSHWA 硬件协议、专家审图分级与拼单算价 | 0.65 s | **0 字节** | `PASS`（0 违规） |
| Stage 1 | KiCad S-Expr（58,178 行真实 `Espressif.kicad_sym` + `.kicad_mod`）与 SQLite `PartStore` + 按需懒加载缓存 | 0.87 s | **0 字节** | `PASS`（0 违规） |
| Stage 2 | Code-as-Circuit `.ceda` DSL、首批 5 个 `@eda/*` 积木包与一源六产出编译器 | 0.81 s | **0 字节** | `PASS`（0 违规） |
| Stage 3 | 独立 OS Worker 池（CRC32 帧协议）、ERC/DRC 自愈归零闭环、自动布线与 RS-274X Gerber | 0.82 s | **0 字节** | `PASS`（0 违规） |
| Stage 4 | 真实纯 Rust `bin/sculta` 3D 外壳（59 KB `.step`、57 KB `.3mf`、38 KB `.glb`、24 KB 4视图 `.png`） | 0.86 s | **0 字节** | `PASS`（0 违规） |
| Stage 5 | 1 号标杆 `esp32-s3-voice-box` 全链路 18 份制造/固件/3D 工程包 | 1.12 s | **0 字节** | `PASS`（0 违规） |
| Stage 6 | 付费专家审图 PR 流、RLHF 规则库、`capdux.org` 三轨权限与零 Node `CapPage` Web API | 0.88 s | **0 字节** | `PASS`（0 违规） |
| Stage 7 | 验证后 DIY 套件拼单三道准入门槛、阶梯降价与零资金池三方担保分账 | < 0.90 s | **0 字节** | `PASS`（0 违规） |

---

## 三、 存储体积与 `capdux.org` 防爆仓分发效率

| 资产类型 | 体积 | 分发策略 |
| :--- | :---: | :--- |
| 嘉立创 Top 5,000 基础件 SQLite 索引 + `@eda/*` 积木包 | ~10–25 MB | 托管于 `capdux.org`（支持 `public`/`private`/`paid`） |
| 纯 Rust Sculta 二进制（`@cap/sculta`） | ~1.7–5.5 MB（zstd 后 < 2 MB） | GitHub Releases / R2 镜像 + SHA-256 验签 |
| 全量 `kicad-packages3D` 与生僻 LCSC 器件（5–7 GB） | **0 MB 随包打包** | 运行时按单文件（几十 KB）按需懒加载至 `~/.cap/eda-cache` |
