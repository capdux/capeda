// src/mfg/bomAudit.cp
// JLCPCB BOM / LCSC Part Validity, Basic-vs-Extended SMT Feeder Fee & Tiered Turnkey Cost Auditor.
// Scans any `.ceda` design to:
//   1. Validate every component has a real LCSC part number (`C<digits>`, zero placeholders)
//   2. Deduplicate unique BOM lines and separate Basic (¥0 feeder fee) vs Extended (¥20/SKU feeder fee)
//   3. Compute realistic JLCPCB turnkey landed unit costs at qty = 5 (prototype), 20, and 100 (Group Buy)
// 100% Strict-RAII compliant (zero raw manual heap allocations).

import std from "std";
import { OwnedBytes, ManagedVec } from "cap:col";
import { isValidLcscId } from "../kicad/partStore.cp";
import { CircuitDesign, parseCircuitDsl } from "../dsl/circuit.cp";

pub err BomAuditError {
    OutOfMemory,
    DslParseError,
}

pub struct UniqueBomLine {
    pub lcsc_off: u32,
    pub lcsc_len: u32,
    pub val_off: u32,
    pub val_len: u32,
    pub qty_per_board: u32,
    pub unit_price_cents: u32,
    pub is_basic: bool,
    pub valid_lcsc: bool,
}

pub struct BomCostAudit {
    pub total_placements: u32,
    pub unique_skus: u32,
    pub basic_skus: u32,
    pub extended_skus: u32,
    pub invalid_lcsc_count: u32,
    pub unit_parts_cents: u32,
    pub extended_feeder_fee_cents: u32, // ¥20 (2000 cents) per unique Extended SKU on JLCPCB SMT
    pub stencil_setup_cents: u32,       // ¥50 (5000 cents) stencil + engineering setup
    pub pcb_5pcs_cents: u32,            // 4-layer PCB fab baseline for 5 pcs
    pub unit_total_qty5_cents: u32,
    pub unit_total_qty20_cents: u32,
    pub unit_total_qty100_cents: u32,
    pub lines: ManagedVec<UniqueBomLine>,
    pub text: OwnedBytes,

    pub static fn init(alloc: std.mem.Allocator): BomCostAudit {
        return BomCostAudit{
            total_placements: 0,
            unique_skus: 0,
            basic_skus: 0,
            extended_skus: 0,
            invalid_lcsc_count: 0,
            unit_parts_cents: 0,
            extended_feeder_fee_cents: 0,
            stencil_setup_cents: 5000,
            pcb_5pcs_cents: 5000,
            unit_total_qty5_cents: 0,
            unit_total_qty20_cents: 0,
            unit_total_qty100_cents: 0,
            lines: ManagedVec<UniqueBomLine>.init(alloc),
            text: OwnedBytes.init(alloc),
        };
    }

    pub fn lcscAt(idx: usize): []const u8 {
        if (l := _.lines.get(idx)) return _.text.asSlice()[l.lcsc_off .. l.lcsc_off + l.lcsc_len];
        return "";
    }

    pub fn valAt(idx: usize): []const u8 {
        if (l := _.lines.get(idx)) return _.text.asSlice()[l.val_off .. l.val_off + l.val_len];
        return "";
    }

    pub fn toJson(alloc: std.mem.Allocator, board_name: []const u8): OwnedBytes!BomAuditError {
        let out = OwnedBytes.init(alloc);
        const all_valid: []const u8 = if (_.invalid_lcsc_count == 0) "true" else "false";
        out.appendFmt(
            "{{\"board\":\"{s}\",\"all_lcsc_valid\":{s},\"invalid_lcsc_count\":{d},\"total_placements\":{d},\"unique_skus\":{d},\"basic_skus\":{d},\"extended_skus\":{d},\"unit_parts_cents\":{d},\"extended_feeder_fee_cents\":{d},\"unit_total_qty5_cents\":{d},\"unit_total_qty20_cents\":{d},\"unit_total_qty100_cents\":{d}}}",
            .{
                board_name, all_valid, _.invalid_lcsc_count, _.total_placements,
                _.unique_skus, _.basic_skus, _.extended_skus,
                _.unit_parts_cents, _.extended_feeder_fee_cents,
                _.unit_total_qty5_cents, _.unit_total_qty20_cents, _.unit_total_qty100_cents,
            },
        ) catch return BomAuditError.OutOfMemory;
        return out;
    }

