// src/kicad/stackup.cp
// JLCPCB 4-Layer Controlled-Impedance Stackup & Microstrip / Differential Pair Solver.
// Implements Wheeler / IPC-2141 / Wadell coupled microstrip closed-form models with
// binary-search width synthesis for 50-ohm RF, 85-ohm PCIe, 90-ohm USB, and 100-ohm HDMI.
// 100% Strict-RAII compliant (zero raw manual heap allocations).

import std from "std";
import { OwnedBytes } from "cap:col";

pub err StackupError {
    OutOfMemory,
    UnknownStackup,
}

pub struct StackupPreset {
    pub id: []const u8,
    pub description: []const u8,
    pub total_thickness_mm: f64,
    pub outer_copper_mm: f64, // e.g. 1 oz = 0.035 mm
    pub prepreg_h_mm: f64,    // Dielectric thickness F.Cu <-> In1.Cu GND
    pub er_prepreg: f64,      // Relative permittivity of prepreg at 1-5 GHz
    pub min_trace_mm: f64,    // Fab minimum trace width (mm)
    pub min_gap_mm: f64,      // Fab minimum trace spacing (mm)
}

pub struct ImpedanceResult {
    pub width_mm: f64,
    pub gap_mm: f64,
    pub z0_single_ohm: f64,
    pub zdiff_ohm: f64,
    pub er_eff: f64,
    pub delay_ps_per_mm: f64,
    pub fab_feasible: bool,
}

pub struct StackupSolution {
    pub preset: StackupPreset,
    pub rf_50_ohm: ImpedanceResult,
    pub pcie_85_ohm: ImpedanceResult,
    pub usb_90_ohm: ImpedanceResult,
    pub hdmi_100_ohm: ImpedanceResult,

    pub fn toJson(alloc: std.mem.Allocator): OwnedBytes!StackupError {
        let out = OwnedBytes.init(alloc);
        out.appendFmt(
            "{{\"stackup\":\"{s}\",\"thickness_mm\":{d:.2},\"prepreg_h_mm\":{d:.4},\"er\":{d:.2},\"copper_mm\":{d:.3}," ++
            "\"rf_50\":{{\"w_mm\":{d:.3},\"z0_ohm\":{d:.1},\"delay_ps_mm\":{d:.2},\"feasible\":{s}}}," ++
            "\"pcie_85\":{{\"w_mm\":{d:.3},\"gap_mm\":{d:.3},\"zdiff_ohm\":{d:.1},\"delay_ps_mm\":{d:.2},\"feasible\":{s}}}," ++
            "\"usb_90\":{{\"w_mm\":{d:.3},\"gap_mm\":{d:.3},\"zdiff_ohm\":{d:.1},\"delay_ps_mm\":{d:.2},\"feasible\":{s}}}," ++
            "\"hdmi_100\":{{\"w_mm\":{d:.3},\"gap_mm\":{d:.3},\"zdiff_ohm\":{d:.1},\"delay_ps_mm\":{d:.2},\"feasible\":{s}}}}}",
            .{
                _.preset.id, _.preset.total_thickness_mm, _.preset.prepreg_h_mm, _.preset.er_prepreg, _.preset.outer_copper_mm,
                _.rf_50_ohm.width_mm, _.rf_50_ohm.z0_single_ohm, _.rf_50_ohm.delay_ps_per_mm, boolStr(_.rf_50_ohm.fab_feasible),
                _.pcie_85_ohm.width_mm, _.pcie_85_ohm.gap_mm, _.pcie_85_ohm.zdiff_ohm, _.pcie_85_ohm.delay_ps_per_mm, boolStr(_.pcie_85_ohm.fab_feasible),
                _.usb_90_ohm.width_mm, _.usb_90_ohm.gap_mm, _.usb_90_ohm.zdiff_ohm, _.usb_90_ohm.delay_ps_per_mm, boolStr(_.usb_90_ohm.fab_feasible),
                _.hdmi_100_ohm.width_mm, _.hdmi_100_ohm.gap_mm, _.hdmi_100_ohm.zdiff_ohm, _.hdmi_100_ohm.delay_ps_per_mm, boolStr(_.hdmi_100_ohm.fab_feasible),
            },
        ) catch return StackupError.OutOfMemory;
        return out;
    }

