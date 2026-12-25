// src/mfg/rfqPack.cp
// Bilingual (Chinese + English) Factory RFQ & Turnkey Procurement Sheet Generator.
// Combines real BOM/LCSC audit, JLCPCB SMT array panelization, controlled-impedance stackup,
// and PCB-to-CNC aluminum + PA12 RF-window enclosure profile into a factory-ready quotation
// request that ordinary makers can copy-paste directly to JLCPCB / Shenzhen CNC & MJF vendors.
// 100% Strict-RAII compliant (zero raw manual heap allocations).

import std from "std";
import { OwnedBytes } from "cap:col";
import { CircuitDesign, parseCircuitDsl } from "../dsl/circuit.cp";
import { auditDesignBom } from "./bomAudit.cp";
import { computeSmtPanelPlan, depanelMethodName } from "./panelize.cp";
import { inferEnclosureProfile, auditMechanicalFit } from "../cad3d/fitCheck.cp";

pub err RfqError {
    OutOfMemory,
    DslParseError,
    SubAuditFailed,
}

pub struct FactoryRfqPacket {
    pub board_name: OwnedBytes,
    pub layers: u8,
    pub board_w_mm: f64,
    pub board_h_mm: f64,
    pub is_circular: bool,
    pub chamfer_mm: f64,
    pub stackup_code: []const u8,
    pub surface_finish: []const u8,
    pub total_placements: u32,
    pub unique_skus: u32,
    pub basic_skus: u32,
    pub extended_skus: u32,
    pub boards_per_panel: u32,
    pub panel_w_mm: f64,
    pub panel_h_mm: f64,
    pub depanel_method: []const u8,
    pub stencil_spec: []const u8,
    pub pcba_qty5_cents: u32,
    pub pcba_qty20_cents: u32,
    pub pcba_qty100_cents: u32,
    pub pcba_qty500_cents: u32,
    pub shell_material: []const u8,
    pub shell_finish: []const u8,
    pub shell_dims_label: []const u8,
    pub rf_cap_material: []const u8,
    pub shell_qty100_cents: u32,
    pub lead_time_days: u32,

    ~init() {
        _.board_name.~init();
    }

    pub fn toJson(alloc: std.mem.Allocator): OwnedBytes!RfqError {
        let out = OwnedBytes.init(alloc);
        out.appendFmt(
            "{{\"board\":\"{s}\",\"layers\":{d},\"board_mm\":\"{d:.1}x{d:.1}\"," ++
            "\"stackup\":\"{s}\",\"finish\":\"{s}\",\"placements\":{d},\"unique_skus\":{d}," ++
            "\"basic_skus\":{d},\"extended_skus\":{d},\"boards_per_panel\":{d}," ++
            "\"panel_mm\":\"{d:.1}x{d:.1}\",\"depanel\":\"{s}\",\"stencil\":\"{s}\"," ++
            "\"pcba_target_cents\":{{\"qty5\":{d},\"qty20\":{d},\"qty100\":{d},\"qty500\":{d}}}," ++
            "\"enclosure\":{{\"material\":\"{s}\",\"finish\":\"{s}\",\"dims\":\"{s}\",\"rf_window\":\"{s}\",\"target_qty100_cents\":{d}}}," ++
            "\"lead_time_days\":{d}}}",
            .{
                _.board_name.asSlice(),
                _.layers,
                _.board_w_mm,
                _.board_h_mm,
                _.stackup_code,
                _.surface_finish,
                _.total_placements,
                _.unique_skus,
                _.basic_skus,
                _.extended_skus,
                _.boards_per_panel,
                _.panel_w_mm,
                _.panel_h_mm,
                _.depanel_method,
                _.stencil_spec,
                _.pcba_qty5_cents,
                _.pcba_qty20_cents,
                _.pcba_qty100_cents,
                _.pcba_qty500_cents,
                _.shell_material,
                _.shell_finish,
                _.shell_dims_label,
                _.rf_cap_material,
                _.shell_qty100_cents,
                _.lead_time_days,
            },
        ) catch return RfqError.OutOfMemory;
        return out;
    }

