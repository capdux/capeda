// src/mfg/systemBom.cp
// Multi-Board System BOM Roll-Up & Unified JLCPCB/LCSC Purchase Order Engine (`capeda system-bom`).
// Merges and deduplicates identical LCSC SKUs across dual-PCB hardware products (e.g., Voice Puck S31
// Mainboard + 3-Mic Ring PCB, or Dual-Star Kit CapHost S76 + Voice Puck S31), calculates shared
// JLCPCB Extended SMT feeder setup fee savings (¥20/SKU avoided), and emits a single consolidated
// LCSC Purchase Order CSV + Qty 5/20/100/500 combined PCBA cost breakdown.
// 100% Strict-RAII compliant (zero raw manual heap allocations).

import std from "std";
import { OwnedBytes, ManagedVec } from "cap:col";
import { parseCircuitDsl } from "../dsl/circuit.cp";
import { auditDesignBom } from "./bomAudit.cp";

pub err SystemBomError {
    OutOfMemory,
    DslParseError,
}

pub struct MergedSkuLine {
    pub lcsc_off: u32,
    pub lcsc_len: u32,
    pub val_off: u32,
    pub val_len: u32,
    pub qty_board_a: u32,
    pub qty_board_b: u32,
    pub unit_price_cents: u32,
    pub is_basic: bool,
    pub shared_across_boards: bool,
}

pub struct SystemBomReport {
    pub board_a_name: OwnedBytes,
    pub board_b_name: OwnedBytes,
    pub kit_qty: u32,
    pub placements_a: u32,
    pub placements_b: u32,
    pub raw_unique_skus: u32,
    pub merged_unique_skus: u32,
    pub shared_skus: u32,
    pub shared_extended_skus: u32,
    pub feeder_savings_cents: u32,
    pub combined_qty5_cents: u32,
    pub combined_qty20_cents: u32,
    pub combined_qty100_cents: u32,
    pub combined_qty500_cents: u32,
    pub lines: ManagedVec<MergedSkuLine>,
    pub text: OwnedBytes,
    pub csv: OwnedBytes,

    ~init() {
        _.board_a_name.~init();
        _.board_b_name.~init();
        _.lines.~init();
        _.text.~init();
        _.csv.~init();
    }

    pub fn toJson(alloc: std.mem.Allocator): OwnedBytes!SystemBomError {
        let out = OwnedBytes.init(alloc);
        out.appendFmt(
            "{{\"ok\":true,\"board_a\":\"{s}\",\"board_b\":\"{s}\",\"kit_qty\":{d}," ++
            "\"placements_total\":{d},\"raw_unique_skus\":{d},\"merged_unique_skus\":{d}," ++
            "\"shared_skus\":{d},\"shared_extended_skus\":{d},\"feeder_savings_cny\":{d:.2}," ++
            "\"combined_qty5_cny\":{d:.2},\"combined_qty20_cny\":{d:.2}," ++
            "\"combined_qty100_cny\":{d:.2},\"combined_qty500_cny\":{d:.2},\"csv_bytes\":{d}}}",
            .{
                _.board_a_name.asSlice(),
                _.board_b_name.asSlice(),
                _.kit_qty,
                _.placements_a + _.placements_b,
                _.raw_unique_skus,
                _.merged_unique_skus,
                _.shared_skus,
                _.shared_extended_skus,
                @as(f64, @floatFromInt(_.feeder_savings_cents)) / 100.0,
                @as(f64, @floatFromInt(_.combined_qty5_cents)) / 100.0,
                @as(f64, @floatFromInt(_.combined_qty20_cents)) / 100.0,
                @as(f64, @floatFromInt(_.combined_qty100_cents)) / 100.0,
                @as(f64, @floatFromInt(_.combined_qty500_cents)) / 100.0,
                _.csv.length(),
            },
        ) catch return SystemBomError.OutOfMemory;
        return out;
    }

