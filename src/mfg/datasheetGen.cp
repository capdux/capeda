// src/mfg/datasheetGen.cp
// Automated Publication-Grade Open-Source Hardware Datasheet Generator (`capeda datasheet`).
// Synthesizes a complete, zero-hallucination hardware datasheet (`DATASHEET.md`) directly from
// `.ceda` by orchestrating Thermal, PDN, Analog SPICE, BOM Cost, Mass/Logistics, Telcordia MTBF
// & OSHWA/RoHS/UN38.3 Compliance engines alongside exact GPIO pinout & LCSC component tables.
// 100% Strict-RAII compliant (zero raw manual heap allocations).

import std from "std";
import { OwnedBytes } from "cap:col";
import { CircuitDesign, parseCircuitDsl } from "../dsl/circuit.cp";
import { analyzeThermalBudget } from "../kicad/thermalBudget.cp";
import { auditDesignPdn } from "../kicad/pdnAudit.cp";
import { auditDesignSpice } from "../kicad/spiceAudit.cp";
import { analyzeDesignReliability } from "../kicad/reliability.cp";
import { auditDesignBom } from "./bomAudit.cp";
import { computeDesignLogistics } from "./logistics.cp";
import { generateDesignCompliance, batteryClassCode } from "./compliance.cp";

pub err DatasheetError {
    OutOfMemory,
    DslError,
    EngineError,
}

pub struct HardwareDatasheet {
    pub board_name: OwnedBytes,
    pub markdown: OwnedBytes,
    pub component_count: u32,
    pub gpio_count: u32,
    pub net_count: u32,
    pub all_physics_pass: bool,

    ~init() {
        _.board_name.~init();
        _.markdown.~init();
    }

    pub fn toJson(alloc: std.mem.Allocator): OwnedBytes!DatasheetError {
        let out = OwnedBytes.init(alloc);
        errdefer out.~init();
        const ok_s: []const u8 = if (_.all_physics_pass) "true" else "false";
        out.appendFmt(
            "{{\"ok\":true,\"board\":\"{s}\",\"components\":{d},\"gpios\":{d},\"nets\":{d},\"all_physics_pass\":{s},\"markdown_bytes\":{d}}}",
            .{
                _.board_name.asSlice(),
                _.component_count,
                _.gpio_count,
                _.net_count,
                ok_s,
                _.markdown.length(),
            },
        ) catch return DatasheetError.OutOfMemory;
        return out;
    }
}

