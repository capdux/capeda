// src/mfg/labelGen.cp
// Factory Bottom-Housing Laser-Engraving SVG & Serial-Number / QR Batch CSV Generator (`capeda labels`).
// Emits:
//   1. Ready-to-engrave vector SVG regulatory & product badge for CNC anodized aluminum housings
//      (Model Name, Input Voltage/Current Rating, CE / FCC / RoHS / WEEE / OSHWA CERN-OHL-W-2.0, Serial Placeholder)
//   2. Pilot/Group-Buy Serial Number + QR URL batch CSV (`serial,qr_url,model,batch_year`).
// 100% Strict-RAII compliant (zero raw manual heap allocations).

import std from "std";
import { OwnedBytes } from "cap:col";
import { CircuitDesign, parseCircuitDsl } from "../dsl/circuit.cp";

pub err LabelGenError {
    OutOfMemory,
    DslError,
}

pub struct FactoryLabelPack {
    pub board_name: OwnedBytes,
    pub model_prefix: []const u8,
    pub rating_str: []const u8,
    pub batch_count: u32,
    pub laser_svg: OwnedBytes,
    pub serials_csv: OwnedBytes,

    ~init() {
        _.board_name.~init();
        _.laser_svg.~init();
        _.serials_csv.~init();
    }

    pub fn toJson(alloc: std.mem.Allocator): OwnedBytes!LabelGenError {
        let out = OwnedBytes.init(alloc);
        errdefer out.~init();
        out.appendFmt(
            "{{\"ok\":true,\"board\":\"{s}\",\"prefix\":\"{s}\",\"rating\":\"{s}\"," ++
            "\"batch_count\":{d},\"laser_svg_bytes\":{d},\"serials_csv_bytes\":{d}}}",
            .{
                _.board_name.asSlice(),
                _.model_prefix,
                _.rating_str,
                _.batch_count,
                _.laser_svg.length(),
                _.serials_csv.length(),
            },
        ) catch return LabelGenError.OutOfMemory;
        return out;
    }
}

fn hasTxt(h: []const u8, n: []const u8): bool {
    return std.mem.indexOf(u8, h, n) != null;
}

/// Generates CNC laser-engraving vector SVG & serial batch CSV for any parsed CircuitDesign.
pub fn generateDesignLabels(alloc: std.mem.Allocator, design: &CircuitDesign, qty: u32): FactoryLabelPack!LabelGenError {
    let bname = OwnedBytes.fromSlice(alloc, design.name.asSlice()) catch return LabelGenError.OutOfMemory;
    errdefer bname.~init();
    let svg = OwnedBytes.init(alloc);
    errdefer svg.~init();
    let csv = OwnedBytes.init(alloc);
    errdefer csv.~init();

    const nm = design.name.asSlice();
    let prefix: []const u8 = "CAP-HW01";
    let rating: []const u8 = "Input: 5V DC 1.0A (USB-C)";
    if (hasTxt(nm, "caphost")) {
        prefix = "CAP-HS76";
        rating = "Input: 12V DC 3.0A (USB-C PD)";
    } else if (hasTxt(nm, "puck")) {
        prefix = "CAP-VP31";
        rating = "Input: 5V DC 2.0A (USB-C)";
    } else if (hasTxt(nm, "capsense")) {
        prefix = "CAP-SP01";
        rating = "Input: 5V DC 0.5A / RS-485";
    } else if (hasTxt(nm, "capdrive")) {
        prefix = "CAP-DM01";
        rating = "Input: 5V USB-C / 5Mbps CAN-FD";
    }

    const n: u32 = if (qty == 0) 10 else if (qty > 500) 500 else qty;

    svg.appendFmt(
        "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"50mm\" height=\"26mm\" viewBox=\"0 0 50 26\" style=\"background:#111827\">" ++
        "<rect x=\"0.6\" y=\"0.6\" width=\"48.8\" height=\"24.8\" rx=\"2\" fill=\"none\" stroke=\"#e5e7eb\" stroke-width=\"0.35\"/>" ++
        "<text x=\"25\" y=\"5.5\" fill=\"#f9fafb\" text-anchor=\"middle\" font-family=\"sans-serif\" font-size=\"3.0\" font-weight=\"700\">CapEDA · {s}</text>" ++
        "<text x=\"25\" y=\"9.8\" fill=\"#cbd5e1\" text-anchor=\"middle\" font-family=\"monospace\" font-size=\"2.0\">{s}</text>" ++
        "<text x=\"25\" y=\"14.0\" fill=\"#94a3b8\" text-anchor=\"middle\" font-family=\"monospace\" font-size=\"1.8\">OSHWA CERN-OHL-W-2.0 · CE · FCC · RoHS · WEEE</text>" ++
        "<text x=\"25\" y=\"18.4\" fill=\"#e2e8f0\" text-anchor=\"middle\" font-family=\"monospace\" font-size=\"2.1\">S/N: {s}-2026-0001</text>" ++
        "<text x=\"25\" y=\"22.6\" fill=\"#64748b\" text-anchor=\"middle\" font-family=\"sans-serif\" font-size=\"1.6\">Designed with CapEDA · https://eda.capdux.app</text>" ++
        "</svg>",
        .{ nm, rating, prefix },
    ) catch return LabelGenError.OutOfMemory;

    csv.appendSlice("serial_number,model,rating,qr_verify_url\n") catch return LabelGenError.OutOfMemory;
    let i: u32 = 1;
    while (i <= n) : (i += 1) {
        csv.appendFmt(
            "{s}-2026-{d:0>4},{s},\"{s}\",https://eda.capdux.app/s/{s}-2026-{d:0>4}\n",
            .{ prefix, i, nm, rating, prefix, i },
        ) catch return LabelGenError.OutOfMemory;
    }

    return FactoryLabelPack{
        board_name: bname,
        model_prefix: prefix,
        rating_str: rating,
        batch_count: n,
        laser_svg: svg,
        serials_csv: csv,
    };
}

pub fn generateCedaLabels(alloc: std.mem.Allocator, dsl_text: []const u8, qty: u32): FactoryLabelPack!LabelGenError {
    let design = parseCircuitDsl(alloc, dsl_text) catch return LabelGenError.DslError;
    defer design.~init();
    return generateDesignLabels(alloc, &design, qty);
}