    pub fn toMarkdown(alloc: std.mem.Allocator): OwnedBytes!StackupError {
        let out = OwnedBytes.init(alloc);
        out.appendFmt(
            "# JLCPCB 4-Layer Controlled-Impedance Stackup — `{s}`\n\n" ++
            "- **Stackup**: {s} ({d:.2} mm total, `F.Cu` 1 oz `{d:.3} mm` over `In1.Cu` GND, Prepreg `H = {d:.4} mm`, `Er = {d:.2}`)\n" ++
            "- **JLCPCB 4L Free Impedance Capability**: min trace `{d:.2} mm`, min gap `{d:.2} mm`\n\n" ++
            "| Standard | Target | Solved Width (W) | Diff Gap (S) | Calc Impedance | Prop Delay | JLCPCB DFM |\n" ++
            "|---|---|---:|---:|---:|---:|---|\n" ++
            "| **Wi-Fi 6 / BT RF / Clock** | 50 Ω SE | `{d:.3} mm` | — | {d:.1} Ω | {d:.2} ps/mm | {s} |\n" ++
            "| **PCIe Gen2/3 (NVMe)** | 85 Ω Diff | `{d:.3} mm` | `{d:.3} mm` | {d:.1} Ω | {d:.2} ps/mm | {s} |\n" ++
            "| **USB 2.0 / 3.2 Gen1** | 90 Ω Diff | `{d:.3} mm` | `{d:.3} mm` | {d:.1} Ω | {d:.2} ps/mm | {s} |\n" ++
            "| **HDMI 2.1 TMDS** | 100 Ω Diff | `{d:.3} mm` | `{d:.3} mm` | {d:.1} Ω | {d:.2} ps/mm | {s} |\n",
            .{
                _.preset.id, _.preset.description, _.preset.total_thickness_mm, _.preset.outer_copper_mm,
                _.preset.prepreg_h_mm, _.preset.er_prepreg, _.preset.min_trace_mm, _.preset.min_gap_mm,
                _.rf_50_ohm.width_mm, _.rf_50_ohm.z0_single_ohm, _.rf_50_ohm.delay_ps_per_mm, passStr(_.rf_50_ohm.fab_feasible),
                _.pcie_85_ohm.width_mm, _.pcie_85_ohm.gap_mm, _.pcie_85_ohm.zdiff_ohm, _.pcie_85_ohm.delay_ps_per_mm, passStr(_.pcie_85_ohm.fab_feasible),
                _.usb_90_ohm.width_mm, _.usb_90_ohm.gap_mm, _.usb_90_ohm.zdiff_ohm, _.usb_90_ohm.delay_ps_per_mm, passStr(_.usb_90_ohm.fab_feasible),
                _.hdmi_100_ohm.width_mm, _.hdmi_100_ohm.gap_mm, _.hdmi_100_ohm.zdiff_ohm, _.hdmi_100_ohm.delay_ps_per_mm, passStr(_.hdmi_100_ohm.fab_feasible),
            },
        ) catch return StackupError.OutOfMemory;
        return out;
    }
}

fn boolStr(b: bool): []const u8 {
    return if (b) "true" else "false";
}

fn passStr(b: bool): []const u8 {
    return if (b) "PASS" else "TOO_NARROW";
}

/// Returns official JLCPCB 4-layer production impedance-controlled stackup parameters.
pub fn lookupJlcpcbStackup(name: []const u8): StackupPreset!StackupError {
    if (std.mem.eql(u8, name, "JLC04161H-7628") || std.mem.eql(u8, name, "7628") || name.len == 0) {
        return StackupPreset{
            id: "JLC04161H-7628",
            description: "JLCPCB Standard 1.6mm 4-Layer 7628 Prepreg (Free Impedance Control)",
            total_thickness_mm: 1.60,
            outer_copper_mm: 0.035,
            prepreg_h_mm: 0.2104,
            er_prepreg: 4.40,
            min_trace_mm: 0.09,
            min_gap_mm: 0.09,
        };
    }
    if (std.mem.eql(u8, name, "JLC04161H-3313") || std.mem.eql(u8, name, "3313")) {
        return StackupPreset{
            id: "JLC04161H-3313",
            description: "JLCPCB Fine-Pitch 1.6mm 4-Layer 3313 Prepreg (Tight 50/90/100-ohm Routing)",
            total_thickness_mm: 1.60,
            outer_copper_mm: 0.035,
            prepreg_h_mm: 0.0994,
            er_prepreg: 4.05,
            min_trace_mm: 0.09,
            min_gap_mm: 0.09,
        };
    }
    if (std.mem.eql(u8, name, "JLC04121H-3313") || std.mem.eql(u8, name, "1.2mm-3313")) {
        return StackupPreset{
            id: "JLC04121H-3313",
            description: "JLCPCB Compact 1.2mm 4-Layer 3313 Prepreg (Ultra-Thin Mobile / Puck)",
            total_thickness_mm: 1.20,
            outer_copper_mm: 0.035,
            prepreg_h_mm: 0.0994,
            er_prepreg: 4.05,
            min_trace_mm: 0.09,
            min_gap_mm: 0.09,
        };
    }
    return StackupError.UnknownStackup;
}

