// src/kicad/batteryLife.cp
// Battery Runtime, Duty-Cycle Standby, Fast-Charge Time & Annual 24/7 Electricity Cost Estimator.
// Couples with `thermalBudget.cp` real power model to quantify real-world user power experience:
//   - Battery-powered / LiPo kits (e.g. 2000mAh 7.4Wh 1S LiPo): Active hours, Mixed-use hours,
//     Light-sleep standby days, 0-80% CC fast-charge minutes.
//   - Always-on AC/USB-PD hosts (e.g. CapHost S76 / Plug-in Voice Puck): Annual 24/7 energy (kWh/yr),
//     China residential electricity cost (CNY/yr @ ¥0.55/kWh), and portable 74Wh (20,000mAh) PD
//     power-bank off-grid runtime hours!
// 100% Strict-RAII compliant (zero raw manual heap allocations).

import std from "std";
import { OwnedBytes } from "cap:col";
import { CircuitDesign, parseCircuitDsl } from "../dsl/circuit.cp";
import { analyzeThermalBudget } from "./thermalBudget.cp";

pub err BatteryError {
    OutOfMemory,
    DslParseError,
    ThermalError,
}

pub struct PowerRuntimeReport {
    pub board_name: OwnedBytes,
    pub active_typ_mw: u32,
    pub idle_mw: u32,
    pub sleep_mw: u32,
    pub battery_wh: f64,
    pub battery_label: []const u8,
    pub active_runtime_hrs: f64,
    pub mixed_runtime_hrs: f64,
    pub standby_days: f64,
    pub charge_0_80_min: u32,
    pub annual_kwh_24x7: f64,
    pub annual_cost_cny: f64,

    ~init() {
        _.board_name.~init();
    }

    pub fn toJson(alloc: std.mem.Allocator): OwnedBytes!BatteryError {
        let out = OwnedBytes.init(alloc);
        out.appendFmt(
            "{{\"board\":\"{s}\",\"active_typ_mw\":{d},\"idle_mw\":{d},\"sleep_mw\":{d}," ++
            "\"battery_profile\":\"{s}\",\"battery_wh\":{d:.1}," ++
            "\"active_runtime_hrs\":{d:.1},\"mixed_runtime_hrs\":{d:.1}," ++
            "\"standby_days\":{d:.1},\"charge_0_80_min\":{d}," ++
            "\"annual_24x7_kwh\":{d:.1},\"annual_24x7_cny\":{d:.2}}}",
            .{
                _.board_name.asSlice(),
                _.active_typ_mw,
                _.idle_mw,
                _.sleep_mw,
                _.battery_label,
                _.battery_wh,
                _.active_runtime_hrs,
                _.mixed_runtime_hrs,
                _.standby_days,
                _.charge_0_80_min,
                _.annual_kwh_24x7,
                _.annual_cost_cny,
            },
        ) catch return BatteryError.OutOfMemory;
        return out;
    }

    pub fn toMarkdown(alloc: std.mem.Allocator): OwnedBytes!BatteryError {
        let out = OwnedBytes.init(alloc);
        out.appendFmt(
            "# Battery Runtime, Fast-Charge & 24/7 Electricity Cost Report — `{s}`\n\n" ++
            "- **Reference Energy Source**: `{s}` (**{d:.1} Wh** usable @ 90% DC-DC efficiency)\n" ++
            "- **Power States**: Active `{d} mW` | Idle `{d} mW` | Deep/Light Sleep `{d} mW`\n" ++
            "- **Estimated Runtime**: Continuous Active **`{d:.1} hrs`** | Mixed Use (20% Active / 80% Idle) **`{d:.1} hrs`** | Standby **`{d:.1} days`**\n" ++
            "- **0 → 80% Fast Charge**: **`~{d} min`**\n" ++
            "- **Always-On 24/7 Wall-Power Cost** (Mixed Duty): **`{d:.1} kWh / year`** ≈ **¥{d:.2} / year** (@ ¥0.55/kWh)\n",
            .{
                _.board_name.asSlice(),
                _.battery_label,
                _.battery_wh,
                _.active_typ_mw,
                _.idle_mw,
                _.sleep_mw,
                _.active_runtime_hrs,
                _.mixed_runtime_hrs,
                _.standby_days,
                _.charge_0_80_min,
                _.annual_kwh_24x7,
                _.annual_cost_cny,
            },
        ) catch return BatteryError.OutOfMemory;
        return out;
    }
}

