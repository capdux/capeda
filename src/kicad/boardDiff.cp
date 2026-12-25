// src/kicad/boardDiff.cp
// Semantic Hardware Engineering Change Order (ECO) Diff Engine:
// Compares two `.ceda` Code-as-Circuit designs (e.g. Base vs. PR branch in CapGit / Expert Review)
// and computes exact BOM additions/removals/value/LCSC changes, BOM cost delta, Netlist topology
// changes, Firmware GPIO pinout impact (`board_pins.h` breaking check), and PCB geometry changes.
// 100% Strict-RAII compliant (zero raw manual heap allocations).

import std from "std";
import { OwnedBytes, ManagedVec } from "cap:col";
import { CircuitDesign, parseCircuitDsl } from "../dsl/circuit.cp";

pub err DiffError {
    OutOfMemory,
    DslParseError,
}

pub enum ChangeKind: u8 {
    Added,
    Removed,
    Modified,
}

pub struct EcoItem {
    pub kind: ChangeKind,
    pub category_off: u32,
    pub category_len: u32,
    pub key_off: u32,
    pub key_len: u32,
    pub detail_off: u32,
    pub detail_len: u32,
}

pub struct HardwareEcoDiff {
    pub board_geometry_changed: bool,
    pub firmware_pins_changed: bool,
    pub comps_added: u32,
    pub comps_removed: u32,
    pub comps_modified: u32,
    pub nets_added: u32,
    pub nets_removed: u32,
    pub gpios_changed: u32,
    pub bom_delta_cents: i64,
    pub items: ManagedVec<EcoItem>,
    pub text: OwnedBytes,

    pub static fn init(alloc: std.mem.Allocator): HardwareEcoDiff {
        return HardwareEcoDiff{
            board_geometry_changed: false,
            firmware_pins_changed: false,
            comps_added: 0,
            comps_removed: 0,
            comps_modified: 0,
            nets_added: 0,
            nets_removed: 0,
            gpios_changed: 0,
            bom_delta_cents: 0,
            items: ManagedVec<EcoItem>.init(alloc),
            text: OwnedBytes.init(alloc),
        };
    }

    pub fn pushItem(*_, kind: ChangeKind, category: []const u8, key: []const u8, detail: []const u8): void!DiffError {
        const co: u32 = @intCast(_.text.length());
        _.text.appendSlice(category) catch return DiffError.OutOfMemory;
        const ko: u32 = @intCast(_.text.length());
        _.text.appendSlice(key) catch return DiffError.OutOfMemory;
        const d_off: u32 = @intCast(_.text.length());
        _.text.appendSlice(detail) catch return DiffError.OutOfMemory;

        _.items.push(EcoItem{
            kind: kind,
            category_off: co,
            category_len: @intCast(category.len),
            key_off: ko,
            key_len: @intCast(key.len),
            detail_off: d_off,
            detail_len: @intCast(detail.len),
        }) catch return DiffError.OutOfMemory;
    }

    pub fn catAt(idx: usize): []const u8 {
        if (it := _.items.get(idx)) return _.text.asSlice()[it.category_off .. it.category_off + it.category_len];
        return "";
    }

    pub fn keyAt(idx: usize): []const u8 {
        if (it := _.items.get(idx)) return _.text.asSlice()[it.key_off .. it.key_off + it.key_len];
        return "";
    }

    pub fn detailAt(idx: usize): []const u8 {
        if (it := _.items.get(idx)) return _.text.asSlice()[it.detail_off .. it.detail_off + it.detail_len];
        return "";
    }

    pub fn totalChanges(): usize {
        return _.items.length();
    }

    pub fn toJson(alloc: std.mem.Allocator): OwnedBytes!DiffError {
        let out = OwnedBytes.init(alloc);
        const geo_s: []const u8 = if (_.board_geometry_changed) "true" else "false";
        const fw_s: []const u8 = if (_.firmware_pins_changed) "true" else "false";
        out.appendFmt(
            "{{\"board_geometry_changed\":{s},\"firmware_pins_changed\":{s},\"comps_added\":{d},\"comps_removed\":{d},\"comps_modified\":{d},\"nets_added\":{d},\"nets_removed\":{d},\"gpios_changed\":{d},\"bom_delta_cents\":{d},\"total_changes\":{d},\"items\":[",
            .{
                geo_s, fw_s, _.comps_added, _.comps_removed, _.comps_modified,
                _.nets_added, _.nets_removed, _.gpios_changed, _.bom_delta_cents, _.items.length(),
            },
        ) catch return DiffError.OutOfMemory;

        let i: usize = 0;
        while (i < _.items.length()) : (i += 1) {
            const it = _.items.get(i) ?? continue;
            if (i > 0) out.appendSlice(",") catch return DiffError.OutOfMemory;
            const k_s: []const u8 = switch (it.kind) {
                ChangeKind.Added => "added",
                ChangeKind.Removed => "removed",
                ChangeKind.Modified => "modified",
            };
            out.appendFmt(
                "{{\"kind\":\"{s}\",\"category\":\"{s}\",\"key\":\"{s}\",\"detail\":\"{s}\"}}",
                .{ k_s, _.catAt(i), _.keyAt(i), _.detailAt(i) },
            ) catch return DiffError.OutOfMemory;
        }
        out.appendSlice("]}") catch return DiffError.OutOfMemory;
        return out;
    }

