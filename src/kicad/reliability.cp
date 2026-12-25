// src/kicad/reliability.cp
// Hardware Reliability, Telcordia SR-332 FIT & Arrhenius Thermal-Accelerated MTBF Predictor.
// Couples directly with `thermalBudget.cp` (steady-state case & SoC junction temperatures at 25C
// and 40C ambient) and scans every component category in `.ceda` (SoC/MCU, Buck/LDO PMIC, Audio/PHY,
// MLCC capacitors, resistors, ESD/TVS diodes, mechanical switches & connectors) to compute:
//   - Total board Failure-In-Time rate (FIT = failures per 10^9 device-hours)
//   - 25C room & 40C summer MTBF (hours & continuous 24/7 years)
//   - Annualized Failure Rate (AFR %) & recommended Group Buy 3-year warranty spare reserve (%)
// 100% Strict-RAII compliant (zero raw manual heap allocations).

import std from "std";
import { OwnedBytes } from "cap:col";
import { CircuitDesign, parseCircuitDsl } from "../dsl/circuit.cp";
import { analyzeThermalBudget } from "./thermalBudget.cp";

pub err ReliabilityError {
    OutOfMemory,
    DslParseError,
    ThermalError,
}

pub struct ReliabilityReport {
    pub board_name: OwnedBytes,
    pub component_count: u32,
    pub active_ic_count: u32,
    pub passive_count: u32,
    pub connector_sw_count: u32,
    pub tj_25c_ambient_c: f64,
    pub tj_40c_ambient_c: f64,
    pub total_fit_25c: f64,
    pub total_fit_40c: f64,
    pub mtbf_25c_hours: u64,
    pub mtbf_40c_hours: u64,
    pub mtbf_25c_years: f64,
    pub mtbf_40c_years: f64,
    pub afr_25c_pct: f64,
    pub warranty_3yr_reserve_pct: f64,
    pub grade_pass: bool,

    ~init() {
        _.board_name.~init();
    }

    pub fn toJson(alloc: std.mem.Allocator): OwnedBytes!ReliabilityError {
        let out = OwnedBytes.init(alloc);
        const ok_s: []const u8 = if (_.grade_pass) "true" else "false";
        out.appendFmt(
            "{{\"board\":\"{s}\",\"grade_pass\":{s},\"components\":{d},\"active_ics\":{d}," ++
            "\"passives\":{d},\"connectors_switches\":{d}," ++
            "\"tj_25c_c\":{d:.1},\"tj_40c_c\":{d:.1}," ++
            "\"fit_25c\":{d:.1},\"fit_40c\":{d:.1}," ++
            "\"mtbf_25c_hours\":{d},\"mtbf_40c_hours\":{d}," ++
            "\"mtbf_25c_years\":{d:.1},\"mtbf_40c_years\":{d:.1}," ++
            "\"afr_25c_pct\":{d:.2},\"warranty_3yr_reserve_pct\":{d:.2}}}",
            .{
                _.board_name.asSlice(),
                ok_s,
                _.component_count,
                _.active_ic_count,
                _.passive_count,
                _.connector_sw_count,
                _.tj_25c_ambient_c,
                _.tj_40c_ambient_c,
                _.total_fit_25c,
                _.total_fit_40c,
                _.mtbf_25c_hours,
                _.mtbf_40c_hours,
                _.mtbf_25c_years,
                _.mtbf_40c_years,
                _.afr_25c_pct,
                _.warranty_3yr_reserve_pct,
            },
        ) catch return ReliabilityError.OutOfMemory;
        return out;
    }