    pub fn toMarkdown(alloc: std.mem.Allocator): OwnedBytes!SystemBomError {
        let out = OwnedBytes.init(alloc);
        out.appendFmt(
            "# Multi-Board System BOM Roll-Up & Unified LCSC Purchase Order\n\n" ++
            "- **Boards Merged**: `{s}` ({d} parts) + `{s}` ({d} parts) = **{d} total placements/kit**\n" ++
            "- **SKU Deduplication**: `{d}` raw SKUs -> **`{d}` unified SKUs** (**`{d}` shared**, `{d}` shared Extended -> saves **`¥{d:.2}`** feeder setup fee!)\n" ++
            "- **Combined Landed PCBA Kit Cost**: Qty5 **`¥{d:.2}`** · Qty20 **`¥{d:.2}`** · Qty100 **`¥{d:.2}`** · Qty500 **`¥{d:.2}`**\n\n" ++
            "| LCSC SKU | Value | Class | Board A | Board B | Total/Kit | Batch ({d} kits) |\n" ++
            "|---|---|---|---:|---:|---:|---:|\n",
            .{
                _.board_a_name.asSlice(),
                _.placements_a,
                _.board_b_name.asSlice(),
                _.placements_b,
                _.placements_a + _.placements_b,
                _.raw_unique_skus,
                _.merged_unique_skus,
                _.shared_skus,
                _.shared_extended_skus,
                @as(f64, @floatFromInt(_.feeder_savings_cents)) / 100.0,
                @as(f64, @floatFromInt(_.combined_qty5_cents)) / 100.0,
                @as(f64, @floatFromInt(_.combined_qty20_cents)) / 100.0,
                @as(f64, @floatFromInt(_.combined_qty100_cents)) / 100.0,
                @as(f64, @floatFromInt(_.combined_qty500_cents)) / 100.0,
                _.kit_qty,
            },
        ) catch return SystemBomError.OutOfMemory;
        let i: usize = 0;
        while (i < _.lines.length()) : (i += 1) {
            const ln = _.lines.get(i) ?? continue;
            const lcsc = _.text.asSlice()[ln.lcsc_off .. ln.lcsc_off + ln.lcsc_len];
            const val = _.text.asSlice()[ln.val_off .. ln.val_off + ln.val_len];
            const cls: []const u8 = if (ln.is_basic) "Basic" else "Extended";
            const per_kit = ln.qty_board_a + ln.qty_board_b;
            out.appendFmt(
                "| `{s}` | {s} | {s} | {d} | {d} | **{d}** | {d} |\n",
                .{ lcsc, val, cls, ln.qty_board_a, ln.qty_board_b, per_kit, per_kit * _.kit_qty },
            ) catch return SystemBomError.OutOfMemory;
        }
        return out;
    }
}

