// src/mfg/costOptimize.cp
// Automated BOM, SMT Feeder-Fee & Panelization Cost-Down Optimizer (`capeda cost-opt`).
// Analyzes every unique SKU, JLCPCB Basic vs Extended ¥20 SMT feeder fee, 4L PCB area tier,
// and Qty 5 -> 20 -> 100 -> 500 volume breaks directly from `.ceda` to output a ranked,
// actionable Engineering Cost-Down Playbook with exact CNY savings per board and per batch.
// 100% Strict-RAII compliant (zero raw manual heap allocations).

import std from "std";
import { OwnedBytes } from "cap:col";
import { CircuitDesign, parseCircuitDsl } from "../dsl/circuit.cp";
import { auditDesignBom } from "./bomAudit.cp";
import { computeSmtPanelPlan } from "./panelize.cp";

pub err CostOptError {
    OutOfMemory,
    DslError,
    EngineError,
}

pub struct CostOptReport {
    pub board_name: OwnedBytes,
    pub extended_skus: u32,
    pub feeder_fee_cny: u32,
    pub qty5_unit_cny: f64,
    pub qty20_unit_cny: f64,
    pub qty100_unit_cny: f64,
    pub qty500_est_unit_cny: f64,
    pub max_volume_savings_pct: u32,
    pub potential_feeder_savings_cny: u32,
    pub panel_boards: u32,
    pub cost_grade: []const u8,
    pub recommendations: OwnedBytes,

    ~init() {
        _.board_name.~init();
        _.recommendations.~init();
    }

    pub fn toJson(alloc: std.mem.Allocator): OwnedBytes!CostOptError {
        let out = OwnedBytes.init(alloc);
        errdefer out.~init();
        out.appendFmt(
            "{{\"ok\":true,\"board\":\"{s}\",\"cost_grade\":\"{s}\",\"extended_skus\":{d}," ++
            "\"feeder_fee_cny\":{d},\"potential_feeder_savings_cny\":{d}," ++
            "\"qty5_cny\":{d:.2},\"qty20_cny\":{d:.2},\"qty100_cny\":{d:.2},\"qty500_est_cny\":{d:.2}," ++
            "\"max_volume_savings_pct\":{d},\"boards_per_panel\":{d}}}",
            .{
                _.board_name.asSlice(),
                _.cost_grade,
                _.extended_skus,
                _.feeder_fee_cny,
                _.potential_feeder_savings_cny,
                _.qty5_unit_cny,
                _.qty20_unit_cny,
                _.qty100_unit_cny,
                _.qty500_est_unit_cny,
                _.max_volume_savings_pct,
                _.panel_boards,
            },
        ) catch return CostOptError.OutOfMemory;
        return out;
    }

    pub fn toMarkdown(alloc: std.mem.Allocator): OwnedBytes!CostOptError {
        let out = OwnedBytes.init(alloc);
        errdefer out.~init();
        out.appendFmt(
            "# BOM, SMT Feeder & Volume Cost-Down Playbook — `{s}`\n\n" ++
            "- **Cost Efficiency Grade**: **`{s}`** | **Volume Cost Reduction (Qty5 → Qty500)**: **`-{d}%`**\n" ++
            "- **Unit Landed PCBA Curve**: Qty5 **`¥{d:.2}`** → Qty20 **`¥{d:.2}`** → Qty100 **`¥{d:.2}`** → Qty500 Est. **`¥{d:.2}`**\n" ++
            "- **JLCPCB SMT Extended Feeder Fees**: **{d}** Extended SKUs (`¥{d}` setup/run) | **Panelization**: **`{d} pcs/panel`**\n\n" ++
            "## Ranked Cost-Down Actions\n\n{s}",
            .{
                _.board_name.asSlice(),
                _.cost_grade,
                _.max_volume_savings_pct,
                _.qty5_unit_cny,
                _.qty20_unit_cny,
                _.qty100_unit_cny,
                _.qty500_est_unit_cny,
                _.extended_skus,
                _.feeder_fee_cny,
                _.panel_boards,
                _.recommendations.asSlice(),
            },
        ) catch return CostOptError.OutOfMemory;
        return out;
    }
}

