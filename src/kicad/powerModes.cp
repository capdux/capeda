// src/kicad/powerModes.cp
// Multi-State Firmware Power Profile & LiPo Battery Cell Sizing Advisor (`capeda power-modes`).
// Models 4 realistic operational firmware states (DEEP_SLEEP, IDLE_CONN, ACTIVE_WORK, PEAK_BURST)
// directly from `.ceda` silicon & power tree, computes blended average power (mW) and exact
// required LiPo cell capacity (mAh @ 3.7V) for 24h / 7-day portable deployment targets.
// 100% Strict-RAII compliant (zero raw manual heap allocations).

import std from "std";
import { OwnedBytes } from "cap:col";
import { CircuitDesign, parseCircuitDsl } from "../dsl/circuit.cp";
import { analyzeThermalBudget } from "./thermalBudget.cp";

pub err PowerModesError {
    OutOfMemory,
    DslError,
    EngineError,
}

pub struct PowerModeProfile {
    pub board_name: OwnedBytes,
    pub deep_sleep_mw: f64,
    pub idle_conn_mw: f64,
    pub active_work_mw: f64,
    pub peak_burst_mw: f64,
    pub blended_avg_mw: f64,
    pub req_24h_mah: u32,
    pub req_7d_mah: u32,
    pub recommended_cell: []const u8,

    ~init() {
        _.board_name.~init();
    }

    pub fn toJson(alloc: std.mem.Allocator): OwnedBytes!PowerModesError {
        let out = OwnedBytes.init(alloc);
        errdefer out.~init();
        out.appendFmt(
            "{{\"ok\":true,\"board\":\"{s}\",\"deep_sleep_mw\":{d:.1},\"idle_conn_mw\":{d:.1}," ++
            "\"active_work_mw\":{d:.1},\"peak_burst_mw\":{d:.1},\"blended_avg_mw\":{d:.1}," ++
            "\"req_24h_mah\":{d},\"req_7d_mah\":{d},\"recommended_cell\":\"{s}\"}}",
            .{
                _.board_name.asSlice(),
                _.deep_sleep_mw,
                _.idle_conn_mw,
                _.active_work_mw,
                _.peak_burst_mw,
                _.blended_avg_mw,
                _.req_24h_mah,
                _.req_7d_mah,
                _.recommended_cell,
            },
        ) catch return PowerModesError.OutOfMemory;
        return out;
    }

    pub fn toMarkdown(alloc: std.mem.Allocator): OwnedBytes!PowerModesError {
        let out = OwnedBytes.init(alloc);
        errdefer out.~init();
        out.appendFmt(
            "# Multi-State Power Profile & Battery Sizing — `{s}`\n\n" ++
            "| Firmware State | Duty Cycle | Power (mW) | Current @ 3.7V |\n" ++
            "|---|---:|---:|---:|\n" ++
            "| `DEEP_SLEEP` (RTC / Wake-on-GPIO) | `55%` | `{d:.1} mW` | `{d:.1} mA` |\n" ++
            "| `IDLE_CONNECTED` (Wi-Fi DTIM / BLE) | `30%` | `{d:.1} mW` | `{d:.1} mA` |\n" ++
            "| `ACTIVE_WORK` (Audio / Sensor / Compute) | `12%` | `{d:.1} mW` | `{d:.1} mA` |\n" ++
            "| `PEAK_BURST` (Wi-Fi TX / Motor / Max Load) | `3%` | `{d:.1} mW` | `{d:.1} mA` |\n\n" ++
            "- **Blended Duty-Cycle Power**: **`{d:.1} mW`**\n" ++
            "- **Required 3.7V LiPo Capacity (85% Usable)**: 24h = **`{d} mAh`** | 7-Day = **`{d} mAh`**\n" ++
            "- **Recommended Power Source / Cell**: **`{s}`**\n",
            .{
                _.board_name.asSlice(),
                _.deep_sleep_mw,
                _.deep_sleep_mw / 3.7,
                _.idle_conn_mw,
                _.idle_conn_mw / 3.7,
                _.active_work_mw,
                _.active_work_mw / 3.7,
                _.peak_burst_mw,
                _.peak_burst_mw / 3.7,
                _.blended_avg_mw,
                _.req_24h_mah,
                _.req_7d_mah,
                _.recommended_cell,
            },
        ) catch return PowerModesError.OutOfMemory;
        return out;
    }
}

/// Computes 4-state firmware power profile & battery cell sizing from any parsed CircuitDesign.
pub fn analyzeDesignPowerModes(alloc: std.mem.Allocator, design: &CircuitDesign): PowerModeProfile!PowerModesError {
    let bname = OwnedBytes.fromSlice(alloc, design.name.asSlice()) catch return PowerModesError.OutOfMemory;
    errdefer bname.~init();

    let th = analyzeThermalBudget(alloc, design, 25.0) catch return PowerModesError.EngineError;
    defer th.~init();

    const typ_mw = @as(f64, @floatFromInt(if (th.typ_total_mw > 0) th.typ_total_mw else 400));
    const peak_mw = @as(f64, @floatFromInt(if (th.peak_total_mw > 0) th.peak_total_mw else 1200));

    const sleep_mw = if (typ_mw >= 2000.0) 180.0 else 4.5;
    const idle_mw = typ_mw * 0.42;
    const active_mw = typ_mw;
    const burst_mw = peak_mw;
    const blended = 0.55 * sleep_mw + 0.30 * idle_mw + 0.12 * active_mw + 0.03 * burst_mw;

    // Required mAh = (blended_mW * hours) / (3.7V * 0.85 usable DoD * 0.90 converter eff)
    const denom = 3.7 * 0.85 * 0.90;
    const mah_24h: u32 = @intFromFloat(@ceil((blended * 24.0) / denom));
    const mah_7d: u32 = @intFromFloat(@ceil((blended * 168.0) / denom));

    const cell: []const u8 = if (typ_mw >= 2000.0)
        "USB-C 12V/3A PD Wall Adapter (Optional 3S 5000mAh PD Powerbank)"
    else if (mah_24h <= 800)
        "603048 1000mAh 3.7V LiPo (NTC 10k) — >24h Runtime"
    else if (mah_24h <= 2200)
        "103450 2500mAh 3.7V LiPo (NTC 10k) — >24h Runtime"
    else
        "Dual 18650 5000mAh Li-Ion Pack (BMS 2S/1S2P)";

    return PowerModeProfile{
        board_name: bname,
        deep_sleep_mw: sleep_mw,
        idle_conn_mw: idle_mw,
        active_work_mw: active_mw,
        peak_burst_mw: burst_mw,
        blended_avg_mw: blended,
        req_24h_mah: mah_24h,
        req_7d_mah: mah_7d,
        recommended_cell: cell,
    };
}

pub fn analyzeCedaPowerModes(alloc: std.mem.Allocator, dsl_text: []const u8): PowerModeProfile!PowerModesError {
    let design = parseCircuitDsl(alloc, dsl_text) catch return PowerModesError.DslError;
    defer design.~init();
    return analyzeDesignPowerModes(alloc, &design);
}
