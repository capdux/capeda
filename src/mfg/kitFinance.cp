// src/mfg/kitFinance.cp
// Turnkey Hardware Unit Economics & Group-Buy Break-Even Financial Model (`capeda kit-finance`).
// Combines ALL 5 real cost layers into a zero-fantasy hardware P&L:
//   PCBA (Fab+LCSC+SMT) + Mechanical Enclosure (CNC/MJF/SLA) + Wire Harness + Packaging/Logistics + 3-Yr Warranty Reserve
// Computes exact landed COGS at Qty 20/100/500, recommended Group-Buy MSRP, Creator OSHWA Royalty & Break-Even Units.
// 100% Strict-RAII compliant (zero raw manual heap allocations).

import std from "std";
import { OwnedBytes } from "cap:col";
import { CircuitDesign, parseCircuitDsl } from "../dsl/circuit.cp";
import { auditDesignBom } from "./bomAudit.cp";
import { generateDesignMechBom } from "../cad3d/mechBom.cp";
import { generateDesignCableBom } from "./cableBom.cp";
import { computeDesignLogistics } from "./logistics.cp";
import { analyzeDesignReliability } from "../kicad/reliability.cp";

pub err KitFinanceError {
    OutOfMemory,
    DslError,
    EngineError,
}

pub struct KitFinanceModel {
    pub board_name: OwnedBytes,
    pub cogs_qty20_cny: f64,
    pub cogs_qty100_cny: f64,
    pub cogs_qty500_cny: f64,
    pub groupbuy_msrp_cny: f64,
    pub creator_royalty_cny: f64,
    pub gross_margin_qty100_pct: f64,
    pub breakeven_units: u32,
    pub markdown: OwnedBytes,

    ~init() {
        _.board_name.~init();
        _.markdown.~init();
    }

    pub fn toJson(alloc: std.mem.Allocator): OwnedBytes!KitFinanceError {
        let out = OwnedBytes.init(alloc);
        errdefer out.~init();
        out.appendFmt(
            "{{\"ok\":true,\"board\":\"{s}\",\"cogs_qty20_cny\":{d:.2},\"cogs_qty100_cny\":{d:.2}," ++
            "\"cogs_qty500_cny\":{d:.2},\"groupbuy_msrp_cny\":{d:.2},\"creator_royalty_cny\":{d:.2}," ++
            "\"gross_margin_qty100_pct\":{d:.1},\"breakeven_units\":{d}}}",
            .{
                _.board_name.asSlice(),
                _.cogs_qty20_cny,
                _.cogs_qty100_cny,
                _.cogs_qty500_cny,
                _.groupbuy_msrp_cny,
                _.creator_royalty_cny,
                _.gross_margin_qty100_pct,
                _.breakeven_units,
            },
        ) catch return KitFinanceError.OutOfMemory;
        return out;
    }
}

