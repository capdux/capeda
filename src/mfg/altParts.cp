// src/mfg/altParts.cp
// Supply-Chain Resilience & Approved Vendor List (AVL) Pin-to-Pin Alternate LCSC Engine.
// Audits every BOM SKU in a `.ceda` hardware design against verified pin-to-pin JLCPCB/LCSC
// secondary sources, classifies Dual-Source Ready vs Single-Source Lead-Time Risk items,
// and computes an actionable Supply-Chain Resilience Score (0-100%) for SMT & Group Buy runs.
// 100% Strict-RAII compliant (zero raw manual heap allocations).

import std from "std";
import { OwnedBytes, ManagedVec } from "cap:col";
import { CircuitDesign, parseCircuitDsl } from "../dsl/circuit.cp";

pub err AltPartsError {
    OutOfMemory,
    DslParseError,
}

pub struct AltMapping {
    pub primary_lcsc: []const u8,
    pub alt_lcsc: []const u8,
    pub alt_part: []const u8,
    pub package: []const u8,
    pub drop_in_note: []const u8,
}

pub const VERIFIED_AVL_TABLE: [15]AltMapping = .{
    .{ primary_lcsc: "C1525", alt_lcsc: "C307331", alt_part: "CL05B104KO5NNNC 100nF 16V", package: "0402", drop_in_note: "JLCPCB Basic drop-in MLCC" },
    .{ primary_lcsc: "C19702", alt_lcsc: "C96446", alt_part: "CL10A106KP8NNNC 10uF 10V", package: "0603", drop_in_note: "JLCPCB Basic drop-in MLCC" },
    .{ primary_lcsc: "C13585", alt_lcsc: "C440198", alt_part: "CL31A106KAHNNNE 10uF 25V", package: "1206", drop_in_note: "JLCPCB Basic 25V X5R drop-in" },
    .{ primary_lcsc: "C52923", alt_lcsc: "C282734", alt_part: "CL05A105KA5NQNC 1uF 25V", package: "0402", drop_in_note: "JLCPCB Basic drop-in MLCC" },
    .{ primary_lcsc: "C25744", alt_lcsc: "C60490", alt_part: "0402WGF1002TCE 10k 1%", package: "0402", drop_in_note: "JLCPCB Basic drop-in resistor" },
    .{ primary_lcsc: "C25905", alt_lcsc: "C106225", alt_part: "RC0402FR-075K1L 5.1k 1%", package: "0402", drop_in_note: "USB-C CC 5.1k 1% drop-in" },
    .{ primary_lcsc: "C25900", alt_lcsc: "C105871", alt_part: "RC0402FR-074K7L 4.7k 1%", package: "0402", drop_in_note: "I2C pull-up 4.7k drop-in" },
    .{ primary_lcsc: "C7519", alt_lcsc: "C85364", alt_part: "SRV05-4.TCT ESD Array", package: "SOT-23-6", drop_in_note: "Pin-to-pin USB/HDMI TVS clamp" },
    .{ primary_lcsc: "C82942", alt_lcsc: "C47773", alt_part: "RT9013-33GB 500mA LDO", package: "SOT-23-5", drop_in_note: "Pin-to-pin 3.3V low-noise LDO" },
    .{ primary_lcsc: "C8598", alt_lcsc: "C2480", alt_part: "B5819W Schottky 40V 1A", package: "SOD-123", drop_in_note: "Pin-to-pin HDMI 5V backfeed diode" },
    .{ primary_lcsc: "C37704", alt_lcsc: "C12891", alt_part: "BAT54C-7-F Dual Schottky", package: "SOT-23", drop_in_note: "Pin-to-pin RTC backup OR-ing diode" },
    .{ primary_lcsc: "C14331", alt_lcsc: "C7440", alt_part: "PCF8563T/5 NXP RTC (0x51)", package: "SOIC-8", drop_in_note: "Pin-to-pin & register-compatible RTC" },
    .{ primary_lcsc: "C160000", alt_lcsc: "C2845460", alt_part: "TPS565208DDCR 5V/5A Buck", package: "SOT-23-6", drop_in_note: "Pin-to-pin TI 5A sync buck (FCCM)" },
    .{ primary_lcsc: "C2990944", alt_lcsc: "C144181", alt_part: "TLV62569PDDCR 3.3V/2A Buck", package: "SOT-23-5", drop_in_note: "Pin-to-pin TI 2A sync buck" },
    .{ primary_lcsc: "C132291", alt_lcsc: "C179871", alt_part: "SY6280AAC 2A Current Switch", package: "SOT-23-5", drop_in_note: "Pin-to-pin USB VBUS load switch" },
};