/// Computes single-ended & edge-coupled differential microstrip impedance over solid In1.Cu GND.
/// Uses IPC-2141 / Hammerstad-Jensen effective permittivity and exponential coupling factor.
pub fn computeMicrostripImpedance(preset: StackupPreset, width_mm: f64, gap_mm: f64): ImpedanceResult {
    const h = preset.prepreg_h_mm;
    const t = preset.outer_copper_mm;
    const er = preset.er_prepreg;
    const w = if (width_mm < 0.02) 0.02 else width_mm;

    // Effective trace width accounting for finite copper thickness `t` (IPC-2141 / Wheeler)
    const w_eff = w + (t / 3.14159265) * @log(1.0 + (4.0 * 2.718281828 * h) / (t * (1.0 / (w / h + 1.1) + 1.0)));
    const u = w_eff / h;

    // Hammerstad-Jensen effective dielectric constant
    const er_eff = (er + 1.0) * 0.5 + ((er - 1.0) * 0.5) / @sqrt(1.0 + 12.0 / u);

    // Microstrip single-ended characteristic impedance Z0 (Ohms)
    const z0 = if (u <= 1.0)
        (60.0 / @sqrt(er_eff)) * @log(8.0 / u + 0.25 * u)
    else
        (120.0 * 3.14159265) / (@sqrt(er_eff) * (u + 1.393 + 0.667 * @log(u + 1.444)));

    // Edge-coupled microstrip differential impedance (Wadell / IPC-2141 exponential coupling approximation)
    const s = if (gap_mm > 0.01) gap_mm else 0.15;
    const coupling = 0.48 * @exp(-0.96 * (s / h));
    const zdiff = 2.0 * z0 * (1.0 - coupling);

    // Signal propagation delay in ps/mm: t_pd = sqrt(Er_eff) / c_0  (c_0 = 0.299792458 mm/ps)
    const delay_ps = @sqrt(er_eff) / 0.299792458;
    const ok = w >= preset.min_trace_mm && (gap_mm <= 0.0 || gap_mm >= preset.min_gap_mm);

    return ImpedanceResult{
        width_mm: w,
        gap_mm: gap_mm,
        z0_single_ohm: z0,
        zdiff_ohm: zdiff,
        er_eff: er_eff,
        delay_ps_per_mm: delay_ps,
        fab_feasible: ok,
    };
}

fn solveSingleWidth(preset: StackupPreset, target_z0: f64): ImpedanceResult {
    let lo: f64 = 0.05;
    let hi: f64 = 1.50;
    let it: u32 = 0;
    while (it < 32) : (it += 1) {
        const mid = (lo + hi) * 0.5;
        const r = computeMicrostripImpedance(preset, mid, 0.0);
        if (r.z0_single_ohm > target_z0) {
            lo = mid;
        } else {
            hi = mid;
        }
    }
    return computeMicrostripImpedance(preset, (lo + hi) * 0.5, 0.0);
}

fn solveDiffWidth(preset: StackupPreset, target_zdiff: f64, gap_mm: f64): ImpedanceResult {
    let lo: f64 = 0.05;
    let hi: f64 = 1.20;
    let it: u32 = 0;
    while (it < 32) : (it += 1) {
        const mid = (lo + hi) * 0.5;
        const r = computeMicrostripImpedance(preset, mid, gap_mm);
        if (r.zdiff_ohm > target_zdiff) {
            lo = mid;
        } else {
            hi = mid;
        }
    }
    return computeMicrostripImpedance(preset, (lo + hi) * 0.5, gap_mm);
}

/// Solves all 4 standard controlled-impedance geometries (50Ω RF, 85Ω PCIe, 90Ω USB, 100Ω HDMI)
/// for a named JLCPCB 4-layer stackup preset.
pub fn solveJlcpcbStackup(name: []const u8): StackupSolution!StackupError {
    const p = lookupJlcpcbStackup(name)?;
    const diff_gap: f64 = if (p.prepreg_h_mm < 0.15) 0.127 else 0.150;
    return StackupSolution{
        preset: p,
        rf_50_ohm: solveSingleWidth(p, 50.0),
        pcie_85_ohm: solveDiffWidth(p, 85.0, diff_gap),
        usb_90_ohm: solveDiffWidth(p, 90.0, diff_gap),
        hdmi_100_ohm: solveDiffWidth(p, 100.0, diff_gap),
    };
}