    pub fn toMarkdown(alloc: std.mem.Allocator, base_label: []const u8, head_label: []const u8): OwnedBytes!DiffError {
        let out = OwnedBytes.init(alloc);
        const fw_flag: []const u8 = if (_.firmware_pins_changed) "YES (rebuild firmware!)" else "No";
        const geo_flag: []const u8 = if (_.board_geometry_changed) "YES (re-check 3D enclosure!)" else "No";
        out.appendFmt(
            "# Hardware ECO Diff: `{s}` -> `{s}`\n\n- **BOM Changes**: +{d} added, -{d} removed, ~{d} modified (Cost delta: {d} cents)\n- **Netlist Changes**: +{d} added, -{d} removed\n- **Firmware `board_pins.h` Impact**: {s} ({d} GPIO delta)\n- **Board Outline / Layers Changed**: {s}\n\n",
            .{
                base_label, head_label,
                _.comps_added, _.comps_removed, _.comps_modified, _.bom_delta_cents,
                _.nets_added, _.nets_removed, fw_flag, _.gpios_changed, geo_flag,
            },
        ) catch return DiffError.OutOfMemory;

        if (_.items.length() == 0) {
            out.appendSlice("No electrical, BOM, or mechanical changes detected.\n") catch return DiffError.OutOfMemory;
            return out;
        }
        out.appendSlice("| Change | Category | Target | Detail |\n|---|---|---|---|\n") catch return DiffError.OutOfMemory;
        let i: usize = 0;
        while (i < _.items.length()) : (i += 1) {
            const it = _.items.get(i) ?? continue;
            const badge: []const u8 = switch (it.kind) {
                ChangeKind.Added => "+ ADDED",
                ChangeKind.Removed => "- REMOVED",
                ChangeKind.Modified => "~ MODIFIED",
            };
            out.appendFmt("| **{s}** | `{s}` | `{s}` | {s} |\n", .{ badge, _.catAt(i), _.keyAt(i), _.detailAt(i) }) catch return DiffError.OutOfMemory;
        }
        return out;
    }

    ~init() {
        _.items.~init();
        _.text.~init();
    }
}

fn eqStr(a: []const u8, b: []const u8): bool {
    return std.mem.eql(u8, a, b);
}

fn findCompByRef(d: &CircuitDesign, ref_name: []const u8): usize? {
    let i: usize = 0;
    while (i < d.components.length()) : (i += 1) {
        if (eqStr(d.compRefAt(i), ref_name)) return i;
    }
    return null;
}

fn findNetByName(d: &CircuitDesign, net_name: []const u8): usize? {
    let i: usize = 0;
    while (i < d.nets.length()) : (i += 1) {
        if (eqStr(d.netNameAt(i), net_name)) return i;
    }
    return null;
}

fn findGpioByMacro(d: &CircuitDesign, macro_name: []const u8): usize? {
    let i: usize = 0;
    while (i < d.gpios.length()) : (i += 1) {
        if (eqStr(d.gpioMacroAt(i), macro_name)) return i;
    }
    return null;
}

fn sumBomCents(d: &CircuitDesign): i64 {
    let tot: i64 = 0;
    let i: usize = 0;
    while (i < d.components.length()) : (i += 1) {
        if (c := d.components.get(i)) tot += @as(i64, @intCast(c.unit_price_cents));
    }
    return tot;
}