    pub fn toMarkdown(alloc: std.mem.Allocator): OwnedBytes!RfqError {
        let out = OwnedBytes.init(alloc);
        const q5 = @as(f64, @floatFromInt(_.pcba_qty5_cents)) / 100.0;
        const q20 = @as(f64, @floatFromInt(_.pcba_qty20_cents)) / 100.0;
        const q100 = @as(f64, @floatFromInt(_.pcba_qty100_cents)) / 100.0;
        const q500 = @as(f64, @floatFromInt(_.pcba_qty500_cents)) / 100.0;
        const sh100 = @as(f64, @floatFromInt(_.shell_qty100_cents)) / 100.0;
        const total100 = q100 + sh100;

        out.appendFmt(
            "# Bilingual Factory RFQ / 深圳 PCB+SMT 与 CNC 外壳中英双语发盘询价单 — `{s}`\n\n" ++
            "## 一、 嘉立创 PCB + SMT 一站式打样/批量询价单（可直接发给业务/工程确认）\n\n" ++
            "- **项目名称**：`{s}`\n" ++
            "- **板厚 / 层数 / 板材**：`{d} 层` FR-4 TG155，板厚 `1.60 mm`，外层铜厚 `1 oz` / 内层 `0.5 oz`\n" ++
            "- **阻抗控制模板**：`{s}`（需随货附 TDR 阻抗条测试报告：50Ω 射频 / 90Ω USB / 85Ω PCIe / 100Ω HDMI）\n" ++
            "- **表面工艺与阻焊**：`{s}`（哑光黑阻焊 + 白字，过孔盖油 / BGA 盘中孔树脂塞孔）\n" ++
            "- **单板尺寸与拼板**：`{d:.1} × {d:.1} mm` → 拼板 **`{d} pcs/拼`**（`{d:.1} × {d:.1} mm`，工艺：`{s}`，5mm 四周工艺边 + 3 Mark 点 + 4 定位孔）\n" ++
            "- **SMT 贴片与钢网**：单板 **{d} 焊点 / {d} 唯一 LCSC 料号**（基础库 {d} / 扩展库 {d}），配套 `{s}`\n" ++
            "- **阶梯数量与 PCBA 目标单价（含 13% 增值税参考）**：\n" ++
            "  | 采购批量 | PCBA 参考目标价 (CNY/片) | 交期要求 | 验收标准 |\n" ++
            "  |---:|---:|---|---|\n" ++
            "  | 5 pcs (首版验证) | ¥{d:.2} | 5 个工作日 | 100% 飞针测试 + AOI + X-Ray |\n" ++
            "  | 20 pcs (小批试产) | ¥{d:.2} | 7 个工作日 | IPC-A-610 Class 2 + 首件 FAI |\n" ++
            "  | 100 pcs (首批拼单) | ¥{d:.2} | {d} 个工作日 | 抽检 + TDR 阻抗报告 + 真空防潮包装 |\n" ++
            "  | 500 pcs (量产批次) | ¥{d:.2} | 12 个工作日 | 全检 AOI + 关键料号二供 AVL 锁价 |\n\n",
            .{
                _.board_name.asSlice(),
                _.board_name.asSlice(),
                _.layers,
                _.stackup_code,
                _.surface_finish,
                _.board_w_mm,
                _.board_h_mm,
                _.boards_per_panel,
                _.panel_w_mm,
                _.panel_h_mm,
                _.depanel_method,
                _.total_placements,
                _.unique_skus,
                _.basic_skus,
                _.extended_skus,
                _.stencil_spec,
                q5,
                q20,
                q100,
                _.lead_time_days,
                q500,
            },
        ) catch return RfqError.OutOfMemory;

        out.appendFmt(
            "## 二、 深圳铝合金 CNC + PA12 射频窗外壳加工询价单\n\n" ++
            "- **主体材质**：`{s}`（型材/铝管精切 + 五轴/三轴 CNC 加工，免开压铸模具）\n" ++
            "- **表面处理**：`{s}`\n" ++
            "- **外形包络**：`{s}`\n" ++
            "- **射频透波结构件**：`{s}`（严禁喷涂金属导电漆，保障 Wi-Fi 6 / BLE 辐射效率）\n" ++
            "- **公差标准**：未注公差 `ISO 2768-m`，PCB 定位柱与 Type-C/HDMI 开口关键公差 `±0.05 mm`\n" ++
            "- **外壳 Qty 100 参考目标价**：**¥{d:.2} / 套** → **整机 PCBA+外壳 Qty 100 综合目标价：¥{d:.2} / 台**\n\n" ++
            "---\n\n",
            .{
                _.shell_material,
                _.shell_finish,
                _.shell_dims_label,
                _.rf_cap_material,
                sh100,
                total100,
            },
        ) catch return RfqError.OutOfMemory;

        out.appendFmt(
            "## III. English International Turnkey RFQ Summary (JLCPCB / PCBWay / Shenzhen CNC)\n\n" ++
            "- **Project**: `{s}` (`{d}`-Layer FR-4 TG155, 1.6mm, `{s}`, `{s}`)\n" ++
            "- **Panelization**: `{d}` boards/panel (`{d:.1} x {d:.1} mm`), `{s}`, `{s}`\n" ++
            "- **SMT BOM**: `{d}` placements / `{d}` unique verified LCSC SKUs (`{d}` Basic, `{d}` Extended)\n" ++
            "- **Target PCBA Unit Price (CNY)**: Qty5 `¥{d:.2}` | Qty20 `¥{d:.2}` | Qty100 `¥{d:.2}` | Qty500 `¥{d:.2}`\n" ++
            "- **Enclosure RFQ**: `{s}`, `{s}`, `{s}`, RF Window `{s}`, ISO 2768-m (±0.05mm port cutouts), Qty100 Target `¥{d:.2}`\n" ++
            "- **Mandatory QA / FAI**: 100% E-test, AOI, IPC-A-610 Class 2, TDR coupon report, SHA-256 Gerber manifest sign-off.\n",
            .{
                _.board_name.asSlice(),
                _.layers,
                _.stackup_code,
                _.surface_finish,
                _.boards_per_panel,
                _.panel_w_mm,
                _.panel_h_mm,
                _.depanel_method,
                _.stencil_spec,
                _.total_placements,
                _.unique_skus,
                _.basic_skus,
                _.extended_skus,
                q5,
                q20,
                q100,
                q500,
                _.shell_material,
                _.shell_finish,
                _.shell_dims_label,
                _.rf_cap_material,
                sh100,
            },
        ) catch return RfqError.OutOfMemory;
        return out;
    }
}