    pub fn toMarkdown(alloc: std.mem.Allocator): OwnedBytes!ReliabilityError {
        let out = OwnedBytes.init(alloc);
        const verdict: []const u8 = if (_.grade_pass) "INDUSTRIAL_24X7_READY (MTBF >= 100,000 hrs @ 25°C)" else "REVIEW_THERMAL_DERATING (MTBF < 100,000 hrs)";
        out.appendFmt(
            "# Telcordia SR-332 & Arrhenius Reliability / MTBF Prediction — `{s}`\n\n" ++
            "- **Reliability Verdict**: **`{s}`**\n" ++
            "- **BOM Mix**: **{d} Total Parts** (`{d}` Active ICs/SoCs | `{d}` Passives/MLCCs | `{d}` Connectors/Switches)\n" ++
            "- **25°C Living-Room Continuous (24/7)**: `Tj ≈ {d:.1}°C` → **{d:.1} FIT** → **MTBF {d} hrs ({d:.1} years)** | AFR `{d:.2}%/yr`\n" ++
            "- **40°C Summer Worst-Case (24/7)**: `Tj ≈ {d:.1}°C` → **{d:.1} FIT** → **MTBF {d} hrs ({d:.1} years)**\n" ++
            "- **Recommended Group Buy 3-Year Warranty Spare Reserve**: **`{d:.2}%`** (min 2% safety buffer for 100-unit batch)\n\n" ++
            "| Reliability Metric | 25°C Typical | 40°C Summer | Industrial Gate |\n" ++
            "|---|---:|---:|---|\n" ++
            "| Steady-State SoC Junction Temp (`Tj`) | {d:.1} °C | {d:.1} °C | ≤ 85.0 °C |\n" ++
            "| Board Failure Rate (Telcordia SR-332) | {d:.1} FIT | {d:.1} FIT | ≤ 10,000 FIT |\n" ++
            "| Predicted MTBF (Continuous 24/7) | {d:.1} yrs | {d:.1} yrs | ≥ 11.4 yrs (100k hrs) |\n",
            .{
                _.board_name.asSlice(),
                verdict,
                _.component_count,
                _.active_ic_count,
                _.passive_count,
                _.connector_sw_count,
                _.tj_25c_ambient_c,
                _.total_fit_25c,
                _.mtbf_25c_hours,
                _.mtbf_25c_years,
                _.afr_25c_pct,
                _.tj_40c_ambient_c,
                _.total_fit_40c,
                _.mtbf_40c_hours,
                _.mtbf_40c_years,
                _.warranty_3yr_reserve_pct,
                _.tj_25c_ambient_c,
                _.tj_40c_ambient_c,
                _.total_fit_25c,
                _.total_fit_40c,
                _.mtbf_25c_years,
                _.mtbf_40c_years,
            },
        ) catch return ReliabilityError.OutOfMemory;
        return out;
    }
}

/// Arrhenius acceleration factor relative to 40°C reference (Ea = 0.7 eV for silicon, 0.4 eV for passives).
fn arrheniusFactor(temp_c: f64, ea_ev: f64): f64 {
    const k_b: f64 = 8.617333e-5; // Boltzmann constant in eV/K
    const t_ref: f64 = 273.15 + 40.0;
    const t_op: f64 = 273.15 + temp_c;
    const exponent = (ea_ev / k_b) * ((1.0 / t_ref) - (1.0 / t_op));
    return @exp(exponent);
}

fn hasSub(hay: []const u8, needle: []const u8): bool {
    return std.mem.indexOf(u8, hay, needle) != null;
}

