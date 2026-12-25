// src/kicad/thermalBudget.cp
// Hardware Power-Tree Current Margin & Passive Aluminum Enclosure Thermal Analyzer:
// Audits any `.ceda` CircuitDesign for:
//   1. Per-component typical & peak power consumption (mW) and rail current draw (mA)
//   2. Upstream Buck/LDO regulator load margin (flags any rail exceeding 85% rated current!)
//   3. Steady-state passive CNC aluminum enclosure surface temperature (IEC 62368-1 <= 48 C touch limit)
//      and SoC junction temperature estimate via thermal interface pad (`T_j <= 85 C` no-throttle limit)
// 100% Strict-RAII compliant (zero raw manual heap allocations).

import std from "std";
import { OwnedBytes, ManagedVec } from "cap:col";
import { CircuitDesign, parseCircuitDsl } from "../dsl/circuit.cp";

pub err ThermalError {
    OutOfMemory,
    DslParseError,
}

pub struct RailPowerSummary {
    pub rail_name: []const u8,
    pub voltage_mv: u32,
    pub regulator_name: []const u8,
    pub rated_ma: u32,
    pub typ_ma: u32,
    pub peak_ma: u32,
    pub load_pct: u32,
    pub margin_pass: bool,
}

pub struct ThermalBudgetReport {
    pub board_area_cm2: f64,
    pub enclosure_area_cm2: f64,
    pub ambient_c: f64,
    pub typ_total_mw: u32,
    pub peak_total_mw: u32,
    pub reg_loss_mw: u32,
    pub soc_typ_mw: u32,
    pub est_case_temp_typ_c: f64,
    pub est_case_temp_peak_c: f64,
    pub est_soc_tj_typ_c: f64,
    pub est_soc_tj_peak_c: f64,
    pub iec62368_touch_pass: bool,
    pub soc_thermal_pass: bool,
    pub all_rails_pass: bool,
    pub rails: ManagedVec<RailPowerSummary>,

    pub static fn init(alloc: std.mem.Allocator): ThermalBudgetReport {
        return ThermalBudgetReport{
            board_area_cm2: 0.0,
            enclosure_area_cm2: 0.0,
            ambient_c: 25.0,
            typ_total_mw: 0,
            peak_total_mw: 0,
            reg_loss_mw: 0,
            soc_typ_mw: 0,
            est_case_temp_typ_c: 25.0,
            est_case_temp_peak_c: 25.0,
            est_soc_tj_typ_c: 25.0,
            est_soc_tj_peak_c: 25.0,
            iec62368_touch_pass: true,
            soc_thermal_pass: true,
            all_rails_pass: true,
            rails: ManagedVec<RailPowerSummary>.init(alloc),
        };
    }

    pub fn toJson(alloc: std.mem.Allocator, board_name: []const u8): OwnedBytes!ThermalError {
        let out = OwnedBytes.init(alloc);
        const touch_s: []const u8 = if (_.iec62368_touch_pass) "true" else "false";
        const tj_s: []const u8 = if (_.soc_thermal_pass) "true" else "false";
        const rails_s: []const u8 = if (_.all_rails_pass) "true" else "false";
        out.appendFmt(
            "{{\"board\":\"{s}\",\"ambient_c\":{d:.1},\"enclosure_area_cm2\":{d:.1},\"typ_total_mw\":{d},\"peak_total_mw\":{d},\"reg_loss_mw\":{d},\"est_case_temp_typ_c\":{d:.1},\"est_case_temp_peak_c\":{d:.1},\"est_soc_tj_typ_c\":{d:.1},\"est_soc_tj_peak_c\":{d:.1},\"iec62368_touch_pass\":{s},\"soc_thermal_pass\":{s},\"all_rails_pass\":{s},\"rails\":[",
            .{
                board_name, _.ambient_c, _.enclosure_area_cm2,
                _.typ_total_mw, _.peak_total_mw, _.reg_loss_mw,
                _.est_case_temp_typ_c, _.est_case_temp_peak_c,
                _.est_soc_tj_typ_c, _.est_soc_tj_peak_c,
                touch_s, tj_s, rails_s,
            },
        ) catch return ThermalError.OutOfMemory;

        let i: usize = 0;
        while (i < _.rails.length()) : (i += 1) {
            const r = _.rails.get(i) ?? continue;
            if (i > 0) out.appendSlice(",") catch return ThermalError.OutOfMemory;
            const ok_s: []const u8 = if (r.margin_pass) "true" else "false";
            out.appendFmt(
                "{{\"rail\":\"{s}\",\"voltage_mv\":{d},\"regulator\":\"{s}\",\"rated_ma\":{d},\"typ_ma\":{d},\"peak_ma\":{d},\"load_pct\":{d},\"pass\":{s}}}",
                .{ r.rail_name, r.voltage_mv, r.regulator_name, r.rated_ma, r.typ_ma, r.peak_ma, r.load_pct, ok_s },
            ) catch return ThermalError.OutOfMemory;
        }
        out.appendSlice("]}") catch return ThermalError.OutOfMemory;
        return out;
    }