/// Generates a publication-grade Hardware Datasheet directly from a parsed CircuitDesign.
pub fn generateDesignDatasheet(alloc: std.mem.Allocator, design: &CircuitDesign): HardwareDatasheet!DatasheetError {
    let bname = OwnedBytes.fromSlice(alloc, design.name.asSlice()) catch return DatasheetError.OutOfMemory;
    errdefer bname.~init();
    let md = OwnedBytes.init(alloc);
    errdefer md.~init();

    let th = analyzeThermalBudget(alloc, design, 25.0) catch return DatasheetError.EngineError;
    defer th.~init();
    let pdn = auditDesignPdn(alloc, design) catch return DatasheetError.EngineError;
    defer pdn.~init();
    let sp = auditDesignSpice(alloc, design) catch return DatasheetError.EngineError;
    defer sp.~init();
    let rel = analyzeDesignReliability(alloc, design) catch return DatasheetError.EngineError;
    defer rel.~init();
    let bom = auditDesignBom(alloc, design) catch return DatasheetError.EngineError;
    defer bom.~init();
    let lg = computeDesignLogistics(alloc, design) catch return DatasheetError.EngineError;
    defer lg.~init();
    let cmp = generateDesignCompliance(alloc, design) catch return DatasheetError.EngineError;
    defer cmp.~init();

    const shape_str: []const u8 = if (design.is_circular) "Circular" else if (design.corner_chamfer_mm > 0.1) "Octagonal Chamfered" else "Rectangular";
    const th_ok = th.iec62368_touch_pass && th.soc_thermal_pass && th.all_rails_pass;
    const all_ok = th_ok && pdn.all_pass && sp.all_pass && (bom.invalid_lcsc_count == 0);

    md.appendFmt(
        "# Hardware Product Datasheet — `{s}`\n\n" ++
        "> Generated deterministically by **CapEDA** (Zero-Hallucination Physics & Verified JLCPCB/LCSC Catalog)\n\n" ++
        "## 1. Key Specifications\n\n" ++
        "| Parameter | Value | Standard / Gate |\n" ++
        "|---|---|---|\n" ++
        "| **Board Dimensions** | `{d:.1} × {d:.1} mm` ({d}-Layer FR-4, {s}) | JLC04161H-7628 |\n" ++
        "| **Product Net / Box Mass** | `{d:.1} g` net / `{d:.1} g` ESD retail box | 20-pc Carton `{d:.2} kg` |\n" ++
        "| **Steady-State Case Temp (25°C amb)** | **`{d:.1} °C`** (SoC Tj `{d:.1} °C`) | IEC 62368-1 `<= 48.0 °C` |\n",
        .{
            design.name.asSlice(),
            design.width_mm,
            design.height_mm,
            design.layers,
            shape_str,
            lg.product_net_mass_g,
            lg.box_gross_mass_g,
            lg.carton_20pcs_kg,
            th.est_case_temp_typ_c,
            th.est_soc_tj_peak_c,
        },
    ) catch return DatasheetError.OutOfMemory;

    md.appendFmt(
        "| **PDN Peak DC IR-Drop & ΔT** | **`{d:.2}%`** / **`+{d:.2} °C`** (1oz Cu) | `<= 3.0%` / `<= 10.0 °C` |\n" ++
        "| **Analog SPICE Verification** | `{d}/{d}` PASS (`τ_rst={d:.2} ms`) | NXP I2C / Buck LC / RS-485 |\n" ++
        "| **Reliability (Telcordia SR-332)** | **`{d:.1} years`** MTBF @ 25°C | 3-Yr Spare `{d:.2}%` |\n" ++
        "| **Landed PCBA Unit Cost** | Qty5 `¥{d:.2}` · Qty20 `¥{d:.2}` · Qty100 **`¥{d:.2}`** | {d} Basic / {d} Extended LCSC |\n" ++
        "| **Compliance & Licensing** | `{s}` · RoHS 2.0 SAC305 · `{s}` | Modular RF Reuse |\n\n",
        .{
            pdn.max_drop_pct,
            pdn.max_trace_dt_c,
            sp.checks_pass,
            sp.checks_total,
            sp.reset_tau_ms,
            rel.mtbf_25c_years,
            rel.warranty_3yr_reserve_pct,
            @as(f64, @floatFromInt(bom.unit_total_qty5_cents)) / 100.0,
            @as(f64, @floatFromInt(bom.unit_total_qty20_cents)) / 100.0,
            @as(f64, @floatFromInt(bom.unit_total_qty100_cents)) / 100.0,
            bom.basic_skus,
            bom.extended_skus,
            cmp.hw_license,
            batteryClassCode(cmp.battery_class),
        },
    ) catch return DatasheetError.OutOfMemory;

    // Section 2: Synchronized GPIO Pinout Table
    md.appendSlice("## 2. Synchronized Firmware GPIO Pinout (`board_pins.h` / `.dtsi` / `boardPins.cp`)\n\n") catch return DatasheetError.OutOfMemory;
    if (design.gpios.length() == 0) {
        md.appendSlice("_No discrete MCU GPIO macros declared (passive/interconnect sub-board)._\n\n") catch return DatasheetError.OutOfMemory;
    } else {
        md.appendSlice("| Firmware Macro | GPIO # | Electrical Net | Function |\n|---|---:|---|---|\n") catch return DatasheetError.OutOfMemory;
        let gi: usize = 0;
        while (gi < design.gpios.length()) : (gi += 1) {
            if (g := design.gpios.get(gi)) {
                md.appendFmt(
                    "| `{s}` | `{d}` | `{s}` | {s} |\n",
                    .{
                        design.gpioMacroAt(gi),
                        g.gpio_num,
                        design.gpioNetAt(gi),
                        design.textSlice(g.comment_off, g.comment_len),
                    },
                ) catch return DatasheetError.OutOfMemory;
            }
        }
        md.appendByte('\n') catch return DatasheetError.OutOfMemory;
    }

    // Section 3: Verified Component & LCSC BOM Table
    md.appendFmt("## 3. Verified Bill of Materials ({d} Components, {d} Nets)\n\n", .{
        design.components.length(),
        design.nets.length(),
    }) catch return DatasheetError.OutOfMemory;
    md.appendSlice("| RefDes | Value | Footprint | LCSC SKU | Tier | XY (mm) |\n|---|---|---|---|---|---|\n") catch return DatasheetError.OutOfMemory;
    let ci: usize = 0;
    while (ci < design.components.length()) : (ci += 1) {
        if (c := design.components.get(ci)) {
            md.appendFmt(
                "| **{s}** | `{s}` | `{s}` | `{s}` | {s} | `{d:.1}, {d:.1}` |\n",
                .{
                    design.compRefAt(ci),
                    design.compValueAt(ci),
                    design.compFootprintAt(ci),
                    design.compLcscAt(ci),
                    if (c.is_basic) "Basic" else "Extended",
                    c.x_mm,
                    c.y_mm,
                },
            ) catch return DatasheetError.OutOfMemory;
        }
    }

    return HardwareDatasheet{
        board_name: bname,
        markdown: md,
        component_count: @intCast(design.components.length()),
        gpio_count: @intCast(design.gpios.length()),
        net_count: @intCast(design.nets.length()),
        all_physics_pass: all_ok,
    };
}

pub fn generateCedaDatasheet(alloc: std.mem.Allocator, dsl_text: []const u8): HardwareDatasheet!DatasheetError {
    let design = parseCircuitDsl(alloc, dsl_text) catch return DatasheetError.DslError;
    defer design.~init();
    return generateDesignDatasheet(alloc, &design);
}