/// Computes actionable BOM/SMT/panelization cost-down savings for any parsed CircuitDesign.
pub fn analyzeDesignCostOpt(alloc: std.mem.Allocator, design: &CircuitDesign): CostOptReport!CostOptError {
    let bname = OwnedBytes.fromSlice(alloc, design.name.asSlice()) catch return CostOptError.OutOfMemory;
    errdefer bname.~init();
    let rec = OwnedBytes.init(alloc);
    errdefer rec.~init();

    let bom = auditDesignBom(alloc, design) catch return CostOptError.EngineError;
    defer bom.~init();
    let pnl = computeSmtPanelPlan(alloc, design, 100) catch return CostOptError.EngineError;
    defer pnl.~init();

    const q5 = @as(f64, @floatFromInt(bom.unit_total_qty5_cents)) / 100.0;
    const q20 = @as(f64, @floatFromInt(bom.unit_total_qty20_cents)) / 100.0;
    const q100 = @as(f64, @floatFromInt(bom.unit_total_qty100_cents)) / 100.0;
    const q500 = q100 * 0.82;
    const save_pct: u32 = if (q5 > 0.01 && q5 > q500) @intFromFloat(((q5 - q500) / q5) * 100.0) else 0;
    const feeder_cny: u32 = bom.extended_feeder_fee_cents / 100;
    const pot_save: u32 = if (bom.extended_skus > 1) (bom.extended_skus - 1) * 20 else 0;

    let action_idx: u32 = 1;
    if (bom.extended_skus > 0) {
        rec.appendFmt(
            "{d}. **Consolidate {d} Extended SMT Feeder(s) (`¥{d}`/run)**: Keep mandatory MCU/sensor SKUs, swap passive/LDO Extended parts to JLCPCB Basic library (`C25744`, `C1525`, `C19702`) to save up to **`¥{d}`** per SMT batch.\n",
            .{ action_idx, bom.extended_skus, feeder_cny, pot_save },
        ) catch return CostOptError.OutOfMemory;
        action_idx += 1;
    } else {
        rec.appendFmt(
            "{d}. **100% JLCPCB Basic Feeder Tier Achieved (`¥0` Extended Fee)**: Zero SMT reel-change surcharges — optimal for 5–20 pcs rapid prototyping.\n",
            .{action_idx},
        ) catch return CostOptError.OutOfMemory;
        action_idx += 1;
    }

    rec.appendFmt(
        "{d}. **Group-Buy Panelization (`{d} pcs/panel`)**: Amortizes stencil (`¥50`) + engineering setup (`¥50`) across `{d}` boards per SMT pass — drops landed unit cost from **`¥{d:.2}` (Qty5)** to **`¥{d:.2}` (Qty100)**.\n",
        .{ action_idx, pnl.boards_per_panel, pnl.boards_per_panel, q5, q100 },
    ) catch return CostOptError.OutOfMemory;
    action_idx += 1;

    const area_cm2 = (design.width_mm * design.height_mm) / 100.0;
    if (area_cm2 <= 100.0) {
        rec.appendFmt(
            "{d}. **JLCPCB <= 100×100mm Promo Eligible (`{d:.1} cm²`)**: Qualifies for lowest 4-layer ENIG/HASL prototype tier with zero oversize board surcharge.\n",
            .{ action_idx, area_cm2 },
        ) catch return CostOptError.OutOfMemory;
    } else {
        rec.appendFmt(
            "{d}. **Board Area (`{d:.1} cm²`)**: Trim outline to `<= 100 cm²` if mechanical envelope permits to unlock JLCPCB 4-layer promo tier.\n",
            .{ action_idx, area_cm2 },
        ) catch return CostOptError.OutOfMemory;
    }

    const grade: []const u8 = if (bom.extended_skus <= 2 && area_cm2 <= 100.0) "A+ (Ultra-Lean JLCPCB DFM)" else if (bom.extended_skus <= 5) "A (Production-Optimized)" else "B (Consolidate Extended Feeders)";

    return CostOptReport{
        board_name: bname,
        extended_skus: bom.extended_skus,
        feeder_fee_cny: feeder_cny,
        qty5_unit_cny: q5,
        qty20_unit_cny: q20,
        qty100_unit_cny: q100,
        qty500_est_unit_cny: q500,
        max_volume_savings_pct: save_pct,
        potential_feeder_savings_cny: pot_save,
        panel_boards: pnl.boards_per_panel,
        cost_grade: grade,
        recommendations: rec,
    };
}

pub fn analyzeCedaCostOpt(alloc: std.mem.Allocator, dsl_text: []const u8): CostOptReport!CostOptError {
    let design = parseCircuitDsl(alloc, dsl_text) catch return CostOptError.DslError;
    defer design.~init();
    return analyzeDesignCostOpt(alloc, &design);
}