pub fn generateDesignRfq(alloc: std.mem.Allocator, design: &CircuitDesign): FactoryRfqPacket!RfqError {
    let bom = auditDesignBom(alloc, design) catch return RfqError.SubAuditFailed;
    defer bom.~init();
    let pnl = computeSmtPanelPlan(alloc, design, 100) catch return RfqError.SubAuditFailed;
    defer pnl.~init();
    const prof = inferEnclosureProfile(design);
    let fit = auditMechanicalFit(alloc, design, prof) catch return RfqError.SubAuditFailed;
    defer fit.~init();

    let name_buf = OwnedBytes.init(alloc);
    name_buf.appendSlice(design.name.asSlice()) catch return RfqError.OutOfMemory;

    let is_host = std.mem.indexOf(u8, design.name.asSlice(), "caphost") != null ||
        std.mem.indexOf(u8, design.name.asSlice(), "rk3576") != null ||
        pnl.chamfer_mm >= 6.0;

    const stackup: []const u8 = if (is_host) "JLC04161H-3313" else "JLC04161H-7628";
    const shell_mat: []const u8 = if (design.is_circular)
        "6063-T5 无缝铝管精密 CNC 切割 (Ø76mm OD × 2.5mm 壁厚)"
    else if (is_host)
        "6061-T6 铝合金方管 5 轴 CNC 精铣 + 内部散热凸台 (82×82×26mm R10)"
    else
        "6061-T6 CNC 铝合金壳体 / PA12 尼龙 3D 打印一体壳";

    const shell_fin: []const u8 = if (design.is_circular)
        "180# 锆砂喷砂 + 阳极氧化钛灰 + 顶部 PA12 盖板 +/- 丝印"
    else if (is_host)
        "180# 喷砂 + 阳极氧化深空灰 (0dBA 被动导热接触面本色导电氧化)"
    else
        "细磨砂阳极氧化深灰 / 哑光黑尼龙染色";

    const shell_dims: []const u8 = if (design.is_circular)
        "Ø76.0 mm × H 32.0 mm (适配 Ø68mm 4层圆板 + 3麦顶板)"
    else if (is_host)
        "82.0 × 82.0 × 26.0 mm (R10 外圆角, 适配 76×76mm 8mm 切角主载板)"
    else
        "定制紧配壳体 (PCB 外框单边 +3.0 mm 壁厚余量)";

    const rf_cap: []const u8 = if (fit.rf_window_ok)
        "HP PA12 MJF 哑光黑尼龙射频透波顶盖/天窗 (1.5mm 壁厚, 零金属屏蔽)"
    else
        "需补充非金属 PA12/ABS 射频透波窗口";

    const shell_q100: u32 = if (design.is_circular) 2600 else if (is_host) 4800 else 2200;
    const pcba_q500: u32 = (bom.unit_total_qty100_cents * 82) / 100;

    return FactoryRfqPacket{
        board_name: name_buf,
        layers: design.layers,
        board_w_mm: design.width_mm,
        board_h_mm: design.height_mm,
        is_circular: design.is_circular,
        chamfer_mm: pnl.chamfer_mm,
        stackup_code: stackup,
        surface_finish: "ENIG 2u\" 无铅沉金 (Lead-Free ENIG)",
        total_placements: bom.total_placements,
        unique_skus: bom.unique_skus,
        basic_skus: bom.basic_skus,
        extended_skus: bom.extended_skus,
        boards_per_panel: pnl.boards_per_panel,
        panel_w_mm: pnl.panel_w_mm,
        panel_h_mm: pnl.panel_h_mm,
        depanel_method: depanelMethodName(pnl.depanel),
        stencil_spec: pnl.stencil_spec,
        pcba_qty5_cents: bom.unit_total_qty5_cents,
        pcba_qty20_cents: bom.unit_total_qty20_cents,
        pcba_qty100_cents: bom.unit_total_qty100_cents,
        pcba_qty500_cents: pcba_q500,
        shell_material: shell_mat,
        shell_finish: shell_fin,
        shell_dims_label: shell_dims,
        rf_cap_material: rf_cap,
        shell_qty100_cents: shell_q100,
        lead_time_days: if (is_host) 9 else 8,
    };
}

pub fn generateCedaRfq(alloc: std.mem.Allocator, ceda_src: []const u8): FactoryRfqPacket!RfqError {
    let design = parseCircuitDsl(alloc, ceda_src) catch return RfqError.DslParseError;
    defer design.~init();
    return generateDesignRfq(alloc, &design);
}
