// src/mfg/panelize.cp
// Automated JLCPCB SMT Panelization, Tab-Route vs V-Score Depaneling & Array Yield Optimizer.
// Computes optimal Nx x Ny SMT assembly panels for any `.ceda` PCB geometry (circular, chamfered,
// or rectangular), enforcing physical manufacturing rules:
//   - Circular or chamfered PCBs -> Mouse-Bite Tab-Routing (2.0mm router bit kerf; V-Score forbidden!)
//   - Pure rectangular PCBs      -> Zero-kerf V-Score (0.0mm spacing, maximum FR-4 area utilization)
//   - Mandatory 5.0mm breakaway tooling rails on X/Y edges + 3x 1.0mm fiducials + 4x 2.0mm tooling holes
//   - Stays strictly inside JLCPCB standard SMT panel envelope (<= 250 x 250 mm)
// 100% Strict-RAII compliant (zero raw manual heap allocations).

import std from "std";
import { OwnedBytes } from "cap:col";
import { CircuitDesign, parseCircuitDsl } from "../dsl/circuit.cp";

pub err PanelizeError {
    OutOfMemory,
    DslParseError,
}

pub enum DepanelMethod: u8 {
    VScore,
    TabRouteMouseBites,
}

pub fn depanelMethodName(m: DepanelMethod): []const u8 {
    return switch (m) {
        DepanelMethod.VScore => "V-Score (Zero-Kerf)",
        DepanelMethod.TabRouteMouseBites => "Tab-Route + Mouse-Bites (2.0mm Router Bit)",
    };
}

pub struct SmtPanelPlan {
    pub board_name: OwnedBytes,
    pub board_w_mm: f64,
    pub board_h_mm: f64,
    pub is_circular: bool,
    pub chamfer_mm: f64,
    pub depanel: DepanelMethod,
    pub kerf_mm: f64,
    pub rail_mm: f64,
    pub cols: u32,
    pub rows: u32,
    pub boards_per_panel: u32,
    pub panel_w_mm: f64,
    pub panel_h_mm: f64,
    pub fr4_utilization_pct: u32,
    pub target_qty: u32,
    pub panels_required: u32,
    pub total_boards_produced: u32,
    pub stencil_spec: []const u8,

    ~init() {
        _.board_name.~init();
    }

    pub fn toJson(alloc: std.mem.Allocator): OwnedBytes!PanelizeError {
        let out = OwnedBytes.init(alloc);
        out.appendFmt(
            "{{\"board\":\"{s}\",\"board_w_mm\":{d:.1},\"board_h_mm\":{d:.1},\"depanel\":\"{s}\"," ++
            "\"kerf_mm\":{d:.1},\"rail_mm\":{d:.1},\"array\":\"{d}x{d}\",\"boards_per_panel\":{d}," ++
            "\"panel_w_mm\":{d:.1},\"panel_h_mm\":{d:.1},\"fr4_utilization_pct\":{d}," ++
            "\"target_qty\":{d},\"panels_required\":{d},\"total_boards_produced\":{d}," ++
            "\"fiducials\":3,\"tooling_holes\":4,\"stencil\":\"{s}\"}}",
            .{
                _.board_name.asSlice(),
                _.board_w_mm,
                _.board_h_mm,
                depanelMethodName(_.depanel),
                _.kerf_mm,
                _.rail_mm,
                _.cols,
                _.rows,
                _.boards_per_panel,
                _.panel_w_mm,
                _.panel_h_mm,
                _.fr4_utilization_pct,
                _.target_qty,
                _.panels_required,
                _.total_boards_produced,
                _.stencil_spec,
            },
        ) catch return PanelizeError.OutOfMemory;
        return out;
    }

    pub fn toMarkdown(alloc: std.mem.Allocator): OwnedBytes!PanelizeError {
        let out = OwnedBytes.init(alloc);
        const f1x: f64 = 2.5;
        const f1y: f64 = 2.5;
        const f2x: f64 = _.panel_w_mm - 2.5;
        const f2y: f64 = 2.5;
        const f3x: f64 = 2.5;
        const f3y: f64 = _.panel_h_mm - 2.5;
        out.appendFmt(
            "# JLCPCB SMT Panelization & Array Yield Specification — `{s}`\n\n" ++
            "- **Single PCB Outline**: **{d:.1} × {d:.1} mm** ({s})\n" ++
            "- **Depaneling Process**: **{s}** (`kerf = {d:.1} mm`, `tooling rails = {d:.1} mm` all 4 sides)\n" ++
            "- **Optimal SMT Array**: **`{d} × {d}` = {d} boards / panel** (`{d:.1} × {d:.1} mm` <= 250×250 mm JLCPCB Std)\n" ++
            "- **FR-4 Area Utilization**: **{d}%** | **Recommended SMT Stencil**: `{s}`\n" ++
            "- **Production Order ({d} units)**: Order **{d} panels** -> yields **{d} PCBs** ({d} spare yield buffer)\n\n" ++
            "## Mandatory Breakaway Rail Fiducials & Tooling Holes\n\n" ++
            "| Feature | Qty | Diameter / Mask | Coordinates (mm) |\n" ++
            "|---|---:|---|---|\n" ++
            "| Global SMT Fiducials (3-Point Asymmetric) | 3 | 1.0mm Cu / 2.0mm Mask | `({d:.1},{d:.1})`, `({d:.1},{d:.1})`, `({d:.1},{d:.1})` |\n" ++
            "| Conveyor NPTH Tooling Holes | 4 | 2.0mm NPTH | 4 corners inset 2.5mm on 5.0mm breakaway rails |\n",
            .{
                _.board_name.asSlice(),
                _.board_w_mm,
                _.board_h_mm,
                if (_.is_circular) "Circular" else if (_.chamfer_mm > 0.1) "8mm Chamfered Octagon" else "Rectangular",
                depanelMethodName(_.depanel),
                _.kerf_mm,
                _.rail_mm,
                _.cols,
                _.rows,
                _.boards_per_panel,
                _.panel_w_mm,
                _.panel_h_mm,
                _.fr4_utilization_pct,
                _.stencil_spec,
                _.target_qty,
                _.panels_required,
                _.total_boards_produced,
                _.total_boards_produced - _.target_qty,
                f1x, f1y, f2x, f2y, f3x, f3y,
            },
        ) catch return PanelizeError.OutOfMemory;
        return out;
    }
}