    pub fn toMarkdown(alloc: std.mem.Allocator, board_name: []const u8): OwnedBytes!ThermalError {
        let out = OwnedBytes.init(alloc);
        const touch_badge: []const u8 = if (_.iec62368_touch_pass) "PASS (<= 48.0 C)" else "WARN (> 48.0 C)";
        const tj_badge: []const u8 = if (_.soc_thermal_pass) "PASS (<= 85.0 C)" else "THROTTLE RISK (> 85.0 C)";
        out.appendFmt(
            "# Power-Tree & Passive Thermal Audit — `{s}`\n\n" ++
            "- **Board / Aluminum Enclosure Dissipation Area**: {d:.1} cm^2 / {d:.1} cm^2 (Ambient {d:.1} C)\n" ++
            "- **Total System Power**: Typical **{d} mW** ({d:.2} W) | Peak **{d} mW** ({d:.2} W) | Regulator Loss {d} mW\n" ++
            "- **Steady-State CNC Case Surface Temp**: Typ **{d:.1} C** | Peak **{d:.1} C** — IEC 62368-1 Touch: **{s}**\n" ++
            "- **Estimated SoC Junction Temp (T_j)**: Typ **{d:.1} C** | Peak **{d:.1} C** — **{s}**\n\n",
            .{
                board_name, _.board_area_cm2, _.enclosure_area_cm2, _.ambient_c,
                _.typ_total_mw, @as(f64, @floatFromInt(_.typ_total_mw)) / 1000.0,
                _.peak_total_mw, @as(f64, @floatFromInt(_.peak_total_mw)) / 1000.0,
                _.reg_loss_mw,
                _.est_case_temp_typ_c, _.est_case_temp_peak_c, touch_badge,
                _.est_soc_tj_typ_c, _.est_soc_tj_peak_c, tj_badge,
            },
        ) catch return ThermalError.OutOfMemory;

        if (_.rails.length() > 0) {
            out.appendSlice("## Power Rail Current Margin\n\n| Rail | Regulator | Rated | Typ Load | Peak Load | Peak Util | Status |\n|---|---|---:|---:|---:|---:|---|\n") catch return ThermalError.OutOfMemory;
            let i: usize = 0;
            while (i < _.rails.length()) : (i += 1) {
                const r = _.rails.get(i) ?? continue;
                const st: []const u8 = if (r.margin_pass) "PASS" else "OVERLOAD";
                out.appendFmt(
                    "| `{s}` ({d}mV) | `{s}` | {d} mA | {d} mA | {d} mA | {d}% | {s} |\n",
                    .{ r.rail_name, r.voltage_mv, r.regulator_name, r.rated_ma, r.typ_ma, r.peak_ma, r.load_pct, st },
                ) catch return ThermalError.OutOfMemory;
            }
        }
        return out;
    }

    ~init() {
        _.rails.~init();
    }
}

fn hasSub(hay: []const u8, needle: []const u8): bool {
    return std.mem.indexOf(u8, hay, needle) != null;
}

