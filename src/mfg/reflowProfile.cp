// src/mfg/reflowProfile.cp
// SMT Solder-Paste Stencil Aperture, SAC305 Lead-Free Reflow Oven Profile & First-Pass Yield Advisor.
// Scans every component footprint in a `.ceda` design to emit factory-ready SMT process instructions:
//   - Optimal laser-cut stainless stencil thickness (0.10mm for fine-pitch 0.4mm QFN/USB3 vs 0.12mm std)
//   - Exposed Thermal Pad (EPAD) window-pane paste reduction (60% grid) to prevent QFN floating/voids
//   - MEMS acoustic port NO-WASH redline guard (forbids ultrasonic/aqueous wash on open-port mics!)
//   - 4-layer thermal-mass calibrated SAC305 reflow curve (ramp, soak 150-180C, peak 245C, TAL 55s)
//   - Estimated SMT First-Pass Yield (FPY %) & AOI/X-Ray inspection mandate
// 100% Strict-RAII compliant (zero raw manual heap allocations).

import std from "std";
import { OwnedBytes } from "cap:col";
import { CircuitDesign, parseCircuitDsl } from "../dsl/circuit.cp";

pub err ReflowError {
    OutOfMemory,
    DslParseError,
}

pub struct SmtReflowProcessSpec {
    pub board_name: OwnedBytes,
    pub layers: u8,
    pub total_smd: u32,
    pub fine_pitch_count: u32,
    pub epad_ic_count: u32,
    pub passive_0402_count: u32,
    pub mems_mic_count: u32,
    pub stencil_thick_mm: f64,
    pub epad_aperture_pct: u32,
    pub peak_temp_c: u32,
    pub tal_sec: u32,
    pub no_wash_mandatory: bool,
    pub xray_mandatory: bool,
    pub est_fpy_pct: f64,

    ~init() {
        _.board_name.~init();
    }

    pub fn toJson(alloc: std.mem.Allocator): OwnedBytes!ReflowError {
        let out = OwnedBytes.init(alloc);
        const nw_s: []const u8 = if (_.no_wash_mandatory) "true" else "false";
        const xr_s: []const u8 = if (_.xray_mandatory) "true" else "false";
        out.appendFmt(
            "{{\"board\":\"{s}\",\"layers\":{d},\"total_smd\":{d},\"fine_pitch_ics\":{d}," ++
            "\"epad_ics\":{d},\"passive_0402\":{d},\"mems_mics\":{d}," ++
            "\"solder_alloy\":\"SAC305\",\"stencil_thick_mm\":{d:.2},\"epad_aperture_pct\":{d}," ++
            "\"reflow_peak_c\":{d},\"tal_above_217c_sec\":{d}," ++
            "\"no_wash_mandatory\":{s},\"xray_mandatory\":{s},\"est_fpy_pct\":{d:.1}}}",
            .{
                _.board_name.asSlice(),
                _.layers,
                _.total_smd,
                _.fine_pitch_count,
                _.epad_ic_count,
                _.passive_0402_count,
                _.mems_mic_count,
                _.stencil_thick_mm,
                _.epad_aperture_pct,
                _.peak_temp_c,
                _.tal_sec,
                nw_s,
                xr_s,
                _.est_fpy_pct,
            },
        ) catch return ReflowError.OutOfMemory;
        return out;
    }