/// Computes the optimal JLCPCB SMT panel array for `design` and production quantity `target_qty`.
pub fn computeSmtPanelPlan(alloc: std.mem.Allocator, design: &CircuitDesign, target_qty: u32): SmtPanelPlan!PanelizeError {
    let bname = OwnedBytes.init(alloc);
    errdefer bname.~init();
    bname.appendSlice(design.name.asSlice()) catch return PanelizeError.OutOfMemory;

    const bw = design.width_mm;
    const bh = design.height_mm;
    const needs_tabs = design.is_circular || design.corner_chamfer_mm > 0.1;
    const depanel = if (needs_tabs) DepanelMethod.TabRouteMouseBites else DepanelMethod.VScore;
    const kerf: f64 = if (needs_tabs) 2.0 else 0.0;
    const rail: f64 = 5.0;
    const max_panel: f64 = 250.0;

    // Max cols & rows fitting strictly within 250 x 250 mm (including 2*rail + (N-1)*kerf)
    let max_c: u32 = 1;
    while (@as(f64, @floatFromInt(max_c + 1)) * bw + @as(f64, @floatFromInt(max_c)) * kerf + 2.0 * rail <= max_panel) : (max_c += 1) {}
    let max_r: u32 = 1;
    while (@as(f64, @floatFromInt(max_r + 1)) * bh + @as(f64, @floatFromInt(max_r)) * kerf + 2.0 * rail <= max_panel) : (max_r += 1) {}

    // For tiny pilot batches (<= 20), cap at 2x2 so user doesn't over-order extra panels
    const qty = if (target_qty == 0) @as(u32, 100) else target_qty;
    let cols = max_c;
    let rows = max_r;
    if (qty <= 20) {
        if (cols > 2) cols = 2;
        if (rows > 2) rows = 2;
    }

    const bpp: u32 = cols * rows;
    const pw: f64 = @as(f64, @floatFromInt(cols)) * bw + @as(f64, @floatFromInt(cols - 1)) * kerf + 2.0 * rail;
    const ph: f64 = @as(f64, @floatFromInt(rows)) * bh + @as(f64, @floatFromInt(rows - 1)) * kerf + 2.0 * rail;

    const single_area: f64 = if (design.is_circular)
        3.14159265 * (bw * 0.5) * (bh * 0.5)
    else
        (bw * bh) - (2.0 * design.corner_chamfer_mm * design.corner_chamfer_mm);
    const total_pcb_area = single_area * @as(f64, @floatFromInt(bpp));
    const panel_area = pw * ph;
    const util: u32 = if (panel_area > 1.0) @intFromFloat(@min(99.0, (total_pcb_area * 100.0) / panel_area)) else 0;

    const panels_req: u32 = (qty + bpp - 1) / bpp;
    const produced: u32 = panels_req * bpp;
    const stencil: []const u8 = if (pw <= 190.0 && ph <= 190.0) "370x470mm (JLCPCB Standard)" else "420x520mm (JLCPCB Large Array)";

    return SmtPanelPlan{
        board_name: bname,
        board_w_mm: bw,
        board_h_mm: bh,
        is_circular: design.is_circular,
        chamfer_mm: design.corner_chamfer_mm,
        depanel: depanel,
        kerf_mm: kerf,
        rail_mm: rail,
        cols: cols,
        rows: rows,
        boards_per_panel: bpp,
        panel_w_mm: pw,
        panel_h_mm: ph,
        fr4_utilization_pct: util,
        target_qty: qty,
        panels_required: panels_req,
        total_boards_produced: produced,
        stencil_spec: stencil,
    };
}

pub fn computeCedaPanelPlan(alloc: std.mem.Allocator, dsl_source: []const u8, target_qty: u32): SmtPanelPlan!PanelizeError {
    let design = parseCircuitDsl(alloc, dsl_source) catch return PanelizeError.DslParseError;
    defer design.~init();
    return computeSmtPanelPlan(alloc, &design, target_qty);
}