pub fn lookupVerifiedAlt(primary_lcsc: []const u8): AltMapping? {
    let i: usize = 0;
    while (i < VERIFIED_AVL_TABLE.len) : (i += 1) {
        if (std.mem.eql(u8, VERIFIED_AVL_TABLE[i].primary_lcsc, primary_lcsc)) return VERIFIED_AVL_TABLE[i];
    }
    return null;
}

pub struct AvlEntry {
    pub lcsc_off: usize,
    pub lcsc_len: usize,
    pub val_off: usize,
    pub val_len: usize,
    pub qty: u32,
    pub has_alt: bool,
    pub alt_idx: usize,
}

pub struct SupplyResilienceReport {
    pub board_name: OwnedBytes,
    pub total_placements: u32,
    pub dual_source_placements: u32,
    pub single_source_placements: u32,
    pub unique_skus: u32,
    pub dual_source_skus: u32,
    pub resilience_pct: u32,
    pub entries: ManagedVec<AvlEntry>,
    pub pool: OwnedBytes,

    ~init() {
        _.board_name.~init();
        _.entries.~init();
        _.pool.~init();
    }

    pub fn lcscAt(idx: usize): []const u8 {
        const e = _.entries.get(idx) ?? return "";
        return _.pool.asSlice()[e.lcsc_off .. e.lcsc_off + e.lcsc_len];
    }

    pub fn valAt(idx: usize): []const u8 {
        const e = _.entries.get(idx) ?? return "";
        return _.pool.asSlice()[e.val_off .. e.val_off + e.val_len];
    }

    pub fn toJson(alloc: std.mem.Allocator): OwnedBytes!AltPartsError {
        let out = OwnedBytes.init(alloc);
        out.appendFmt(
            "{{\"board\":\"{s}\",\"total_placements\":{d},\"dual_source_placements\":{d},\"single_source_placements\":{d},\"unique_skus\":{d},\"dual_source_skus\":{d},\"resilience_pct\":{d},\"avl\":[",
            .{
                _.board_name.asSlice(),
                _.total_placements,
                _.dual_source_placements,
                _.single_source_placements,
                _.unique_skus,
                _.dual_source_skus,
                _.resilience_pct,
            },
        ) catch return AltPartsError.OutOfMemory;

        let i: usize = 0;
        while (i < _.entries.length()) : (i += 1) {
            const e = _.entries.get(i) ?? continue;
            if (i > 0) out.appendSlice(",") catch return AltPartsError.OutOfMemory;
            if (e.has_alt) {
                const am = VERIFIED_AVL_TABLE[e.alt_idx];
                out.appendFmt(
                    "{{\"primary\":\"{s}\",\"value\":\"{s}\",\"qty\":{d},\"status\":\"DUAL_SOURCE\",\"alt_lcsc\":\"{s}\",\"alt_part\":\"{s}\"}}",
                    .{ _.lcscAt(i), _.valAt(i), e.qty, am.alt_lcsc, am.alt_part },
                ) catch return AltPartsError.OutOfMemory;
            } else {
                out.appendFmt(
                    "{{\"primary\":\"{s}\",\"value\":\"{s}\",\"qty\":{d},\"status\":\"SINGLE_SOURCE_SAFETY_STOCK\",\"alt_lcsc\":\"\",\"alt_part\":\"\"}}",
                    .{ _.lcscAt(i), _.valAt(i), e.qty },
                ) catch return AltPartsError.OutOfMemory;
            }
        }
        out.appendSlice("]}") catch return AltPartsError.OutOfMemory;
        return out;
    }

