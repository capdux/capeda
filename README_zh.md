# CapEDA (`eda.capdux.app`)

[English](README.md) | [系统架构设计](DESIGN.md) | [开发路线与铁律](GEMINI.md)

**面向 AI 与普通人的无头原生电子硬件设计平台（AI-Native Headless EDA + 3D 外壳 + 专家审图 + 验证后拼单）**。采用 **Open-Core 双层架构**（开源引擎/DSL/积木生态 + 闭源商业云平台），基于纯血 **CP** 与 **Capdux 容器（`Dux` 调度体系）** 构建，通过**独立 OS Worker 进程池**封装剥离 GUI 的 **KiCad C++ 内核（`.so`）** 与纯 Rust 超轻量 3D/STEP 引擎 **Sculta**，让普通人也能用 AI 做出可量产、通电不冒烟的硬件产品。

## 核心亮点

- **无头超轻架构与 100% 故障隔离**：彻底剥离 KiCad 的 wxWidgets 桌面界面与重型 OpenCASCADE 3D 模块，以 `.so` 动态库运行在 **Capdux 容器**监督的独立 OS Worker 进程池中（代码段物理共享、单 Worker 仅 ~30~100 MB、闲置 0 MB、C++ 异常绝不带崩底座，且合法隔离 GPL-3.0 协议）。
- **10 MB 级 3D 整机与外壳引擎**：采用纯 Rust **Sculta**（~1.7 MB、6~14 MB 内存、15ms 启动），直接解析 `.kicad_pcb` 板框与接口坐标，自动生成严丝合缝的配套外壳（`.step`/`.3mf`/`.stl`/`.glb`）与无 GPU 多角度 `.png` 供多模态 AI 看图自检。
- **声明式电路代码（Code-as-Circuit）防幻觉**：严禁大模型凭空编造引脚；AI 组合经过真实打样验证的 `@eda/*` 硬件积木包与嘉立创/乐鑫真实器件库，并通过 **ERC / DRC 自动闭环自愈**直至 0 Errors。
- **软硬一体一键交付**：同步产出嘉立创可直接打样/SMT 的 **Gerber + BOM + CPL**、**3D 外壳文件**与固件引脚头文件 **`board_pins.h`**。
- **CapGit + `capdux.org` + 付费专家审图 + 验证后拼单**：
  - 源码默认私有存于 **CapGit**，一键开源（内置 `CERN-OHL v2` / `CC-BY-NC-SA` 硬件协议向导）；
  - **`capdux.org`** 支持 `public`（开源免费）/ `private`（企业私有）/ `paid`（商业硬件积木包）三轨托管，且全量 GB 级 3D 库走按需单文件懒加载，绝不撑爆 Cloudflare 存储；
  - 对接资深硬件工程师付费审图（¥199~¥999 分级）与验证后 DIY 套件拼单（Group Buy），把硬件成本砍掉 70%+。

## 1 号标杆实战目标

**ESP32-S3 AI 语音盒子**（对标 `esp-box`）：自然语言 → 声明式电路 → KiCad ERC/DRC = 0 → 嘉立创 Gerber/BOM/CPL → Sculta 3D 外壳 → `board_pins.h` 固件同步。

## 快速开始

```bash
# Strict-RAII 静态门禁检查
/root/.cap/bin/cpc brief --strict-raii src/main.cp

# 运行 CP 并行测试
/root/.cap/bin/cap test -m --jobs 4

# 运行 CLI
/root/.cap/bin/cap src/main.cp
```