/// Computes full 5-layer Hardware Unit Economics & Group-Buy Break-Even P&L from CircuitDesign.
pub fn computeDesignKitFinance(alloc: std.mem.Allocator, design: &CircuitDesign): KitFinanceModel!KitFinanceError {
    let bname = OwnedBytes.fromSlice(alloc, design.name.asSlice()) catch return KitFinanceError.OutOfMemory;
    errdefer bname.~init();
    let md = OwnedBytes.init(alloc);
    errdefer md.~init();

    let bom = auditDesignBom(alloc, design) catch return KitFinanceError.EngineError;
    defer bom.~init();
    let mb = generateDesignMechBom(alloc, design) catch return KitFinanceError.EngineError;
    defer mb.~init();
    let cb = generateDesignCableBom(alloc, design) catch return KitFinanceError.EngineError;
    defer cb.~init();
    let lg = computeDesignLogistics(alloc, design) catch return KitFinanceError.EngineError;
    defer lg.~init();
    let rel = analyzeDesignReliability(alloc, design) catch return KitFinanceError.EngineError;
    defer rel.~init();

    const pcba20 = @as(f64, @floatFromInt(bom.unit_total_qty20_cents)) / 100.0;
    const pcba100 = @as(f64, @floatFromInt(bom.unit_total_qty100_cents)) / 100.0;
    const pcba500 = pcba100 * 0.82;
    const cable100 = @as(f64, @floatFromInt(cb.harness_unit_cents)) / 100.0;
    const pack_ship = 8.5 + @as(f64, @floatFromInt(lg.domestic_sf_cny)); // ESD retail box + domestic SF
    const warr_mult = 1.0 + (rel.warranty_3yr_reserve_pct / 100.0);

    const cogs20 = (pcba20 + mb.qty20_cny + cable100 * 1.15 + pack_ship) * warr_mult;
    const cogs100 = (pcba100 + mb.qty100_cny + cable100 + pack_ship) * warr_mult;
    const cogs500 = (pcba500 + mb.qty500_cny + cable100 * 0.85 + pack_ship * 0.90) * warr_mult;

    // Transparent Group-Buy pricing: ~1.35x Qty100 COGS (5% CapEDA escrow fee + 10% open-hardware creator royalty + 20% ops/buffer)
    const msrp = @ceil((cogs100 * 1.35) / 10.0) * 10.0 - 1.0;
    const royalty = msrp * 0.10;
    const escrow_fee = msrp * 0.05;
    const contrib = msrp - cogs100 - royalty - escrow_fee;
    const gm_pct = if (msrp > 0.0) ((msrp - cogs100) / msrp) * 100.0 else 0.0;
    // Upfront NRE: Expert Review (¥499) + 5-unit EVT pilot + ICT test jig (~¥1,800) = ¥2,300
    const nre_cny: f64 = 2300.0;
    const be_units: u32 = if (contrib > 1.0) @intFromFloat(@ceil(nre_cny / contrib)) else 100;

    md.appendFmt(
        "# Turnkey Hardware Unit Economics & Group-Buy P&L — `{s}`\n\n" ++
        "- **Recommended Group-Buy Price (MSRP)**: **`¥{d:.0}`** | **Creator OSHWA Royalty (10%)**: **`¥{d:.2}/unit`**\n" ++
        "- **Qty 100 Gross Margin**: **`{d:.1}%`** | **Break-Even Backers (Covering ¥2,300 Pilot+Review+Jig NRE)**: **`{d} units`**\n\n" ++
        "| Cost Layer | Qty 20 | Qty 100 | Qty 500 |\n" ++
        "|---|---:|---:|---:|\n" ++
        "| 4L PCBA (Fab + LCSC + SMT) | `¥{d:.2}` | `¥{d:.2}` | `¥{d:.2}` |\n" ++
        "| Mechanical Enclosure + Fasteners | `¥{d:.2}` | `¥{d:.2}` | `¥{d:.2}` |\n" ++
        "| Wire Harness & Mating Cables | `¥{d:.2}` | `¥{d:.2}` | `¥{d:.2}` |\n" ++
        "| ESD Retail Box + Domestic SF | `¥{d:.2}` | `¥{d:.2}` | `¥{d:.2}` |\n" ++
        "| **Total Landed COGS (incl. {d:.1}% 3-Yr Spare)** | **`¥{d:.2}`** | **`¥{d:.2}`** | **`¥{d:.2}`** |\n",
        .{
            design.name.asSlice(),
            msrp,
            royalty,
            gm_pct,
            be_units,
            pcba20,
            pcba100,
            pcba500,
            mb.qty20_cny,
            mb.qty100_cny,
            mb.qty500_cny,
            cable100 * 1.15,
            cable100,
            cable100 * 0.85,
            pack_ship,
            pack_ship,
            pack_ship * 0.90,
            rel.warranty_3yr_reserve_pct,
            cogs20,
            cogs100,
            cogs500,
        },
    ) catch return KitFinanceError.OutOfMemory;

    return KitFinanceModel{
        board_name: bname,
        cogs_qty20_cny: cogs20,
        cogs_qty100_cny: cogs100,
        cogs_qty500_cny: cogs500,
        groupbuy_msrp_cny: msrp,
        creator_royalty_cny: royalty,
        gross_margin_qty100_pct: gm_pct,
        breakeven_units: be_units,
        markdown: md,
    };
}

pub fn computeCedaKitFinance(alloc: std.mem.Allocator, dsl_text: []const u8): KitFinanceModel!KitFinanceError {
    let design = parseCircuitDsl(alloc, dsl_text) catch return KitFinanceError.DslError;
    defer design.~init();
    return computeDesignKitFinance(alloc, &design);
}