pub fn analyzeDesignReliability(alloc: std.mem.Allocator, design: &CircuitDesign): ReliabilityReport!ReliabilityError {
    let th25 = analyzeThermalBudget(alloc, design, 25.0) catch return ReliabilityError.ThermalError;
    defer th25.~init();
    let th40 = analyzeThermalBudget(alloc, design, 40.0) catch return ReliabilityError.ThermalError;
    defer th40.~init();

    let active_cnt: u32 = 0;
    let passive_cnt: u32 = 0;
    let conn_cnt: u32 = 0;
    let base_ic_fit: f64 = 0.0;
    let base_passive_fit: f64 = 0.0;
    let base_conn_fit: f64 = 0.0;

    let i: usize = 0;
    while (i < design.components.length()) : (i += 1) {
        const pid = design.compPartIdAt(i);
        const cref = design.compRefAt(i);
        if (hasSub(pid, "Connector") || hasSub(pid, "Switch") || hasSub(pid, "Touch") ||
            (cref.len > 0 && (cref[0] == 'J' || cref[0] == 'S'))) {
            conn_cnt += 1;
            base_conn_fit += 12.0;
        } else if (hasSub(pid, "Device:R") || hasSub(pid, "Device:C") || hasSub(pid, "Device:L") ||
            (cref.len > 0 && (cref[0] == 'R' || cref[0] == 'C' || cref[0] == 'L'))) {
            passive_cnt += 1;
            base_passive_fit += if (cref.len > 0 && cref[0] == 'C') 2.5 else 1.2;
        } else {
            active_cnt += 1;
            if (hasSub(pid, "RK3576") || hasSub(pid, "ESP32")) {
                base_ic_fit += 65.0;
            } else if (hasSub(pid, "Buck") || hasSub(pid, "TPS565") || hasSub(pid, "PMIC") || hasSub(pid, "BQ256")) {
                base_ic_fit += 42.0;
            } else {
                base_ic_fit += 24.0;
            }
        }
    }

    // PCB + solder joint baseline (IPC-A-610 Class 2, 4-layer ENIG)
    const pcb_base_fit: f64 = 18.0 + @as(f64, @floatFromInt(design.components.length())) * 0.4;

    const af_ic_25 = arrheniusFactor(th25.est_soc_tj_typ_c, 0.70);
    const af_pa_25 = arrheniusFactor(th25.est_case_temp_typ_c, 0.40);
    const fit_25 = base_ic_fit * af_ic_25 + base_passive_fit * af_pa_25 + base_conn_fit + pcb_base_fit;

    const af_ic_40 = arrheniusFactor(th40.est_soc_tj_typ_c, 0.70);
    const af_pa_40 = arrheniusFactor(th40.est_case_temp_typ_c, 0.40);
    const fit_40 = base_ic_fit * af_ic_40 + base_passive_fit * af_pa_40 + base_conn_fit + pcb_base_fit;

    const mtbf_25_h: u64 = if (fit_25 > 1.0) @intFromFloat(1.0e9 / fit_25) else 10000000;
    const mtbf_40_h: u64 = if (fit_40 > 1.0) @intFromFloat(1.0e9 / fit_40) else 10000000;
    const mtbf_25_y: f64 = @as(f64, @floatFromInt(mtbf_25_h)) / 8760.0;
    const mtbf_40_y: f64 = @as(f64, @floatFromInt(mtbf_40_h)) / 8760.0;
    const afr_25: f64 = (fit_25 * 8760.0 / 1.0e9) * 100.0;
    const raw_3yr = afr_25 * 3.0;
    const reserve_3yr: f64 = if (raw_3yr < 2.0) 2.0 else raw_3yr;

    let bname = OwnedBytes.init(alloc);
    bname.appendSlice(design.name.asSlice()) catch return ReliabilityError.OutOfMemory;

    return ReliabilityReport{
        board_name: bname,
        component_count: @intCast(design.components.length()),
        active_ic_count: active_cnt,
        passive_count: passive_cnt,
        connector_sw_count: conn_cnt,
        tj_25c_ambient_c: th25.est_soc_tj_typ_c,
        tj_40c_ambient_c: th40.est_soc_tj_typ_c,
        total_fit_25c: fit_25,
        total_fit_40c: fit_40,
        mtbf_25c_hours: mtbf_25_h,
        mtbf_40c_hours: mtbf_40_h,
        mtbf_25c_years: mtbf_25_y,
        mtbf_40c_years: mtbf_40_y,
        afr_25c_pct: afr_25,
        warranty_3yr_reserve_pct: reserve_3yr,
        grade_pass: mtbf_25_h >= 100000 && th25.soc_thermal_pass && th25.all_rails_pass,
    };
}

pub fn analyzeCedaReliability(alloc: std.mem.Allocator, ceda_src: []const u8): ReliabilityReport!ReliabilityError {
    let design = parseCircuitDsl(alloc, ceda_src) catch return ReliabilityError.DslParseError;
    defer design.~init();
    return analyzeDesignReliability(alloc, &design);
}