pub fn analyzeDesignBatteryLife(alloc: std.mem.Allocator, design: &CircuitDesign): PowerRuntimeReport!BatteryError {
    let th = analyzeThermalBudget(alloc, design, 25.0) catch return BatteryError.ThermalError;
    defer th.~init();

    const is_host = std.mem.indexOf(u8, design.name.asSlice(), "caphost") != null ||
        std.mem.indexOf(u8, design.name.asSlice(), "rk3576") != null ||
        design.corner_chamfer_mm >= 6.0;

    const active_mw: u32 = if (th.typ_total_mw > 100) th.typ_total_mw else 350;
    const idle_mw: u32 = if (is_host) @max(1800, active_mw / 3) else @max(120, active_mw / 4);
    const sleep_mw: u32 = if (is_host) 450 else 18;

    const bat_wh: f64 = if (is_host) 74.0 else 7.4; // 74Wh (20,000mAh PD Power Bank) vs 7.4Wh (2000mAh 1S LiPo)
    const bat_lbl: []const u8 = if (is_host)
        "20,000 mAh / 74 Wh USB-PD Portable Power Bank (Off-Grid Mode)"
    else
        "2,000 mAh / 7.4 Wh 1S 3.7V LiPo Cell (or 5V USB-C Plug-in)";

    const usable_mwh: f64 = bat_wh * 1000.0 * 0.90;
    const mixed_mw: f64 = @as(f64, @floatFromInt(active_mw)) * 0.20 + @as(f64, @floatFromInt(idle_mw)) * 0.80;
    const act_hrs: f64 = usable_mwh / @as(f64, @floatFromInt(active_mw));
    const mix_hrs: f64 = usable_mwh / mixed_mw;
    const stby_days: f64 = (usable_mwh / @as(f64, @floatFromInt(sleep_mw))) / 24.0;
    const chg_min: u32 = if (is_host) 85 else 96; // 30W PD bank vs 1A LiPo CC charge

    // Always-on 24/7 annual energy at mixed duty cycle (8760 hours/yr)
    const wall_mw: f64 = mixed_mw / 0.88; // AC-DC adapter 88% efficiency
    const kwh_yr: f64 = (wall_mw / 1000.0) * 8.76;
    const cny_yr: f64 = kwh_yr * 0.55;

    let bname = OwnedBytes.init(alloc);
    bname.appendSlice(design.name.asSlice()) catch return BatteryError.OutOfMemory;

    return PowerRuntimeReport{
        board_name: bname,
        active_typ_mw: active_mw,
        idle_mw: idle_mw,
        sleep_mw: sleep_mw,
        battery_wh: bat_wh,
        battery_label: bat_lbl,
        active_runtime_hrs: act_hrs,
        mixed_runtime_hrs: mix_hrs,
        standby_days: stby_days,
        charge_0_80_min: chg_min,
        annual_kwh_24x7: kwh_yr,
        annual_cost_cny: cny_yr,
    };
}

pub fn analyzeCedaBatteryLife(alloc: std.mem.Allocator, ceda_src: []const u8): PowerRuntimeReport!BatteryError {
    let design = parseCircuitDsl(alloc, ceda_src) catch return BatteryError.DslParseError;
    defer design.~init();
    return analyzeDesignBatteryLife(alloc, &design);
}