/// Computes semantic Hardware ECO diff between two parsed `CircuitDesign` instances.
pub fn diffCircuitDesigns(alloc: std.mem.Allocator, base: &CircuitDesign, head: &CircuitDesign): HardwareEcoDiff!DiffError {
    let eco = HardwareEcoDiff.init(alloc);
    eco.bom_delta_cents = sumBomCents(head) - sumBomCents(base);

    // 1. Board geometry & layer count check
    if (@abs(base.width_mm - head.width_mm) > 0.05 ||
        @abs(base.height_mm - head.height_mm) > 0.05 ||
        base.layers != head.layers ||
        base.is_circular != head.is_circular ||
        @abs(base.corner_chamfer_mm - head.corner_chamfer_mm) > 0.05)
    {
        eco.board_geometry_changed = true;
        let gbuf: [160]u8 = undefined;
        const gdet = std.fmt.bufPrint(
            &gbuf,
            "{d:.1}x{d:.1}mm {d}L (ch={d:.1}) -> {d:.1}x{d:.1}mm {d}L (ch={d:.1})",
            .{ base.width_mm, base.height_mm, base.layers, base.corner_chamfer_mm, head.width_mm, head.height_mm, head.layers, head.corner_chamfer_mm },
        ) catch "geometry changed";
        eco.pushItem(ChangeKind.Modified, "BOARD", head.name.asSlice(), gdet)?;
    }

    // 2. Component / BOM additions & modifications
    let hi: usize = 0;
    while (hi < head.components.length()) : (hi += 1) {
        const ref_n = head.compRefAt(hi);
        const h_val = head.compValueAt(hi);
        const h_lcsc = head.compLcscAt(hi);
        const h_fp = head.compFootprintAt(hi);
        if (bi := findCompByRef(base, ref_n)) {
            const b_val = base.compValueAt(bi);
            const b_lcsc = base.compLcscAt(bi);
            const b_fp = base.compFootprintAt(bi);
            if (!eqStr(b_val, h_val) || !eqStr(b_lcsc, h_lcsc) || !eqStr(b_fp, h_fp)) {
                eco.comps_modified += 1;
                let dbuf: [192]u8 = undefined;
                const det = std.fmt.bufPrint(&dbuf, "{s}({s}) -> {s}({s})", .{ b_val, b_lcsc, h_val, h_lcsc }) catch "component changed";
                eco.pushItem(ChangeKind.Modified, "BOM", ref_n, det)?;
            }
        } else {
            eco.comps_added += 1;
            let dbuf: [160]u8 = undefined;
            const det = std.fmt.bufPrint(&dbuf, "{s} LCSC:{s} ({s})", .{ h_val, h_lcsc, h_fp }) catch "added part";
            eco.pushItem(ChangeKind.Added, "BOM", ref_n, det)?;
        }
    }

    // 3. Component removals
    let bi: usize = 0;
    while (bi < base.components.length()) : (bi += 1) {
        const ref_n = base.compRefAt(bi);
        if (findCompByRef(head, ref_n) == null) {
            eco.comps_removed += 1;
            let dbuf: [160]u8 = undefined;
            const det = std.fmt.bufPrint(&dbuf, "{s} LCSC:{s}", .{ base.compValueAt(bi), base.compLcscAt(bi) }) catch "removed part";
            eco.pushItem(ChangeKind.Removed, "BOM", ref_n, det)?;
        }
    }

    // 4. Netlist additions & removals
    let hni: usize = 0;
    while (hni < head.nets.length()) : (hni += 1) {
        const nm = head.netNameAt(hni);
        if (findNetByName(base, nm) == null) {
            eco.nets_added += 1;
            eco.pushItem(ChangeKind.Added, "NET", nm, "new electrical net")?;
        }
    }
    let bni: usize = 0;
    while (bni < base.nets.length()) : (bni += 1) {
        const nm = base.netNameAt(bni);
        if (findNetByName(head, nm) == null) {
            eco.nets_removed += 1;
            eco.pushItem(ChangeKind.Removed, "NET", nm, "removed electrical net")?;
        }
    }

    // 5. Firmware GPIO pinout impact
    let hgi: usize = 0;
    while (hgi < head.gpios.length()) : (hgi += 1) {
        const hg = head.gpios.get(hgi) ?? continue;
        const m_name = head.gpioMacroAt(hgi);
        if (bgi := findGpioByMacro(base, m_name)) {
            const bg = base.gpios.get(bgi) ?? continue;
            if (bg.gpio_num != hg.gpio_num) {
                eco.firmware_pins_changed = true;
                eco.gpios_changed += 1;
                let gbuf: [96]u8 = undefined;
                const det = std.fmt.bufPrint(&gbuf, "GPIO{d} -> GPIO{d}", .{ bg.gpio_num, hg.gpio_num }) catch "gpio remapped";
                eco.pushItem(ChangeKind.Modified, "GPIO", m_name, det)?;
            }
        } else {
            eco.firmware_pins_changed = true;
            eco.gpios_changed += 1;
            let gbuf: [96]u8 = undefined;
            const det = std.fmt.bufPrint(&gbuf, "GPIO{d} ({s})", .{ hg.gpio_num, head.gpioNetAt(hgi) }) catch "gpio added";
            eco.pushItem(ChangeKind.Added, "GPIO", m_name, det)?;
        }
    }
    let bgi: usize = 0;
    while (bgi < base.gpios.length()) : (bgi += 1) {
        const bg = base.gpios.get(bgi) ?? continue;
        const m_name = base.gpioMacroAt(bgi);
        if (findGpioByMacro(head, m_name) == null) {
            eco.firmware_pins_changed = true;
            eco.gpios_changed += 1;
            let gbuf: [96]u8 = undefined;
            const det = std.fmt.bufPrint(&gbuf, "removed GPIO{d}", .{bg.gpio_num}) catch "gpio removed";
            eco.pushItem(ChangeKind.Removed, "GPIO", m_name, det)?;
        }
    }

    return eco;
}

/// Convenience helper: parses two `.ceda` DSL strings and produces a complete `HardwareEcoDiff`.
pub fn diffCedaSources(alloc: std.mem.Allocator, base_dsl: []const u8, head_dsl: []const u8): HardwareEcoDiff!DiffError {
    let base = parseCircuitDsl(alloc, base_dsl) catch return DiffError.DslParseError;
    defer base.~init();
    let head = parseCircuitDsl(alloc, head_dsl) catch return DiffError.DslParseError;
    defer head.~init();
    return diffCircuitDesigns(alloc, &base, &head);
}