    pub fn toMarkdown(alloc: std.mem.Allocator): OwnedBytes!AltPartsError {
        let out = OwnedBytes.init(alloc);
        out.appendFmt(
            "# Supply-Chain AVL & Pin-to-Pin Alternate LCSC Matrix — `{s}`\n\n" ++
            "- **Placement Resilience**: **{d}%** ({d}/{d} placements covered by pin-to-pin dual-source LCSC AVL)\n" ++
            "- **Unique SKU Coverage**: **{d} / {d}** SKUs dual-sourced (remaining {d} specialty SoC/connector SKUs flagged for safety stock)\n\n" ++
            "| Primary LCSC | Part Value | Qty | Status | Verified Pin-to-Pin Alternate | Note |\n" ++
            "|---|---|---:|---|---|---|\n",
            .{
                _.board_name.asSlice(),
                _.resilience_pct,
                _.dual_source_placements,
                _.total_placements,
                _.dual_source_skus,
                _.unique_skus,
                _.unique_skus - _.dual_source_skus,
            },
        ) catch return AltPartsError.OutOfMemory;

        let i: usize = 0;
        while (i < _.entries.length()) : (i += 1) {
            const e = _.entries.get(i) ?? continue;
            if (e.has_alt) {
                const am = VERIFIED_AVL_TABLE[e.alt_idx];
                out.appendFmt(
                    "| `{s}` | {s} | {d} | **DUAL** | `{s}` ({s}) | {s} |\n",
                    .{ _.lcscAt(i), _.valAt(i), e.qty, am.alt_lcsc, am.alt_part, am.drop_in_note },
                ) catch return AltPartsError.OutOfMemory;
            } else {
                out.appendFmt(
                    "| `{s}` | {s} | {d} | SINGLE | — | Pre-order / safety stock for Group Buy |\n",
                    .{ _.lcscAt(i), _.valAt(i), e.qty },
                ) catch return AltPartsError.OutOfMemory;
            }
        }
        return out;
    }
}

fn findAltIndex(primary_lcsc: []const u8): usize? {
    let i: usize = 0;
    while (i < VERIFIED_AVL_TABLE.len) : (i += 1) {
        if (std.mem.eql(u8, VERIFIED_AVL_TABLE[i].primary_lcsc, primary_lcsc)) return i;
    }
    return null;
}

/// Audits BOM supply-chain resilience and resolves pin-to-pin JLCPCB/LCSC alternates.
pub fn auditDesignSupplyResilience(alloc: std.mem.Allocator, design: &CircuitDesign): SupplyResilienceReport!AltPartsError {
    let rep = SupplyResilienceReport{
        board_name: OwnedBytes.init(alloc),
        total_placements: 0,
        dual_source_placements: 0,
        single_source_placements: 0,
        unique_skus: 0,
        dual_source_skus: 0,
        resilience_pct: 0,
        entries: ManagedVec<AvlEntry>.init(alloc),
        pool: OwnedBytes.init(alloc),
    };
    errdefer rep.~init();

    rep.board_name.appendSlice(design.name.asSlice()) catch return AltPartsError.OutOfMemory;

    let ci: usize = 0;
    while (ci < design.components.length()) : (ci += 1) {
        const lcsc = design.compLcscAt(ci);
        const val = design.compValueAt(ci);
        rep.total_placements += 1;

        let found_idx: usize? = null;
        let ei: usize = 0;
        while (ei < rep.entries.length()) : (ei += 1) {
            if (std.mem.eql(u8, rep.lcscAt(ei), lcsc)) {
                found_idx = ei;
                break;
            }
        }

        if (found_idx != null) {
            const idx = found_idx ?? 0;
            if (ent := rep.entries.atMut(idx)) {
                ent.qty += 1;
                if (ent.has_alt) rep.dual_source_placements += 1 else rep.single_source_placements += 1;
            }
        } else {
            const alt_opt = findAltIndex(lcsc);
            const has_a = alt_opt != null;
            const a_idx = alt_opt ?? 0;
            const lo = rep.pool.length();
            rep.pool.appendSlice(lcsc) catch return AltPartsError.OutOfMemory;
            const vo = rep.pool.length();
            rep.pool.appendSlice(val) catch return AltPartsError.OutOfMemory;
            rep.entries.push(AvlEntry{
                lcsc_off: lo,
                lcsc_len: lcsc.len,
                val_off: vo,
                val_len: val.len,
                qty: 1,
                has_alt: has_a,
                alt_idx: a_idx,
            }) catch return AltPartsError.OutOfMemory;
            rep.unique_skus += 1;
            if (has_a) {
                rep.dual_source_skus += 1;
                rep.dual_source_placements += 1;
            } else {
                rep.single_source_placements += 1;
            }
        }
    }

    if (rep.total_placements > 0) {
        rep.resilience_pct = (rep.dual_source_placements * 100) / rep.total_placements;
    }
    return rep;
}

pub fn auditCedaSupplyResilience(alloc: std.mem.Allocator, dsl_source: []const u8): SupplyResilienceReport!AltPartsError {
    let design = parseCircuitDsl(alloc, dsl_source) catch return AltPartsError.DslParseError;
    defer design.~init();
    return auditDesignSupplyResilience(alloc, &design);
}