    pub fn toMarkdown(alloc: std.mem.Allocator, board_name: []const u8): OwnedBytes!BomAuditError {
        let out = OwnedBytes.init(alloc);
        const lcsc_st: []const u8 = if (_.invalid_lcsc_count == 0) "PASS (0 synthetic/missing SKUs)" else "FAIL (invalid LCSC IDs found)";
        out.appendFmt(
            "# JLCPCB BOM, LCSC & SMT Feeder Fee Audit — `{s}`\n\n" ++
            "- **LCSC Part Compliance**: **{s}**\n" ++
            "- **BOM Consolidation**: **{d}** placements across **{d}** unique SKUs (**{d}** Basic ¥0 fee, **{d}** Extended ¥20/SKU)\n" ++
            "- **Fixed SMT NRE**: Extended Feeder Fee **¥{d:.2}** + Stencil/Setup **¥{d:.2}**\n" ++
            "- **Landed PCBA Unit Cost (PCB + Parts + SMT)**:\n" ++
            "  - **Qty 5 (Prototype)**: **¥{d:.2} / board**\n" ++
            "  - **Qty 20 (Small Batch)**: **¥{d:.2} / board**\n" ++
            "  - **Qty 100 (Group Buy)**: **¥{d:.2} / board**\n\n" ++
            "| LCSC SKU | Value | Qty/Board | Library | Unit (¥) | Line (¥) |\n|---|---|---:|---|---:|---:|\n",
            .{
                board_name, lcsc_st, _.total_placements, _.unique_skus, _.basic_skus, _.extended_skus,
                @as(f64, @floatFromInt(_.extended_feeder_fee_cents)) / 100.0,
                @as(f64, @floatFromInt(_.stencil_setup_cents)) / 100.0,
                @as(f64, @floatFromInt(_.unit_total_qty5_cents)) / 100.0,
                @as(f64, @floatFromInt(_.unit_total_qty20_cents)) / 100.0,
                @as(f64, @floatFromInt(_.unit_total_qty100_cents)) / 100.0,
            },
        ) catch return BomAuditError.OutOfMemory;

        let i: usize = 0;
        while (i < _.lines.length()) : (i += 1) {
            const l = _.lines.get(i) ?? continue;
            const lib_s: []const u8 = if (l.is_basic) "Basic (¥0)" else "Extended (+¥20)";
            out.appendFmt(
                "| `{s}` | {s} | {d} | {s} | {d:.2} | {d:.2} |\n",
                .{
                    _.lcscAt(i), _.valAt(i), l.qty_per_board, lib_s,
                    @as(f64, @floatFromInt(l.unit_price_cents)) / 100.0,
                    @as(f64, @floatFromInt(l.unit_price_cents * l.qty_per_board)) / 100.0,
                },
            ) catch return BomAuditError.OutOfMemory;
        }
        return out;
    }

    ~init() {
        _.lines.~init();
        _.text.~init();
    }
}

pub fn auditDesignBom(alloc: std.mem.Allocator, design: &CircuitDesign): BomCostAudit!BomAuditError {
    let audit = BomCostAudit.init(alloc);
    audit.total_placements = @intCast(design.components.length());
    audit.pcb_5pcs_cents = if (design.layers >= 4) 5000 else 1500;

    let i: usize = 0;
    while (i < design.components.length()) : (i += 1) {
        const c = design.components.get(i) ?? continue;
        const lcsc = design.compLcscAt(i);
        const val = design.compValueAt(i);
        const valid = isValidLcscId(lcsc);
        if (!valid) audit.invalid_lcsc_count += 1;
        audit.unit_parts_cents += c.unit_price_cents;

        // Deduplicate by (lcsc, value)
        let found = false;
        let k: usize = 0;
        while (k < audit.lines.length()) : (k += 1) {
            if (std.mem.eql(u8, audit.lcscAt(k), lcsc) && std.mem.eql(u8, audit.valAt(k), val)) {
                if (ln := audit.lines.atMut(k)) {
                    ln.qty_per_board += 1;
                }
                found = true;
                break;
            }
        }
        if (!found) {
            const lo: u32 = @intCast(audit.text.length());
            audit.text.appendSlice(lcsc) catch return BomAuditError.OutOfMemory;
            const vo: u32 = @intCast(audit.text.length());
            audit.text.appendSlice(val) catch return BomAuditError.OutOfMemory;
            audit.lines.push(UniqueBomLine{
                lcsc_off: lo,
                lcsc_len: @intCast(lcsc.len),
                val_off: vo,
                val_len: @intCast(val.len),
                qty_per_board: 1,
                unit_price_cents: c.unit_price_cents,
                is_basic: c.is_basic,
                valid_lcsc: valid,
            }) catch return BomAuditError.OutOfMemory;
            audit.unique_skus += 1;
            if (c.is_basic) audit.basic_skus += 1 else audit.extended_skus += 1;
        }
    }

    audit.extended_feeder_fee_cents = audit.extended_skus * 2000;
    const fixed_nre = audit.extended_feeder_fee_cents + audit.stencil_setup_cents;
    const smt_place_unit_cents = audit.total_placements * 12; // ~¥0.12 per placement solder joint

    // Landed unit totals with realistic volume discounts (5 / 20 / 100 pcs)
    audit.unit_total_qty5_cents = audit.unit_parts_cents + smt_place_unit_cents + (fixed_nre + audit.pcb_5pcs_cents) / 5;
    audit.unit_total_qty20_cents = (audit.unit_parts_cents * 88) / 100 + smt_place_unit_cents + (fixed_nre + audit.pcb_5pcs_cents * 2) / 20;
    audit.unit_total_qty100_cents = (audit.unit_parts_cents * 74) / 100 + (smt_place_unit_cents * 75) / 100 + (fixed_nre + audit.pcb_5pcs_cents * 6) / 100;

    return audit;
}

pub fn auditCedaBom(alloc: std.mem.Allocator, dsl_source: []const u8): BomCostAudit!BomAuditError {
    let design = parseCircuitDsl(alloc, dsl_source) catch return BomAuditError.DslParseError;
    defer design.~init();
    return auditDesignBom(alloc, &design);
}