pub fn rollupMultiBoardBom(alloc: std.mem.Allocator, dsl_a: []const u8, dsl_b: []const u8, kit_qty_in: u32): SystemBomReport!SystemBomError {
    const kit_qty: u32 = if (kit_qty_in == 0) 100 else kit_qty_in;
    let da = parseCircuitDsl(alloc, dsl_a) catch return SystemBomError.DslParseError;
    defer da.~init();
    let db = parseCircuitDsl(alloc, dsl_b) catch return SystemBomError.DslParseError;
    defer db.~init();

    let ba = auditDesignBom(alloc, &da) catch return SystemBomError.OutOfMemory;
    defer ba.~init();
    let bb = auditDesignBom(alloc, &db) catch return SystemBomError.OutOfMemory;
    defer bb.~init();

    let rep = SystemBomReport{
        board_a_name: OwnedBytes.init(alloc),
        board_b_name: OwnedBytes.init(alloc),
        kit_qty: kit_qty,
        placements_a: ba.total_placements,
        placements_b: bb.total_placements,
        raw_unique_skus: ba.unique_skus + bb.unique_skus,
        merged_unique_skus: 0,
        shared_skus: 0,
        shared_extended_skus: 0,
        feeder_savings_cents: 0,
        combined_qty5_cents: 0,
        combined_qty20_cents: 0,
        combined_qty100_cents: 0,
        combined_qty500_cents: 0,
        lines: ManagedVec<MergedSkuLine>.init(alloc),
        text: OwnedBytes.init(alloc),
        csv: OwnedBytes.init(alloc),
    };
    rep.board_a_name.appendSlice(da.name.asSlice()) catch return SystemBomError.OutOfMemory;
    rep.board_b_name.appendSlice(db.name.asSlice()) catch return SystemBomError.OutOfMemory;

    // 1. Insert all unique SKUs from Board A
    let i: usize = 0;
    while (i < ba.lines.length()) : (i += 1) {
        const ln = ba.lines.get(i) ?? continue;
        const lcsc = ba.text.asSlice()[ln.lcsc_off .. ln.lcsc_off + ln.lcsc_len];
        const val = ba.text.asSlice()[ln.val_off .. ln.val_off + ln.val_len];
        const loff: u32 = @intCast(rep.text.length());
        rep.text.appendSlice(lcsc) catch return SystemBomError.OutOfMemory;
        const voff: u32 = @intCast(rep.text.length());
        rep.text.appendSlice(val) catch return SystemBomError.OutOfMemory;
        rep.lines.push(MergedSkuLine{
            lcsc_off: loff,
            lcsc_len: @intCast(lcsc.len),
            val_off: voff,
            val_len: @intCast(val.len),
            qty_board_a: ln.qty_per_board,
            qty_board_b: 0,
            unit_price_cents: ln.unit_price_cents,
            is_basic: ln.is_basic,
            shared_across_boards: false,
        }) catch return SystemBomError.OutOfMemory;
    }

    // 2. Merge Board B SKUs (deduplicating on LCSC Part #)
    let j: usize = 0;
    while (j < bb.lines.length()) : (j += 1) {
        const ln = bb.lines.get(j) ?? continue;
        const lcsc = bb.text.asSlice()[ln.lcsc_off .. ln.lcsc_off + ln.lcsc_len];
        const val = bb.text.asSlice()[ln.val_off .. ln.val_off + ln.val_len];
        let matched = false;
        let k: usize = 0;
        while (k < rep.lines.length()) : (k += 1) {
            const cur = rep.lines.get(k) ?? continue;
            const cur_lcsc = rep.text.asSlice()[cur.lcsc_off .. cur.lcsc_off + cur.lcsc_len];
            if (std.mem.eql(u8, cur_lcsc, lcsc)) {
                if (cur_ptr := rep.lines.atMut(k)) {
                    cur_ptr.qty_board_b += ln.qty_per_board;
                    if (!cur_ptr.shared_across_boards) {
                        cur_ptr.shared_across_boards = true;
                        rep.shared_skus += 1;
                        if (!cur_ptr.is_basic) rep.shared_extended_skus += 1;
                    }
                }
                matched = true;
                break;
            }
        }
        if (!matched) {
            const loff: u32 = @intCast(rep.text.length());
            rep.text.appendSlice(lcsc) catch return SystemBomError.OutOfMemory;
            const voff: u32 = @intCast(rep.text.length());
            rep.text.appendSlice(val) catch return SystemBomError.OutOfMemory;
            rep.lines.push(MergedSkuLine{
                lcsc_off: loff,
                lcsc_len: @intCast(lcsc.len),
                val_off: voff,
                val_len: @intCast(val.len),
                qty_board_a: 0,
                qty_board_b: ln.qty_per_board,
                unit_price_cents: ln.unit_price_cents,
                is_basic: ln.is_basic,
                shared_across_boards: false,
            }) catch return SystemBomError.OutOfMemory;
        }
    }

    rep.merged_unique_skus = @intCast(rep.lines.length());
    rep.feeder_savings_cents = rep.shared_extended_skus * 2000;

    // Combined cost after deducting shared feeder fee savings amortized across batch size
    const sum5 = ba.unit_total_qty5_cents + bb.unit_total_qty5_cents;
    const sum20 = ba.unit_total_qty20_cents + bb.unit_total_qty20_cents;
    const sum100 = ba.unit_total_qty100_cents + bb.unit_total_qty100_cents;
    rep.combined_qty5_cents = if (sum5 > rep.feeder_savings_cents / 5) sum5 - rep.feeder_savings_cents / 5 else sum5;
    rep.combined_qty20_cents = if (sum20 > rep.feeder_savings_cents / 20) sum20 - rep.feeder_savings_cents / 20 else sum20;
    rep.combined_qty100_cents = if (sum100 > rep.feeder_savings_cents / 100) sum100 - rep.feeder_savings_cents / 100 else sum100;
    rep.combined_qty500_cents = (rep.combined_qty100_cents * 82) / 100;

    // Emit unified JLCPCB / LCSC Consolidated Purchase Order CSV
    rep.csv.appendSlice("LCSC Part #,Value,Feeder Class,Board A Qty,Board B Qty,Total Qty Per Kit,Batch Order Qty,Shared\n") catch return SystemBomError.OutOfMemory;
    let c: usize = 0;
    while (c < rep.lines.length()) : (c += 1) {
        const ln = rep.lines.get(c) ?? continue;
        const lcsc = rep.text.asSlice()[ln.lcsc_off .. ln.lcsc_off + ln.lcsc_len];
        const val = rep.text.asSlice()[ln.val_off .. ln.val_off + ln.val_len];
        const cls: []const u8 = if (ln.is_basic) "Basic" else "Extended";
        const sh: []const u8 = if (ln.shared_across_boards) "YES" else "NO";
        const pk = ln.qty_board_a + ln.qty_board_b;
        rep.csv.appendFmt("{s},{s},{s},{d},{d},{d},{d},{s}\n", .{ lcsc, val, cls, ln.qty_board_a, ln.qty_board_b, pk, pk * kit_qty, sh }) catch return SystemBomError.OutOfMemory;
    }

    return rep;
}