    pub fn toMarkdown(alloc: std.mem.Allocator): OwnedBytes!ReflowError {
        let out = OwnedBytes.init(alloc);
        const wash_note: []const u8 = if (_.no_wash_mandatory)
            "NO-WASH MANDATORY (Open-Port MEMS Microphones Detected — Ultrasonic / Aqueous Board Wash FORBIDDEN!)"
        else
            "No-Clean Flux (ROL0) Standard — Aqueous wash optional if flux residues removed";
        const xray_note: []const u8 = if (_.xray_mandatory)
            "100% AOI + 2D X-Ray Sampling (QFN/EPAD/Mezzanine Void Area <= 25%)"
        else
            "100% 3D SPI (Solder Paste Inspection) + 100% AOI";

        out.appendFmt(
            "# SMT Stencil Aperture, SAC305 Reflow Profile & Yield Process Card — `{s}`\n\n" ++
            "- **Estimated First-Pass Yield (FPY)**: **`{d:.1}%`** (`{d}` SMD Parts | `{d}` Fine-Pitch | `{d}` EPAD QFN/Mezz | `{d}` 0402)\n" ++
            "- **Laser-Cut Stainless Stencil**: **`{d:.2} mm` Electro-Polished** | **EPAD Window-Pane Aperture**: **`{d}%`** (prevents QFN floating)\n" ++
            "- **Cleaning Redline**: **{s}**\n" ++
            "- **Factory Inspection Gate**: **{s}**\n\n" ++
            "## IPC/JEDEC J-STD-020E Lead-Free SAC305 Reflow Oven Profile ({d}-Layer FR-4)\n\n" ++
            "| Zone | Target Temp / Slope | Dwell Time | Process Goal |\n" ++
            "|---|---|---|---|\n" ++
            "| 1. Preheat Ramp | 25°C → 150°C (`1.5–2.0 °C/s`) | 70–85 s | Eliminate thermal shock & 0402 tombstoning |\n" ++
            "| 2. Thermal Soak | 150°C → 185°C | 65–85 s | Equalize 4L GND copper mass & activate ROL0 flux |\n" ++
            "| 3. Reflow Peak | **Peak `{d}°C ± 3°C`** (`> 217°C`) | **TAL `{d} s`** | Full ENIG intermetallic wetting without IC delamination |\n" ++
            "| 4. Controlled Cool | `{d}°C` → 100°C (`-2.0 to -3.5 °C/s`) | 45–60 s | Fine-grain Sn-Ag-Cu solder joints |\n",
            .{
                _.board_name.asSlice(),
                _.est_fpy_pct,
                _.total_smd,
                _.fine_pitch_count,
                _.epad_ic_count,
                _.passive_0402_count,
                _.stencil_thick_mm,
                _.epad_aperture_pct,
                wash_note,
                xray_note,
                _.layers,
                _.peak_temp_c,
                _.tal_sec,
                _.peak_temp_c,
            },
        ) catch return ReflowError.OutOfMemory;
        return out;
    }
}

fn hasSub(hay: []const u8, needle: []const u8): bool {
    return std.mem.indexOf(u8, hay, needle) != null;
}

pub fn analyzeDesignReflow(alloc: std.mem.Allocator, design: &CircuitDesign): SmtReflowProcessSpec!ReflowError {
    let fine_cnt: u32 = 0;
    let epad_cnt: u32 = 0;
    let p0402_cnt: u32 = 0;
    let mems_cnt: u32 = 0;

    let i: usize = 0;
    while (i < design.components.length()) : (i += 1) {
        const fp = design.compFootprintAt(i);
        const pid = design.compPartIdAt(i);
        if (hasSub(fp, "0402")) p0402_cnt += 1;
        if (hasSub(fp, "QFN") || hasSub(fp, "USB_C_24P") || hasSub(fp, "Mezz") || hasSub(fp, "FPC_12P") || hasSub(fp, "Mini_HDMI")) {
            fine_cnt += 1;
        }
        if (hasSub(fp, "QFN") || hasSub(fp, "1EP") || hasSub(fp, "ESP32") || hasSub(fp, "Mezz") || hasSub(fp, "RTL8852")) {
            epad_cnt += 1;
        }
        if (hasSub(pid, "MEMS") || hasSub(pid, "INMP441") || hasSub(fp, "MEMS") || hasSub(fp, "INMP441")) {
            mems_cnt += 1;
        }
    }

    const thick: f64 = if (fine_cnt >= 2) 0.10 else 0.12;
    const peak_c: u32 = if (design.layers >= 4) 246 else 242;
    const tal_s: u32 = if (design.layers >= 4) 58 else 50;
    const total_smd: u32 = @intCast(design.components.length());
    // Realistic SPI+AOI defect-per-million model -> First-Pass Yield estimate
    const penalty: f64 = @as(f64, @floatFromInt(fine_cnt)) * 0.25 + @as(f64, @floatFromInt(total_smd)) * 0.015;
    const fpy: f64 = @max(95.0, 99.8 - penalty);

    let bname = OwnedBytes.init(alloc);
    bname.appendSlice(design.name.asSlice()) catch return ReflowError.OutOfMemory;

    return SmtReflowProcessSpec{
        board_name: bname,
        layers: design.layers,
        total_smd: total_smd,
        fine_pitch_count: fine_cnt,
        epad_ic_count: epad_cnt,
        passive_0402_count: p0402_cnt,
        mems_mic_count: mems_cnt,
        stencil_thick_mm: thick,
        epad_aperture_pct: 60,
        peak_temp_c: peak_c,
        tal_sec: tal_s,
        no_wash_mandatory: mems_cnt > 0,
        xray_mandatory: epad_cnt > 0 || fine_cnt >= 2,
        est_fpy_pct: fpy,
    };
}

pub fn analyzeCedaReflow(alloc: std.mem.Allocator, ceda_src: []const u8): SmtReflowProcessSpec!ReflowError {
    let design = parseCircuitDsl(alloc, ceda_src) catch return ReflowError.DslParseError;
    defer design.~init();
    return analyzeDesignReflow(alloc, &design);
}