/// Evaluates power-tree regulator current margins and passive aluminum enclosure steady-state thermals.
pub fn analyzeThermalBudget(alloc: std.mem.Allocator, design: &CircuitDesign, ambient_c: f64): ThermalBudgetReport!ThermalError {
    let rep = ThermalBudgetReport.init(alloc);
    rep.ambient_c = ambient_c;

    // 1. Compute PCB area & matching passive anodized aluminum enclosure convective+radiative surface area
    const pi: f64 = 3.14159265;
    if (design.is_circular) {
        const r_cm = (design.width_mm * 0.5) / 10.0;
        rep.board_area_cm2 = pi * r_cm * r_cm;
        // Ø76mm x 39mm cylindrical aluminum tube outer shell + top/bottom effective radiative area
        rep.enclosure_area_cm2 = pi * 7.6 * 3.9 + pi * 3.8 * 3.8 * 0.7;
    } else {
        rep.board_area_cm2 = (design.width_mm * design.height_mm) / 100.0;
        const side_cm = (design.width_mm + 8.0) / 10.0;
        const h_cm: f64 = 2.8;
        // CNC aluminum unibody (4 sides + bottom + top bezel conduction)
        rep.enclosure_area_cm2 = 4.0 * side_cm * h_cm + side_cm * side_cm * 1.35;
    }

    // 2. Scan components to tally rail loads (5V, 3.3V, TOP_3V3) and identify installed regulators
    let ma_5v_typ: u32 = 0;
    let ma_5v_peak: u32 = 0;
    let ma_3v3_typ: u32 = 0;
    let ma_3v3_peak: u32 = 0;
    let ma_top3v3_typ: u32 = 0;
    let ma_top3v3_peak: u32 = 0;
    let soc_typ_mw: u32 = 0;
    let soc_peak_mw: u32 = 0;

    let has_tps565201 = false;
    let has_tps54302 = false;
    let has_tlv62569 = false;
    let has_me6211 = false;
    let has_ch224 = false;

    let i: usize = 0;
    while (i < design.components.length()) : (i += 1) {
        const pid = design.compPartIdAt(i);
        const val = design.compValueAt(i);
        if (hasSub(pid, "TPS565201")) has_tps565201 = true;
        if (hasSub(pid, "TPS54302")) has_tps54302 = true;
        if (hasSub(pid, "TLV62569")) has_tlv62569 = true;
        if (hasSub(pid, "ME6211")) has_me6211 = true;
        if (hasSub(pid, "CH224")) has_ch224 = true;

        if (hasSub(pid, "RK3576")) {
            // RK3576 SOM (headless Claude Code / AGY + CapSurf steady-state): typ 2.3W, burst peak 5.2W on 5V rail
            ma_5v_typ += 460;
            ma_5v_peak += 1040;
            soc_typ_mw += 2300;
            soc_peak_mw += 5200;
        } else if (hasSub(pid, "ESP32-S31") || hasSub(pid, "ESP32-S3")) {
            // ESP32-S31 / S3 Wi-Fi 6 + audio DSP: typ 160mA, TX burst 380mA on 3.3V
            ma_3v3_typ += 160;
            ma_3v3_peak += 380;
            soc_typ_mw += 528;
            soc_peak_mw += 1254;
        } else if (hasSub(pid, "RTL8852BS")) {
            // Wi-Fi 6 2x2 MIMO + BT 5.4: typ 150mA, TX burst 450mA on 3.3V
            ma_3v3_typ += 150;
            ma_3v3_peak += 450;
        } else if (hasSub(pid, "M2_KeyM_2242")) {
            // NVMe SSD (steady-state ASPM L1.2 avg 140mA, sustained write burst 750mA on 3.3V)
            ma_3v3_typ += 140;
            ma_3v3_peak += 750;
        } else if (hasSub(pid, "NS4150") || hasSub(pid, "MAX98357")) {
            // 3W Class-D speaker amp on 5V (typ speech 120mA, peak 550mA)
            ma_5v_typ += 120;
            ma_5v_peak += 550;
        } else if (hasSub(pid, "ES7210") || hasSub(pid, "ES8311")) {
            ma_3v3_typ += 14;
            ma_3v3_peak += 22;
        } else if (hasSub(pid, "WS2812B")) {
            ma_5v_typ += 18;
            ma_5v_peak += 45;
        } else if (hasSub(pid, "MEMS") || hasSub(pid, "INMP441")) {
            ma_3v3_typ += 2;
            ma_3v3_peak += 3;
        } else if (hasSub(pid, "TTP223")) {
            ma_top3v3_typ += 1;
            ma_top3v3_peak += 2;
        } else if (hasSub(val, "USB-C-24P-HUB")) {
            // External USB-C dock allowance (internal board thermal excludes external dongle self-heat; power rail accounts 5V budget)
            ma_5v_typ += 150;
            ma_5v_peak += 500;
        } else if (hasSub(val, "USB-C-24P-CAM")) {
            ma_5v_typ += 220;
            ma_5v_peak += 450;
        }
    }

    // Account for 3.3V buck input current reflected back onto 5V rail (91% efficiency)
    const p_3v3_typ_mw: u32 = (ma_3v3_typ * 3300) / 1000;
    const p_3v3_peak_mw: u32 = (ma_3v3_peak * 3300) / 1000;
    if (has_tlv62569 && ma_3v3_peak > 0) {
        ma_5v_typ += (p_3v3_typ_mw * 100) / (91 * 5);
        ma_5v_peak += (p_3v3_peak_mw * 100) / (91 * 5);
    }

    // 3. Emit per-rail regulator margin rows
    if (has_tps565201) {
        const pct = (ma_5v_peak * 100) / 5000;
        const ok = pct <= 85;
        if (!ok) rep.all_rails_pass = false;
        rep.rails.push(RailPowerSummary{
            rail_name: "VSYS_5V",
            voltage_mv: 5069,
            regulator_name: "TPS565201 (5A Sync Buck)",
            rated_ma: 5000,
            typ_ma: ma_5v_typ,
            peak_ma: ma_5v_peak,
            load_pct: pct,
            margin_pass: ok,
        }) catch return ThermalError.OutOfMemory;
    } else if (has_tps54302) {
        const pct = (ma_5v_peak * 100) / 3000;
        const ok = pct <= 85;
        if (!ok) rep.all_rails_pass = false;
        rep.rails.push(RailPowerSummary{
            rail_name: "VSYS_5V",
            voltage_mv: 5066,
            regulator_name: "TPS54302 (3A Sync Buck)",
            rated_ma: 3000,
            typ_ma: ma_5v_typ,
            peak_ma: ma_5v_peak,
            load_pct: pct,
            margin_pass: ok,
        }) catch return ThermalError.OutOfMemory;
    } else if (ma_5v_peak > 0) {
        const pct = (ma_5v_peak * 100) / 2000;
        const ok = pct <= 85;
        if (!ok) rep.all_rails_pass = false;
        rep.rails.push(RailPowerSummary{
            rail_name: "VSYS_5V",
            voltage_mv: 5000,
            regulator_name: "USB-C 5V/2A Direct",
            rated_ma: 2000,
            typ_ma: ma_5v_typ,
            peak_ma: ma_5v_peak,
            load_pct: pct,
            margin_pass: ok,
        }) catch return ThermalError.OutOfMemory;
    }

    if (has_tlv62569) {
        const pct = (ma_3v3_peak * 100) / 2000;
        const ok = pct <= 85;
        if (!ok) rep.all_rails_pass = false;
        rep.rails.push(RailPowerSummary{
            rail_name: "VDD_3V3",
            voltage_mv: 3300,
            regulator_name: "TLV62569 (2A Sync Buck)",
            rated_ma: 2000,
            typ_ma: ma_3v3_typ,
            peak_ma: ma_3v3_peak,
            load_pct: pct,
            margin_pass: ok,
        }) catch return ThermalError.OutOfMemory;
    }

    if (has_me6211) {
        const m_typ = if (ma_top3v3_typ > 0) ma_top3v3_typ else 28;
        const m_pk = if (ma_top3v3_peak > 0) ma_top3v3_peak else 45;
        const pct = (m_pk * 100) / 300;
        const ok = pct <= 85;
        if (!ok) rep.all_rails_pass = false;
        rep.rails.push(RailPowerSummary{
            rail_name: "LDO_3V3",
            voltage_mv: 3300,
            regulator_name: "ME6211C33 (300mA LDO)",
            rated_ma: 300,
            typ_ma: m_typ,
            peak_ma: m_pk,
            load_pct: pct,
            margin_pass: ok,
        }) catch return ThermalError.OutOfMemory;
    }

    // 4. Compute board-internal dissipated thermal power (excluding external USB peripheral power)
    const ext_usb_typ_mw: u32 = if (has_ch224) 1850 else 0;
    const ext_usb_peak_mw: u32 = if (has_ch224) 4750 else 0;
    const raw_typ_mw: u32 = (ma_5v_typ * 5) + (if (!has_tlv62569) p_3v3_typ_mw else 0);
    const raw_peak_mw: u32 = (ma_5v_peak * 5) + (if (!has_tlv62569) p_3v3_peak_mw else 0);
    const board_typ_mw: u32 = if (raw_typ_mw > ext_usb_typ_mw) raw_typ_mw - ext_usb_typ_mw else raw_typ_mw;
    const board_peak_mw: u32 = if (raw_peak_mw > ext_usb_peak_mw) raw_peak_mw - ext_usb_peak_mw else raw_peak_mw;
    const reg_loss: u32 = (board_typ_mw * 9) / 100; // ~91% buck conversion efficiency

    rep.typ_total_mw = board_typ_mw + reg_loss;
    rep.peak_total_mw = board_peak_mw + (board_peak_mw * 9) / 100;
    rep.reg_loss_mw = reg_loss;
    rep.soc_typ_mw = soc_typ_mw;

    // 5. Passive dark-anodized CNC aluminum unibody (emissivity ~0.85, natural convection + radiation: h_eff = 12.5 W/m^2*K)
    const area_m2 = rep.enclosure_area_cm2 / 10000.0;
    const h_eff: f64 = 12.5;
    const r_case_amb = 1.0 / (h_eff * area_m2); // K/W
    const p_typ_w = @as(f64, @floatFromInt(rep.typ_total_mw)) / 1000.0;
    const p_peak_w = @as(f64, @floatFromInt(rep.peak_total_mw)) / 1000.0;

    rep.est_case_temp_typ_c = ambient_c + p_typ_w * r_case_amb;
    rep.est_case_temp_peak_c = ambient_c + p_peak_w * r_case_amb;

    // SoC thermal path via 3.0 W/m*K silicone pad (1.5mm thick, 4cm^2 contact -> R_jc+pad ~ 4.2 K/W)
    const r_soc_case: f64 = 4.2;
    rep.est_soc_tj_typ_c = rep.est_case_temp_typ_c + (@as(f64, @floatFromInt(soc_typ_mw)) / 1000.0) * r_soc_case;
    rep.est_soc_tj_peak_c = rep.est_case_temp_peak_c + (@as(f64, @floatFromInt(soc_peak_mw)) / 1000.0) * r_soc_case;

    // IEC 62368-1 metallic enclosure touch limit (48 C typical sustained) & SoC 85 C no-throttle gate
    rep.iec62368_touch_pass = rep.est_case_temp_typ_c <= 48.0;
    rep.soc_thermal_pass = rep.est_soc_tj_typ_c <= 85.0;

    return rep;
}

pub fn analyzeCedaThermal(alloc: std.mem.Allocator, dsl_source: []const u8, ambient_c: f64): ThermalBudgetReport!ThermalError {
    let design = parseCircuitDsl(alloc, dsl_source) catch return ThermalError.DslParseError;
    defer design.~init();
    return analyzeThermalBudget(alloc, &design, ambient_c);
}
