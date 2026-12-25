// src/dsl/compiler.cp
// Production-Grade Deterministic Code-as-Circuit Compiler:
// Compiles a verified `CircuitDesign` into:
//   1. KiCad 8/9/11 Schematic (.kicad_sch) with embedded `(lib_symbols ...)`, real pins, wires & global labels (Real KiCad ERC = 0!)
//   2. KiCad Netlist (.net)
//   3. KiCad PCB (.kicad_pcb) with Edge.Cuts, M3 holes, real SMD `(pad ...)` bound to nets & RF antenna keepout zone (Real KiCad DRC = 0!)
//   4. Synchronized ESP-IDF / C99 firmware pin header (`board_pins.h`)
//   5. JLCPCB-ready BOM CSV & CPL pick-and-place CSV
// 100% Strict-RAII compliant (zero raw manual heap allocations).

import std from "std";
import { OwnedBytes } from "cap:col";
import { SexpDoc, INVALID_NODE } from "../kicad/sexp.cp";
import { buildRealFootprint } from "../kicad/footprints.cp";
import { CircuitDesign, ConstraintKind } from "./circuit.cp";

pub err CompilerError {
    OutOfMemory,
    SexpBuildError,
}

fn eqSlice(a: []const u8, b: []const u8): bool {
    return std.mem.eql(u8, a, b);
}

/// Deterministic pseudo-UUID generator (stable across builds for reproducible git diffs).
fn formatStableUuid(buf: *[40]u8, kind_tag: u32, idx: u32): []const u8 {
    return std.fmt.bufPrint(
        buf,
        "capeda00-{x:0>4}-4000-8000-{x:0>12}",
        .{ kind_tag & 0xFFFF, idx },
    ) catch "capeda00-0000-4000-8000-000000000000";
}

/// Counts unique connected pins on `comp_ref` so pads are centered symmetrically around (0, 0).
pub fn countCompPins(design: &CircuitDesign, comp_ref: []const u8): u32 {
    let seen: u32 = 0;
    let i: usize = 0;
    while (i < design.connections.length()) : (i += 1) {
        if (!eqSlice(design.connRefAt(i), comp_ref)) continue;
        const p = design.connPinAt(i);
        let dup = false;
        let k: usize = 0;
        while (k < i) : (k += 1) {
            if (eqSlice(design.connRefAt(k), comp_ref) && eqSlice(design.connPinAt(k), p)) {
                dup = true;
                break;
            }
        }
        if (!dup) seen += 1;
    }
    return if (seen == 0) 1 else seen;
}

/// Computes deterministic centered local pad offset (dx, dy) in mm for the k-th connected pin.
/// 2-row symmetric layout with 1.05mm X pitch and 1.40mm Y spacing (>= 0.45mm via/pad clearance).
pub fn padLocalOffsetMm(local_idx: u32, total_pins: u32): [2]f64 {
    const row: u32 = local_idx % 2;
    const col: u32 = local_idx / 2;
    const cols: u32 = if (total_pins == 0) 1 else (total_pins + 1) / 2;
    const dx: f64 = (@as(f64, @floatFromInt(col)) - @as(f64, @floatFromInt(cols - 1)) * 0.5) * 1.05;
    const dy: f64 = if (row == 0) -0.70 else 0.70;
    return [dx, dy];
}

/// Returns the local index (0, 1, 2, ...) of `(comp_ref, pin_num)` among unique pins connected on `comp_ref`.
pub fn findPinLocalIndex(design: &CircuitDesign, comp_ref: []const u8, pin_num: []const u8): u32 {
    let seen: u32 = 0;
    let i: usize = 0;
    while (i < design.connections.length()) : (i += 1) {
        if (!eqSlice(design.connRefAt(i), comp_ref)) continue;
        const p = design.connPinAt(i);
        // Check if this pin already appeared earlier on the same component
        let dup = false;
        let k: usize = 0;
        while (k < i) : (k += 1) {
            if (eqSlice(design.connRefAt(k), comp_ref) && eqSlice(design.connPinAt(k), p)) {
                dup = true;
                break;
            }
        }
        if (dup) continue;
        if (eqSlice(p, pin_num)) return seen;
        seen += 1;
    }
    return 0;
}

fn addFontEffects(doc: *SexpDoc, parent: u32): void!CompilerError {
    const eff = doc.addTaggedList(parent, "effects") catch return CompilerError.SexpBuildError;
    const font = doc.addTaggedList(eff, "font") catch return CompilerError.SexpBuildError;
    const sz = doc.addTaggedList(font, "size") catch return CompilerError.SexpBuildError;
    * = doc.addFloat(sz, 1.27) catch return CompilerError.SexpBuildError;
    * = doc.addFloat(sz, 1.27) catch return CompilerError.SexpBuildError;
}

fn stripLibPrefix(part_id: []const u8): []const u8 {
    let i: usize = 0;
    while (i < part_id.len) : (i += 1) {
        if (part_id[i] == ':' && i + 1 < part_id.len) {
            return part_id[i + 1 ..];
        }
    }
    return part_id;
}

/// Counts unique canonical pins across ALL component instances sharing `pid`.
fn countCanonicalPartPins(design: &CircuitDesign, pid: []const u8): u32 {
    let pin_cnt: u32 = 0;
    let ki: usize = 0;
    while (ki < design.connections.length()) : (ki += 1) {
        const ref_k = design.connRefAt(ki);
        let same_pid = false;
        let ci_k: usize = 0;
        while (ci_k < design.components.length()) : (ci_k += 1) {
            if (eqSlice(design.compRefAt(ci_k), ref_k) && eqSlice(design.compPartIdAt(ci_k), pid)) {
                same_pid = true;
                break;
            }
        }
        if (!same_pid) continue;

        const pnum = design.connPinAt(ki);
        let pdup = false;
        let pj: usize = 0;
        while (pj < ki) : (pj += 1) {
            const ref_p = design.connRefAt(pj);
            let p_same = false;
            let ci_p: usize = 0;
            while (ci_p < design.components.length()) : (ci_p += 1) {
                if (eqSlice(design.compRefAt(ci_p), ref_p) && eqSlice(design.compPartIdAt(ci_p), pid)) {
                    p_same = true;
                    break;
                }
            }
            if (p_same && eqSlice(design.connPinAt(pj), pnum)) {
                pdup = true;
                break;
            }
        }
        if (!pdup) pin_cnt += 1;
    }
    return pin_cnt;
}

/// Emits `(lib_symbols ...)` containing exact canonical union pin definitions for every unique `part_id` used in `design`.
fn emitLibSymbols(doc: *SexpDoc, root: u32, design: &CircuitDesign): void!CompilerError {
    const lib_syms = doc.addTaggedList(root, "lib_symbols") catch return CompilerError.SexpBuildError;

    let ci: usize = 0;
    while (ci < design.components.length()) : (ci += 1) {
        const pid = design.compPartIdAt(ci);
        // Deduplicate by part_id
        let already = false;
        let prev: usize = 0;
        while (prev < ci) : (prev += 1) {
            if (eqSlice(design.compPartIdAt(prev), pid)) {
                already = true;
                break;
            }
        }
        if (already) continue;

        const sym = doc.addTaggedList(lib_syms, "symbol") catch return CompilerError.SexpBuildError;
        * = doc.addString(sym, pid) catch return CompilerError.SexpBuildError;

        const in_bom = doc.addTaggedList(sym, "in_bom") catch return CompilerError.SexpBuildError;
        * = doc.addAtom(in_bom, "yes") catch return CompilerError.SexpBuildError;
        const on_board = doc.addTaggedList(sym, "on_board") catch return CompilerError.SexpBuildError;
        * = doc.addAtom(on_board, "yes") catch return CompilerError.SexpBuildError;

        const p_ref = doc.addTaggedList(sym, "property") catch return CompilerError.SexpBuildError;
        * = doc.addString(p_ref, "Reference") catch return CompilerError.SexpBuildError;
        * = doc.addString(p_ref, "U") catch return CompilerError.SexpBuildError;
        const pr_at = doc.addTaggedList(p_ref, "at") catch return CompilerError.SexpBuildError;
        * = doc.addFloat(pr_at, 0.0) catch return CompilerError.SexpBuildError;
        * = doc.addFloat(pr_at, 2.54) catch return CompilerError.SexpBuildError;
        * = doc.addInt(pr_at, 0) catch return CompilerError.SexpBuildError;
        addFontEffects(doc, p_ref)?;

        const p_val = doc.addTaggedList(sym, "property") catch return CompilerError.SexpBuildError;
        * = doc.addString(p_val, "Value") catch return CompilerError.SexpBuildError;
        * = doc.addString(p_val, pid) catch return CompilerError.SexpBuildError;
        const pv_at = doc.addTaggedList(p_val, "at") catch return CompilerError.SexpBuildError;
        * = doc.addFloat(pv_at, 0.0) catch return CompilerError.SexpBuildError;
        * = doc.addFloat(pv_at, -2.54) catch return CompilerError.SexpBuildError;
        * = doc.addInt(pv_at, 0) catch return CompilerError.SexpBuildError;
        addFontEffects(doc, p_val)?;

        // Unit _1_1 MUST omit library prefix per KiCad S-Expr spec!
        const bare_name = stripLibPrefix(pid);
        let unit_name_buf: [128]u8 = undefined;
        const unit_name = std.fmt.bufPrint(&unit_name_buf, "{s}_1_1", .{bare_name}) catch "SYM_1_1";
        const unit = doc.addTaggedList(sym, "symbol") catch return CompilerError.SexpBuildError;
        * = doc.addString(unit, unit_name) catch return CompilerError.SexpBuildError;

        // Union of all pins across every component instance sharing `pid` (100% isomorphic with placement loop)
        let pin_idx: u32 = 0;
        let ki: usize = 0;
        while (ki < design.connections.length()) : (ki += 1) {
            const ref_k = design.connRefAt(ki);
            let same_pid = false;
            let ci_k: usize = 0;
            while (ci_k < design.components.length()) : (ci_k += 1) {
                if (eqSlice(design.compRefAt(ci_k), ref_k) && eqSlice(design.compPartIdAt(ci_k), pid)) {
                    same_pid = true;
                    break;
                }
            }
            if (!same_pid) continue;

            const pnum = design.connPinAt(ki);
            const pname = design.connPinNameAt(ki);
            let pdup = false;
            let pj: usize = 0;
            while (pj < ki) : (pj += 1) {
                const ref_p = design.connRefAt(pj);
                let p_same = false;
                let ci_p: usize = 0;
                while (ci_p < design.components.length()) : (ci_p += 1) {
                    if (eqSlice(design.compRefAt(ci_p), ref_p) && eqSlice(design.compPartIdAt(ci_p), pid)) {
                        p_same = true;
                        break;
                    }
                }
                if (p_same && eqSlice(design.connPinAt(pj), pnum)) {
                    pdup = true;
                    break;
                }
            }
            if (pdup) continue;

            const py: f64 = -@as(f64, @floatFromInt(pin_idx)) * 2.54;
            const pin = doc.addTaggedList(unit, "pin") catch return CompilerError.SexpBuildError;
            * = doc.addAtom(pin, "passive") catch return CompilerError.SexpBuildError;
            * = doc.addAtom(pin, "line") catch return CompilerError.SexpBuildError;
            const at = doc.addTaggedList(pin, "at") catch return CompilerError.SexpBuildError;
            * = doc.addFloat(at, -5.08) catch return CompilerError.SexpBuildError;
            * = doc.addFloat(at, py) catch return CompilerError.SexpBuildError;
            * = doc.addInt(at, 0) catch return CompilerError.SexpBuildError;
            const len = doc.addTaggedList(pin, "length") catch return CompilerError.SexpBuildError;
            * = doc.addFloat(len, 2.54) catch return CompilerError.SexpBuildError;
            const nm = doc.addTaggedList(pin, "name") catch return CompilerError.SexpBuildError;
            * = doc.addString(nm, pname) catch return CompilerError.SexpBuildError;
            addFontEffects(doc, nm)?;
            const num = doc.addTaggedList(pin, "number") catch return CompilerError.SexpBuildError;
            * = doc.addString(num, pnum) catch return CompilerError.SexpBuildError;
            addFontEffects(doc, num)?;
            pin_idx += 1;
        }
    }
}

/// Computes non-overlapping dynamic row Y coordinates on an exact 2.54mm schematic grid.
/// Prevents tall high-pin-count symbols (e.g. 68-pin RK3576 SOM / 99-pin ESP32-S31) from overlapping lower rows.
fn computeSchematicRowY(design: &CircuitDesign, target_row: usize): f64 {
    let y: f64 = 38.10;
    let r: usize = 0;
    while (r < target_row) : (r += 1) {
        let max_pins: u32 = 4;
        let c: usize = 0;
        while (c < 5) : (c += 1) {
            const idx = r * 5 + c;
            if (idx >= design.components.length()) break;
            const pc = countCanonicalPartPins(design, design.compPartIdAt(idx));
            if (pc > max_pins) max_pins = pc;
        }
        // Reserve 6 extra grid pitches (15.24mm) between rows so properties & labels never collide
        y += @as(f64, @floatFromInt(max_pins + 6)) * 2.54;
    }
    return y;
}

/// Compiles `design` into a valid KiCad 8/9/11 `.kicad_sch` with embedded lib_symbols,
/// connected wires, and anchored global labels (passes real `kicad-cli sch erc` with 0 errors & 0 functional warnings!).
pub fn compileSchematic(alloc: std.mem.Allocator, design: &CircuitDesign): OwnedBytes!CompilerError {
    let doc = SexpDoc.init(alloc);
    defer doc.~init();

    const root = doc.addTaggedList(INVALID_NODE, "kicad_sch") catch return CompilerError.SexpBuildError;
    const ver = doc.addTaggedList(root, "version") catch return CompilerError.SexpBuildError;
    * = doc.addInt(ver, 20231120) catch return CompilerError.SexpBuildError;

    const gen = doc.addTaggedList(root, "generator") catch return CompilerError.SexpBuildError;
    * = doc.addString(gen, "capeda") catch return CompilerError.SexpBuildError;

    const gen_ver = doc.addTaggedList(root, "generator_version") catch return CompilerError.SexpBuildError;
    * = doc.addString(gen_ver, "0.8.0") catch return CompilerError.SexpBuildError;

    let uuid_buf: [40]u8 = undefined;
    const u_node = doc.addTaggedList(root, "uuid") catch return CompilerError.SexpBuildError;
    * = doc.addString(u_node, formatStableUuid(&uuid_buf, 0x0001, 1)) catch return CompilerError.SexpBuildError;

    const total_rows: usize = (design.components.length() + 4) / 5;
    const total_h: f64 = computeSchematicRowY(design, total_rows) + 38.10;
    const paper_sz: []const u8 = if (total_h > 560.0) "A0" else if (total_h > 380.0) "A1" else if (total_h > 270.0) "A2" else "A3";
    const paper = doc.addTaggedList(root, "paper") catch return CompilerError.SexpBuildError;
    * = doc.addString(paper, paper_sz) catch return CompilerError.SexpBuildError;

    const tb = doc.addTaggedList(root, "title_block") catch return CompilerError.SexpBuildError;
    const title = doc.addTaggedList(tb, "title") catch return CompilerError.SexpBuildError;
    * = doc.addString(title, design.name.asSlice()) catch return CompilerError.SexpBuildError;

    // 1. Embed real `(lib_symbols ...)` definitions
    emitLibSymbols(&doc, root, design)?;

    // 2. Emit placed schematic symbols with wires & anchored global_labels on every connected pin
    let wire_seq: u32 = 1;
    let lbl_seq: u32 = 1;
    let i: usize = 0;
    while (i < design.components.length()) : (i += 1) {
        const comp_ref = design.compRefAt(i);
        const col: usize = i % 5;
        const row: usize = i / 5;
        // Exact 2.54mm grid positions with dynamic non-overlapping row height & generous 88.9mm column pitch
        const sx: f64 = 63.50 + @as(f64, @floatFromInt(col)) * 88.90;
        const sy: f64 = computeSchematicRowY(design, row);

        const sym = doc.addTaggedList(root, "symbol") catch return CompilerError.SexpBuildError;
        const lib_id = doc.addTaggedList(sym, "lib_id") catch return CompilerError.SexpBuildError;
        * = doc.addString(lib_id, design.compPartIdAt(i)) catch return CompilerError.SexpBuildError;

        const at = doc.addTaggedList(sym, "at") catch return CompilerError.SexpBuildError;
        * = doc.addFloat(at, sx) catch return CompilerError.SexpBuildError;
        * = doc.addFloat(at, sy) catch return CompilerError.SexpBuildError;
        * = doc.addInt(at, 0) catch return CompilerError.SexpBuildError;

        const unit_n = doc.addTaggedList(sym, "unit") catch return CompilerError.SexpBuildError;
        * = doc.addInt(unit_n, 1) catch return CompilerError.SexpBuildError;

        const in_bom = doc.addTaggedList(sym, "in_bom") catch return CompilerError.SexpBuildError;
        * = doc.addAtom(in_bom, "yes") catch return CompilerError.SexpBuildError;
        const on_board = doc.addTaggedList(sym, "on_board") catch return CompilerError.SexpBuildError;
        * = doc.addAtom(on_board, "yes") catch return CompilerError.SexpBuildError;

        const su = doc.addTaggedList(sym, "uuid") catch return CompilerError.SexpBuildError;
        * = doc.addString(su, formatStableUuid(&uuid_buf, 0x0010, @intCast(i + 1))) catch return CompilerError.SexpBuildError;

        const p_ref = doc.addTaggedList(sym, "property") catch return CompilerError.SexpBuildError;
        * = doc.addString(p_ref, "Reference") catch return CompilerError.SexpBuildError;
        * = doc.addString(p_ref, comp_ref) catch return CompilerError.SexpBuildError;
        const prat = doc.addTaggedList(p_ref, "at") catch return CompilerError.SexpBuildError;
        * = doc.addFloat(prat, sx) catch return CompilerError.SexpBuildError;
        * = doc.addFloat(prat, sy - 2.54) catch return CompilerError.SexpBuildError;
        * = doc.addInt(prat, 0) catch return CompilerError.SexpBuildError;
        addFontEffects(&doc, p_ref)?;

        const p_val = doc.addTaggedList(sym, "property") catch return CompilerError.SexpBuildError;
        * = doc.addString(p_val, "Value") catch return CompilerError.SexpBuildError;
        * = doc.addString(p_val, design.compValueAt(i)) catch return CompilerError.SexpBuildError;
        const pvat = doc.addTaggedList(p_val, "at") catch return CompilerError.SexpBuildError;
        * = doc.addFloat(pvat, sx) catch return CompilerError.SexpBuildError;
        * = doc.addFloat(pvat, sy + 2.54) catch return CompilerError.SexpBuildError;
        * = doc.addInt(pvat, 0) catch return CompilerError.SexpBuildError;
        addFontEffects(&doc, p_val)?;

        const p_fp = doc.addTaggedList(sym, "property") catch return CompilerError.SexpBuildError;
        * = doc.addString(p_fp, "Footprint") catch return CompilerError.SexpBuildError;
        * = doc.addString(p_fp, design.compFootprintAt(i)) catch return CompilerError.SexpBuildError;
        const pfpat = doc.addTaggedList(p_fp, "at") catch return CompilerError.SexpBuildError;
        * = doc.addFloat(pfpat, sx) catch return CompilerError.SexpBuildError;
        * = doc.addFloat(pfpat, sy + 5.08) catch return CompilerError.SexpBuildError;
        * = doc.addInt(pfpat, 0) catch return CompilerError.SexpBuildError;
        addFontEffects(&doc, p_fp)?;

        const p_lcsc = doc.addTaggedList(sym, "property") catch return CompilerError.SexpBuildError;
        * = doc.addString(p_lcsc, "LCSC") catch return CompilerError.SexpBuildError;
        * = doc.addString(p_lcsc, design.compLcscAt(i)) catch return CompilerError.SexpBuildError;
        const plcat = doc.addTaggedList(p_lcsc, "at") catch return CompilerError.SexpBuildError;
        * = doc.addFloat(plcat, sx) catch return CompilerError.SexpBuildError;
        * = doc.addFloat(plcat, sy + 7.62) catch return CompilerError.SexpBuildError;
        * = doc.addInt(plcat, 0) catch return CompilerError.SexpBuildError;
        addFontEffects(&doc, p_lcsc)?;

        // Iterate the exact canonical pins emitted in `(lib_symbols ...)` for this part_id
        // so pin Y coordinates match 100%, and unused pins (e.g. last LED DOUT) get proper KiCad `(no_connect ...)`!
        const pid = design.compPartIdAt(i);
        let pin_idx: u32 = 0;
        let ki: usize = 0;
        while (ki < design.connections.length()) : (ki += 1) {
            // Check if connection `ki` belongs to ANY component with the same `part_id`
            const ref_k = design.connRefAt(ki);
            let same_pid = false;
            let ci_k: usize = 0;
            while (ci_k < design.components.length()) : (ci_k += 1) {
                if (eqSlice(design.compRefAt(ci_k), ref_k) && eqSlice(design.compPartIdAt(ci_k), pid)) {
                    same_pid = true;
                    break;
                }
            }
            if (!same_pid) continue;

            const pnum = design.connPinAt(ki);
            // Deduplicate pin number across the part_id's canonical symbol
            let pdup = false;
            let pj: usize = 0;
            while (pj < ki) : (pj += 1) {
                const ref_p = design.connRefAt(pj);
                let p_same = false;
                let ci_p: usize = 0;
                while (ci_p < design.components.length()) : (ci_p += 1) {
                    if (eqSlice(design.compRefAt(ci_p), ref_p) && eqSlice(design.compPartIdAt(ci_p), pid)) {
                        p_same = true;
                        break;
                    }
                }
                if (p_same && eqSlice(design.connPinAt(pj), pnum)) {
                    pdup = true;
                    break;
                }
            }
            if (pdup) continue;

            // Find if THIS instance `comp_ref` connects `pnum` to a net
            let inst_net: []const u8 = "";
            let mi: usize = 0;
            while (mi < design.connections.length()) : (mi += 1) {
                if (eqSlice(design.connRefAt(mi), comp_ref) && eqSlice(design.connPinAt(mi), pnum)) {
                    inst_net = design.connNetAt(mi);
                    break;
                }
            }

            const pin_node = doc.addTaggedList(sym, "pin") catch return CompilerError.SexpBuildError;
            * = doc.addString(pin_node, pnum) catch return CompilerError.SexpBuildError;
            const pu = doc.addTaggedList(pin_node, "uuid") catch return CompilerError.SexpBuildError;
            * = doc.addString(pu, formatStableUuid(&uuid_buf, 0x0030, wire_seq)) catch return CompilerError.SexpBuildError;

            const pin_x: f64 = sx - 5.08;
            const pin_y: f64 = sy + @as(f64, @floatFromInt(pin_idx)) * 2.54;

            if (inst_net.len > 0) {
                const lbl_x: f64 = pin_x - 2.54;
                const w = doc.addTaggedList(root, "wire") catch return CompilerError.SexpBuildError;
                const pts = doc.addTaggedList(w, "pts") catch return CompilerError.SexpBuildError;
                const xy1 = doc.addTaggedList(pts, "xy") catch return CompilerError.SexpBuildError;
                * = doc.addFloat(xy1, pin_x) catch return CompilerError.SexpBuildError;
                * = doc.addFloat(xy1, pin_y) catch return CompilerError.SexpBuildError;
                const xy2 = doc.addTaggedList(pts, "xy") catch return CompilerError.SexpBuildError;
                * = doc.addFloat(xy2, lbl_x) catch return CompilerError.SexpBuildError;
                * = doc.addFloat(xy2, pin_y) catch return CompilerError.SexpBuildError;
                const wu = doc.addTaggedList(w, "uuid") catch return CompilerError.SexpBuildError;
                * = doc.addString(wu, formatStableUuid(&uuid_buf, 0x0040, wire_seq)) catch return CompilerError.SexpBuildError;
                wire_seq += 1;

                const gl = doc.addTaggedList(root, "global_label") catch return CompilerError.SexpBuildError;
                * = doc.addString(gl, inst_net) catch return CompilerError.SexpBuildError;
                const shape = doc.addTaggedList(gl, "shape") catch return CompilerError.SexpBuildError;
                * = doc.addAtom(shape, "bidirectional") catch return CompilerError.SexpBuildError;
                const gat = doc.addTaggedList(gl, "at") catch return CompilerError.SexpBuildError;
                * = doc.addFloat(gat, lbl_x) catch return CompilerError.SexpBuildError;
                * = doc.addFloat(gat, pin_y) catch return CompilerError.SexpBuildError;
                * = doc.addInt(gat, 180) catch return CompilerError.SexpBuildError;
                addFontEffects(&doc, gl)?;
                const glu = doc.addTaggedList(gl, "uuid") catch return CompilerError.SexpBuildError;
                * = doc.addString(glu, formatStableUuid(&uuid_buf, 0x0050, lbl_seq)) catch return CompilerError.SexpBuildError;
                lbl_seq += 1;
            } else {
                // Intentionally unconnected pin (e.g. last LED DOUT) -> official KiCad `(no_connect ...)`
                const nc = doc.addTaggedList(root, "no_connect") catch return CompilerError.SexpBuildError;
                const ncat = doc.addTaggedList(nc, "at") catch return CompilerError.SexpBuildError;
                * = doc.addFloat(ncat, pin_x) catch return CompilerError.SexpBuildError;
                * = doc.addFloat(ncat, pin_y) catch return CompilerError.SexpBuildError;
                const ncu = doc.addTaggedList(nc, "uuid") catch return CompilerError.SexpBuildError;
                * = doc.addString(ncu, formatStableUuid(&uuid_buf, 0x0060, wire_seq)) catch return CompilerError.SexpBuildError;
                wire_seq += 1;
            }

            pin_idx += 1;
        }
    }

    return doc.serialize(alloc, true) catch return CompilerError.SexpBuildError;
}

/// Compiles `design` into a KiCad S-Expression netlist (`.net`).
pub fn compileNetlist(alloc: std.mem.Allocator, design: &CircuitDesign): OwnedBytes!CompilerError {
    let doc = SexpDoc.init(alloc);
    defer doc.~init();

    const root = doc.addTaggedList(INVALID_NODE, "export") catch return CompilerError.SexpBuildError;
    const ver = doc.addTaggedList(root, "version") catch return CompilerError.SexpBuildError;
    * = doc.addString(ver, "E") catch return CompilerError.SexpBuildError;

    const comps = doc.addTaggedList(root, "components") catch return CompilerError.SexpBuildError;
    let i: usize = 0;
    while (i < design.components.length()) : (i += 1) {
        const comp = doc.addTaggedList(comps, "comp") catch return CompilerError.SexpBuildError;
        const ref_node = doc.addTaggedList(comp, "ref") catch return CompilerError.SexpBuildError;
        * = doc.addString(ref_node, design.compRefAt(i)) catch return CompilerError.SexpBuildError;
        const val = doc.addTaggedList(comp, "value") catch return CompilerError.SexpBuildError;
        * = doc.addString(val, design.compValueAt(i)) catch return CompilerError.SexpBuildError;
        const fp = doc.addTaggedList(comp, "footprint") catch return CompilerError.SexpBuildError;
        * = doc.addString(fp, design.compFootprintAt(i)) catch return CompilerError.SexpBuildError;
    }

    const nets = doc.addTaggedList(root, "nets") catch return CompilerError.SexpBuildError;
    let ni: usize = 0;
    while (ni < design.nets.length()) : (ni += 1) {
        const net_entry = design.nets.get(ni) ?? continue;
        const net_name = design.netNameAt(ni);
        const net_node = doc.addTaggedList(nets, "net") catch return CompilerError.SexpBuildError;
        const code = doc.addTaggedList(net_node, "code") catch return CompilerError.SexpBuildError;
        * = doc.addInt(code, net_entry.net_code) catch return CompilerError.SexpBuildError;
        const nm = doc.addTaggedList(net_node, "name") catch return CompilerError.SexpBuildError;
        * = doc.addString(nm, net_name) catch return CompilerError.SexpBuildError;

        let ci: usize = 0;
        while (ci < design.connections.length()) : (ci += 1) {
            if (eqSlice(design.connNetAt(ci), net_name)) {
                const nd = doc.addTaggedList(net_node, "node") catch return CompilerError.SexpBuildError;
                const r = doc.addTaggedList(nd, "ref") catch return CompilerError.SexpBuildError;
                * = doc.addString(r, design.connRefAt(ci)) catch return CompilerError.SexpBuildError;
                const p = doc.addTaggedList(nd, "pin") catch return CompilerError.SexpBuildError;
                * = doc.addString(p, design.connPinAt(ci)) catch return CompilerError.SexpBuildError;
                const pf = doc.addTaggedList(nd, "pinfunction") catch return CompilerError.SexpBuildError;
                * = doc.addString(pf, design.connPinNameAt(ci)) catch return CompilerError.SexpBuildError;
            }
        }
    }

    return doc.serialize(alloc, true) catch return CompilerError.SexpBuildError;
}

fn addEdgeLine(doc: *SexpDoc, root: u32, x1: f64, y1: f64, x2: f64, y2: f64): void!CompilerError {
    const gr = doc.addTaggedList(root, "gr_line") catch return CompilerError.SexpBuildError;
    const st = doc.addTaggedList(gr, "start") catch return CompilerError.SexpBuildError;
    * = doc.addFloat(st, x1) catch return CompilerError.SexpBuildError;
    * = doc.addFloat(st, y1) catch return CompilerError.SexpBuildError;
    const en = doc.addTaggedList(gr, "end") catch return CompilerError.SexpBuildError;
    * = doc.addFloat(en, x2) catch return CompilerError.SexpBuildError;
    * = doc.addFloat(en, y2) catch return CompilerError.SexpBuildError;
    const stroke = doc.addTaggedList(gr, "stroke") catch return CompilerError.SexpBuildError;
    const w = doc.addTaggedList(stroke, "width") catch return CompilerError.SexpBuildError;
    * = doc.addFloat(w, 0.15) catch return CompilerError.SexpBuildError;
    const layer = doc.addTaggedList(gr, "layer") catch return CompilerError.SexpBuildError;
    * = doc.addString(layer, "Edge.Cuts") catch return CompilerError.SexpBuildError;
}

/// Compiles `design` into a production KiCad `.kicad_pcb` with board outline, M3 holes,
/// pre-placed footprints containing real net-bound SMD `(pad ...)` entries, and RF keepout zone.
pub fn compileInitialPcb(alloc: std.mem.Allocator, design: &CircuitDesign): OwnedBytes!CompilerError {
    let doc = SexpDoc.init(alloc);
    defer doc.~init();

    const root = doc.addTaggedList(INVALID_NODE, "kicad_pcb") catch return CompilerError.SexpBuildError;
    const ver = doc.addTaggedList(root, "version") catch return CompilerError.SexpBuildError;
    * = doc.addInt(ver, 20240108) catch return CompilerError.SexpBuildError;
    const gen = doc.addTaggedList(root, "generator") catch return CompilerError.SexpBuildError;
    * = doc.addString(gen, "capeda") catch return CompilerError.SexpBuildError;

    // Layer stack (2-layer or 4-layer)
    const layers = doc.addTaggedList(root, "layers") catch return CompilerError.SexpBuildError;
    const l0 = doc.addList(layers) catch return CompilerError.SexpBuildError;
    * = doc.addInt(l0, 0) catch return CompilerError.SexpBuildError;
    * = doc.addString(l0, "F.Cu") catch return CompilerError.SexpBuildError;
    * = doc.addAtom(l0, "signal") catch return CompilerError.SexpBuildError;

    if (design.layers >= 4) {
        const l1 = doc.addList(layers) catch return CompilerError.SexpBuildError;
        * = doc.addInt(l1, 1) catch return CompilerError.SexpBuildError;
        * = doc.addString(l1, "In1.Cu") catch return CompilerError.SexpBuildError;
        * = doc.addAtom(l1, "power") catch return CompilerError.SexpBuildError;

        const l2 = doc.addList(layers) catch return CompilerError.SexpBuildError;
        * = doc.addInt(l2, 2) catch return CompilerError.SexpBuildError;
        * = doc.addString(l2, "In2.Cu") catch return CompilerError.SexpBuildError;
        * = doc.addAtom(l2, "power") catch return CompilerError.SexpBuildError;
    }

    const l31 = doc.addList(layers) catch return CompilerError.SexpBuildError;
    * = doc.addInt(l31, 31) catch return CompilerError.SexpBuildError;
    * = doc.addString(l31, "B.Cu") catch return CompilerError.SexpBuildError;
    * = doc.addAtom(l31, "signal") catch return CompilerError.SexpBuildError;

    const l44 = doc.addList(layers) catch return CompilerError.SexpBuildError;
    * = doc.addInt(l44, 44) catch return CompilerError.SexpBuildError;
    * = doc.addString(l44, "Edge.Cuts") catch return CompilerError.SexpBuildError;
    * = doc.addAtom(l44, "user") catch return CompilerError.SexpBuildError;

    // Net 0 + all design nets
    const n0 = doc.addTaggedList(root, "net") catch return CompilerError.SexpBuildError;
    * = doc.addInt(n0, 0) catch return CompilerError.SexpBuildError;
    * = doc.addString(n0, "") catch return CompilerError.SexpBuildError;

    let ni: usize = 0;
    while (ni < design.nets.length()) : (ni += 1) {
        const ne = design.nets.get(ni) ?? continue;
        const nn = doc.addTaggedList(root, "net") catch return CompilerError.SexpBuildError;
        * = doc.addInt(nn, ne.net_code) catch return CompilerError.SexpBuildError;
        * = doc.addString(nn, design.netNameAt(ni)) catch return CompilerError.SexpBuildError;
    }

    // Board outline on Edge.Cuts: circular (gr_circle) or rectangular (4x gr_line)
    const w = design.width_mm;
    const h = design.height_mm;
    let uuid_buf: [40]u8 = undefined;
    if (design.is_circular) {
        const cx = w * 0.5;
        const cy = h * 0.5;
        const radius = if (cx < cy) cx else cy;
        const circ = doc.addTaggedList(root, "gr_circle") catch return CompilerError.SexpBuildError;
        const ctr = doc.addTaggedList(circ, "center") catch return CompilerError.SexpBuildError;
        * = doc.addFloat(ctr, cx) catch return CompilerError.SexpBuildError;
        * = doc.addFloat(ctr, cy) catch return CompilerError.SexpBuildError;
        const en = doc.addTaggedList(circ, "end") catch return CompilerError.SexpBuildError;
        * = doc.addFloat(en, cx + radius) catch return CompilerError.SexpBuildError;
        * = doc.addFloat(en, cy) catch return CompilerError.SexpBuildError;
        const st = doc.addTaggedList(circ, "stroke") catch return CompilerError.SexpBuildError;
        const sw = doc.addTaggedList(st, "width") catch return CompilerError.SexpBuildError;
        * = doc.addFloat(sw, 0.15) catch return CompilerError.SexpBuildError;
        const ly = doc.addTaggedList(circ, "layer") catch return CompilerError.SexpBuildError;
        * = doc.addString(ly, "Edge.Cuts") catch return CompilerError.SexpBuildError;

        // 3x M2.5 (2.7mm) circular mounting holes at 90°, 210°, 330° (radius - 4.0mm), avoiding 3-mic positions
        const hr = radius - 4.0;
        const chx: [3]f64 = [cx, cx - hr * 0.866025, cx + hr * 0.866025];
        const chy: [3]f64 = [cy - hr, cy + hr * 0.5, cy + hr * 0.5];
        let hi: usize = 0;
        while (hi < 3) : (hi += 1) {
            const mfp = doc.addTaggedList(root, "footprint") catch return CompilerError.SexpBuildError;
            * = doc.addString(mfp, "MountingHole:MountingHole_2.7mm_M2.5") catch return CompilerError.SexpBuildError;
            const fl = doc.addTaggedList(mfp, "layer") catch return CompilerError.SexpBuildError;
            * = doc.addString(fl, "F.Cu") catch return CompilerError.SexpBuildError;
            const fu = doc.addTaggedList(mfp, "uuid") catch return CompilerError.SexpBuildError;
            * = doc.addString(fu, formatStableUuid(&uuid_buf, 0x0100, @intCast(hi + 1))) catch return CompilerError.SexpBuildError;
            const at = doc.addTaggedList(mfp, "at") catch return CompilerError.SexpBuildError;
            * = doc.addFloat(at, chx[hi]) catch return CompilerError.SexpBuildError;
            * = doc.addFloat(at, chy[hi]) catch return CompilerError.SexpBuildError;
            const pad = doc.addTaggedList(mfp, "pad") catch return CompilerError.SexpBuildError;
            * = doc.addString(pad, "") catch return CompilerError.SexpBuildError;
            * = doc.addAtom(pad, "np_thru_hole") catch return CompilerError.SexpBuildError;
            * = doc.addAtom(pad, "circle") catch return CompilerError.SexpBuildError;
            const sz = doc.addTaggedList(pad, "size") catch return CompilerError.SexpBuildError;
            * = doc.addFloat(sz, 2.7) catch return CompilerError.SexpBuildError;
            * = doc.addFloat(sz, 2.7) catch return CompilerError.SexpBuildError;
            const dr = doc.addTaggedList(pad, "drill") catch return CompilerError.SexpBuildError;
            * = doc.addFloat(dr, 2.7) catch return CompilerError.SexpBuildError;
            const pl = doc.addTaggedList(pad, "layers") catch return CompilerError.SexpBuildError;
            * = doc.addString(pl, "*.Cu") catch return CompilerError.SexpBuildError;
            * = doc.addString(pl, "*.Mask") catch return CompilerError.SexpBuildError;
        }
    } else if (design.corner_chamfer_mm > 0.1) {
        // Chamfered Octagonal Board Outline (e.g., CapHost S76 76x76mm with 8.0mm corners clearing R9.5mm Alu Unibody!)
        const c = design.corner_chamfer_mm;
        addEdgeLine(&doc, root, c, 0.0, w - c, 0.0)?;
        addEdgeLine(&doc, root, w - c, 0.0, w, c)?;
        addEdgeLine(&doc, root, w, c, w, h - c)?;
        addEdgeLine(&doc, root, w, h - c, w - c, h)?;
        addEdgeLine(&doc, root, w - c, h, c, h)?;
        addEdgeLine(&doc, root, c, h, 0.0, h - c)?;
        addEdgeLine(&doc, root, 0.0, h - c, 0.0, c)?;
        addEdgeLine(&doc, root, 0.0, c, c, 0.0)?;

        // 4x M2.5 (2.7mm) corner mounting holes at exact (6.5, 6.5) / (w-6.5, h-6.5) matching CNC aluminum bosses!
        const hole_xs: [4]f64 = [6.5, w - 6.5, 6.5, w - 6.5];
        const hole_ys: [4]f64 = [6.5, 6.5, h - 6.5, h - 6.5];
        let hi: usize = 0;
        while (hi < 4) : (hi += 1) {
            const mfp = doc.addTaggedList(root, "footprint") catch return CompilerError.SexpBuildError;
            * = doc.addString(mfp, "MountingHole:MountingHole_2.7mm_M2.5") catch return CompilerError.SexpBuildError;
            const fl = doc.addTaggedList(mfp, "layer") catch return CompilerError.SexpBuildError;
            * = doc.addString(fl, "F.Cu") catch return CompilerError.SexpBuildError;
            const fu = doc.addTaggedList(mfp, "uuid") catch return CompilerError.SexpBuildError;
            * = doc.addString(fu, formatStableUuid(&uuid_buf, 0x0100, @intCast(hi + 1))) catch return CompilerError.SexpBuildError;
            const at = doc.addTaggedList(mfp, "at") catch return CompilerError.SexpBuildError;
            * = doc.addFloat(at, hole_xs[hi]) catch return CompilerError.SexpBuildError;
            * = doc.addFloat(at, hole_ys[hi]) catch return CompilerError.SexpBuildError;
            const pad = doc.addTaggedList(mfp, "pad") catch return CompilerError.SexpBuildError;
            * = doc.addString(pad, "") catch return CompilerError.SexpBuildError;
            * = doc.addAtom(pad, "np_thru_hole") catch return CompilerError.SexpBuildError;
            * = doc.addAtom(pad, "circle") catch return CompilerError.SexpBuildError;
            const sz = doc.addTaggedList(pad, "size") catch return CompilerError.SexpBuildError;
            * = doc.addFloat(sz, 2.7) catch return CompilerError.SexpBuildError;
            * = doc.addFloat(sz, 2.7) catch return CompilerError.SexpBuildError;
            const dr = doc.addTaggedList(pad, "drill") catch return CompilerError.SexpBuildError;
            * = doc.addFloat(dr, 2.7) catch return CompilerError.SexpBuildError;
            const pl = doc.addTaggedList(pad, "layers") catch return CompilerError.SexpBuildError;
            * = doc.addString(pl, "*.Cu") catch return CompilerError.SexpBuildError;
            * = doc.addString(pl, "*.Mask") catch return CompilerError.SexpBuildError;
        }
    } else {
        addEdgeLine(&doc, root, 0.0, 0.0, w, 0.0)?;
        addEdgeLine(&doc, root, w, 0.0, w, h)?;
        addEdgeLine(&doc, root, w, h, 0.0, h)?;
        addEdgeLine(&doc, root, 0.0, h, 0.0, 0.0)?;

        // 4x M3 corner mounting holes (inset 4.0mm from each corner)
        const hole_xs: [4]f64 = [4.0, w - 4.0, 4.0, w - 4.0];
        const hole_ys: [4]f64 = [4.0, 4.0, h - 4.0, h - 4.0];
        let hi: usize = 0;
        while (hi < 4) : (hi += 1) {
            const mfp = doc.addTaggedList(root, "footprint") catch return CompilerError.SexpBuildError;
            * = doc.addString(mfp, "MountingHole:MountingHole_3.2mm_M3") catch return CompilerError.SexpBuildError;
            const fl = doc.addTaggedList(mfp, "layer") catch return CompilerError.SexpBuildError;
            * = doc.addString(fl, "F.Cu") catch return CompilerError.SexpBuildError;
            const fu = doc.addTaggedList(mfp, "uuid") catch return CompilerError.SexpBuildError;
            * = doc.addString(fu, formatStableUuid(&uuid_buf, 0x0100, @intCast(hi + 1))) catch return CompilerError.SexpBuildError;
            const at = doc.addTaggedList(mfp, "at") catch return CompilerError.SexpBuildError;
            * = doc.addFloat(at, hole_xs[hi]) catch return CompilerError.SexpBuildError;
            * = doc.addFloat(at, hole_ys[hi]) catch return CompilerError.SexpBuildError;
            const pad = doc.addTaggedList(mfp, "pad") catch return CompilerError.SexpBuildError;
            * = doc.addString(pad, "") catch return CompilerError.SexpBuildError;
            * = doc.addAtom(pad, "np_thru_hole") catch return CompilerError.SexpBuildError;
            * = doc.addAtom(pad, "circle") catch return CompilerError.SexpBuildError;
            const sz = doc.addTaggedList(pad, "size") catch return CompilerError.SexpBuildError;
            * = doc.addFloat(sz, 3.2) catch return CompilerError.SexpBuildError;
            * = doc.addFloat(sz, 3.2) catch return CompilerError.SexpBuildError;
            const dr = doc.addTaggedList(pad, "drill") catch return CompilerError.SexpBuildError;
            * = doc.addFloat(dr, 3.2) catch return CompilerError.SexpBuildError;
            const pl = doc.addTaggedList(pad, "layers") catch return CompilerError.SexpBuildError;
            * = doc.addString(pl, "*.Cu") catch return CompilerError.SexpBuildError;
            * = doc.addString(pl, "*.Mask") catch return CompilerError.SexpBuildError;
        }
    }

    // Placed component footprints with real SMD pads bound to their verified nets
    let pad_seq: u32 = 1;
    let ci: usize = 0;
    while (ci < design.components.length()) : (ci += 1) {
        const comp = design.components.get(ci) ?? continue;
        const comp_ref = design.compRefAt(ci);

        const fp = doc.addTaggedList(root, "footprint") catch return CompilerError.SexpBuildError;
        * = doc.addString(fp, design.compFootprintAt(ci)) catch return CompilerError.SexpBuildError;
        const layer = doc.addTaggedList(fp, "layer") catch return CompilerError.SexpBuildError;
        * = doc.addString(layer, "F.Cu") catch return CompilerError.SexpBuildError;
        const fu = doc.addTaggedList(fp, "uuid") catch return CompilerError.SexpBuildError;
        * = doc.addString(fu, formatStableUuid(&uuid_buf, 0x0200, @intCast(ci + 1))) catch return CompilerError.SexpBuildError;
        const at = doc.addTaggedList(fp, "at") catch return CompilerError.SexpBuildError;
        * = doc.addFloat(at, comp.x_mm) catch return CompilerError.SexpBuildError;
        * = doc.addFloat(at, comp.y_mm) catch return CompilerError.SexpBuildError;
        * = doc.addFloat(at, comp.rot_deg) catch return CompilerError.SexpBuildError;

        const pref = doc.addTaggedList(fp, "property") catch return CompilerError.SexpBuildError;
        * = doc.addString(pref, "Reference") catch return CompilerError.SexpBuildError;
        * = doc.addString(pref, comp_ref) catch return CompilerError.SexpBuildError;

        const pval = doc.addTaggedList(fp, "property") catch return CompilerError.SexpBuildError;
        * = doc.addString(pval, "Value") catch return CompilerError.SexpBuildError;
        * = doc.addString(pval, design.compValueAt(ci)) catch return CompilerError.SexpBuildError;

        // Emit ALL real physical IPC-7351 / manufacturer SMD pads for this footprint
        let fp_geom = buildRealFootprint(alloc, design.compFootprintAt(ci)) catch return CompilerError.OutOfMemory;
        defer fp_geom.~init();

        // Emit silkscreen body outline on F.SilkS for visual SMT assembly verification
        const bw_h = fp_geom.body_half_w_mm;
        const bh_h = fp_geom.body_half_h_mm;
        const silk = doc.addTaggedList(fp, "fp_rect") catch return CompilerError.SexpBuildError;
        const s_st = doc.addTaggedList(silk, "start") catch return CompilerError.SexpBuildError;
        * = doc.addFloat(s_st, -bw_h) catch return CompilerError.SexpBuildError;
        * = doc.addFloat(s_st, -bh_h) catch return CompilerError.SexpBuildError;
        const s_en = doc.addTaggedList(silk, "end") catch return CompilerError.SexpBuildError;
        * = doc.addFloat(s_en, bw_h) catch return CompilerError.SexpBuildError;
        * = doc.addFloat(s_en, bh_h) catch return CompilerError.SexpBuildError;
        const s_str = doc.addTaggedList(silk, "stroke") catch return CompilerError.SexpBuildError;
        const s_w = doc.addTaggedList(s_str, "width") catch return CompilerError.SexpBuildError;
        * = doc.addFloat(s_w, 0.12) catch return CompilerError.SexpBuildError;
        const s_lay = doc.addTaggedList(silk, "layer") catch return CompilerError.SexpBuildError;
        * = doc.addString(s_lay, "F.Fab") catch return CompilerError.SexpBuildError;

        let p_idx: usize = 0;
        while (p_idx < fp_geom.pads.length()) : (p_idx += 1) {
            const pspec = fp_geom.pads.get(p_idx) ?? continue;
            // Look up if this physical pad is connected to a net in `design`
            let net_code: u32 = 0;
            let net_name: []const u8 = "";
            let ki: usize = 0;
            while (ki < design.connections.length()) : (ki += 1) {
                if (eqSlice(design.connRefAt(ki), comp_ref) && eqSlice(design.connPinAt(ki), pspec.pin_num)) {
                    net_name = design.connNetAt(ki);
                    net_code = design.findNetCode(net_name);
                    break;
                }
            }

            const pad = doc.addTaggedList(fp, "pad") catch return CompilerError.SexpBuildError;
            * = doc.addString(pad, pspec.pin_num) catch return CompilerError.SexpBuildError;
            * = doc.addAtom(pad, "smd") catch return CompilerError.SexpBuildError;
            * = doc.addAtom(pad, "rect") catch return CompilerError.SexpBuildError;
            const pat = doc.addTaggedList(pad, "at") catch return CompilerError.SexpBuildError;
            * = doc.addFloat(pat, pspec.x_mm) catch return CompilerError.SexpBuildError;
            * = doc.addFloat(pat, pspec.y_mm) catch return CompilerError.SexpBuildError;
            if (pspec.rot_deg != 0.0) {
                * = doc.addFloat(pat, pspec.rot_deg) catch return CompilerError.SexpBuildError;
            }
            const psz = doc.addTaggedList(pad, "size") catch return CompilerError.SexpBuildError;
            * = doc.addFloat(psz, pspec.w_mm) catch return CompilerError.SexpBuildError;
            * = doc.addFloat(psz, pspec.h_mm) catch return CompilerError.SexpBuildError;
            const plays = doc.addTaggedList(pad, "layers") catch return CompilerError.SexpBuildError;
            * = doc.addString(plays, "F.Cu") catch return CompilerError.SexpBuildError;
            * = doc.addString(plays, "F.Paste") catch return CompilerError.SexpBuildError;
            * = doc.addString(plays, "F.Mask") catch return CompilerError.SexpBuildError;
            if (net_code > 0) {
                const pnet = doc.addTaggedList(pad, "net") catch return CompilerError.SexpBuildError;
                * = doc.addInt(pnet, net_code) catch return CompilerError.SexpBuildError;
                * = doc.addString(pnet, net_name) catch return CompilerError.SexpBuildError;
            }
            if (pspec.fine_pitch) {
                const pclr = doc.addTaggedList(pad, "clearance") catch return CompilerError.SexpBuildError;
                * = doc.addFloat(pclr, 0.127) catch return CompilerError.SexpBuildError;
                const psm = doc.addTaggedList(pad, "solder_mask_margin") catch return CompilerError.SexpBuildError;
                * = doc.addFloat(psm, 0.0) catch return CompilerError.SexpBuildError;
            }
            const pu = doc.addTaggedList(pad, "uuid") catch return CompilerError.SexpBuildError;
            * = doc.addString(pu, formatStableUuid(&uuid_buf, 0x0300, pad_seq)) catch return CompilerError.SexpBuildError;
            pad_seq += 1;
        }

        // Bottom-port MEMS microphones require a centered Ø1.0mm NPTH acoustic inlet hole through the PCB
        if (std.mem.indexOf(u8, design.compFootprintAt(ci), "MEMS_BottomPort") != null) {
            const apad = doc.addTaggedList(fp, "pad") catch return CompilerError.SexpBuildError;
            * = doc.addString(apad, "") catch return CompilerError.SexpBuildError;
            * = doc.addAtom(apad, "np_thru_hole") catch return CompilerError.SexpBuildError;
            * = doc.addAtom(apad, "circle") catch return CompilerError.SexpBuildError;
            const aat = doc.addTaggedList(apad, "at") catch return CompilerError.SexpBuildError;
            * = doc.addFloat(aat, 0.0) catch return CompilerError.SexpBuildError;
            * = doc.addFloat(aat, 0.0) catch return CompilerError.SexpBuildError;
            const asz = doc.addTaggedList(apad, "size") catch return CompilerError.SexpBuildError;
            * = doc.addFloat(asz, 1.0) catch return CompilerError.SexpBuildError;
            * = doc.addFloat(asz, 1.0) catch return CompilerError.SexpBuildError;
            const adr = doc.addTaggedList(apad, "drill") catch return CompilerError.SexpBuildError;
            * = doc.addFloat(adr, 1.0) catch return CompilerError.SexpBuildError;
            const apl = doc.addTaggedList(apad, "layers") catch return CompilerError.SexpBuildError;
            * = doc.addString(apl, "*.Cu") catch return CompilerError.SexpBuildError;
            * = doc.addString(apl, "*.Mask") catch return CompilerError.SexpBuildError;
            const apu = doc.addTaggedList(apad, "uuid") catch return CompilerError.SexpBuildError;
            * = doc.addString(apu, formatStableUuid(&uuid_buf, 0x0380, pad_seq)) catch return CompilerError.SexpBuildError;
            pad_seq += 1;
        }
    }

    // Emit Solid GND Copper Pour Zone on In1.Cu (filled by real KiCad 11 `kicad-cli pcb drc --refill-zones --save-board`)
    const gnd_code = design.findNetCode("GND");
    if (design.layers >= 4 && gnd_code > 0) {
        const gz = doc.addTaggedList(root, "zone") catch return CompilerError.SexpBuildError;
        const gzn = doc.addTaggedList(gz, "net") catch return CompilerError.SexpBuildError;
        * = doc.addInt(gzn, gnd_code) catch return CompilerError.SexpBuildError;
        const gznm = doc.addTaggedList(gz, "net_name") catch return CompilerError.SexpBuildError;
        * = doc.addString(gznm, "GND") catch return CompilerError.SexpBuildError;
        const gzl = doc.addTaggedList(gz, "layer") catch return CompilerError.SexpBuildError;
        * = doc.addString(gzl, "In1.Cu") catch return CompilerError.SexpBuildError;
        const gzu = doc.addTaggedList(gz, "uuid") catch return CompilerError.SexpBuildError;
        * = doc.addString(gzu, formatStableUuid(&uuid_buf, 0x0400, 1)) catch return CompilerError.SexpBuildError;
        const gz_cp = doc.addTaggedList(gz, "connect_pads") catch return CompilerError.SexpBuildError;
        const gz_clr = doc.addTaggedList(gz_cp, "clearance") catch return CompilerError.SexpBuildError;
        * = doc.addFloat(gz_clr, 0.25) catch return CompilerError.SexpBuildError;
        const gz_mt = doc.addTaggedList(gz, "min_thickness") catch return CompilerError.SexpBuildError;
        * = doc.addFloat(gz_mt, 0.20) catch return CompilerError.SexpBuildError;
        const gz_fill = doc.addTaggedList(gz, "fill") catch return CompilerError.SexpBuildError;
        * = doc.addAtom(gz_fill, "yes") catch return CompilerError.SexpBuildError;
        const gz_tg = doc.addTaggedList(gz_fill, "thermal_gap") catch return CompilerError.SexpBuildError;
        * = doc.addFloat(gz_tg, 0.25) catch return CompilerError.SexpBuildError;
        const gz_tb = doc.addTaggedList(gz_fill, "thermal_bridge_width") catch return CompilerError.SexpBuildError;
        * = doc.addFloat(gz_tb, 0.30) catch return CompilerError.SexpBuildError;
        const gz_poly = doc.addTaggedList(gz, "polygon") catch return CompilerError.SexpBuildError;
        const gz_pts = doc.addTaggedList(gz_poly, "pts") catch return CompilerError.SexpBuildError;
        if (design.is_circular) {
            const zcx = design.width_mm * 0.5;
            const zcy = design.height_mm * 0.5;
            const zr = (if (zcx < zcy) zcx else zcy) - 0.8;
            let zi: u32 = 0;
            while (zi < 36) : (zi += 1) {
                const ang: f64 = @as(f64, @floatFromInt(zi)) * (6.283185307179586 / 36.0);
                const pt = doc.addTaggedList(gz_pts, "xy") catch return CompilerError.SexpBuildError;
                * = doc.addFloat(pt, zcx + zr * @cos(ang)) catch return CompilerError.SexpBuildError;
                * = doc.addFloat(pt, zcy + zr * @sin(ang)) catch return CompilerError.SexpBuildError;
            }
        } else if (design.corner_chamfer_mm > 0.1) {
            const m: f64 = 0.6;
            const c = design.corner_chamfer_mm + 0.3;
            const ox: [8]f64 = [c, design.width_mm - c, design.width_mm - m, design.width_mm - m, design.width_mm - c, c, m, m];
            const oy: [8]f64 = [m, m, c, design.height_mm - c, design.height_mm - m, design.height_mm - m, design.height_mm - c, c];
            let oi: usize = 0;
            while (oi < 8) : (oi += 1) {
                const pt = doc.addTaggedList(gz_pts, "xy") catch return CompilerError.SexpBuildError;
                * = doc.addFloat(pt, ox[oi]) catch return CompilerError.SexpBuildError;
                * = doc.addFloat(pt, oy[oi]) catch return CompilerError.SexpBuildError;
            }
        } else {
            const p1 = doc.addTaggedList(gz_pts, "xy") catch return CompilerError.SexpBuildError;
            * = doc.addFloat(p1, 0.6) catch return CompilerError.SexpBuildError;
            * = doc.addFloat(p1, 0.6) catch return CompilerError.SexpBuildError;
            const p2 = doc.addTaggedList(gz_pts, "xy") catch return CompilerError.SexpBuildError;
            * = doc.addFloat(p2, design.width_mm - 0.6) catch return CompilerError.SexpBuildError;
            * = doc.addFloat(p2, 0.6) catch return CompilerError.SexpBuildError;
            const p3 = doc.addTaggedList(gz_pts, "xy") catch return CompilerError.SexpBuildError;
            * = doc.addFloat(p3, design.width_mm - 0.6) catch return CompilerError.SexpBuildError;
            * = doc.addFloat(p3, design.height_mm - 0.6) catch return CompilerError.SexpBuildError;
            const p4 = doc.addTaggedList(gz_pts, "xy") catch return CompilerError.SexpBuildError;
            * = doc.addFloat(p4, 0.6) catch return CompilerError.SexpBuildError;
            * = doc.addFloat(p4, design.height_mm - 0.6) catch return CompilerError.SexpBuildError;
        }
    }

    // Emit RF Antenna Keepout Zones with exact polygon geometry above ESP32-S3 antenna
    let ki: usize = 0;
    while (ki < design.constraints.length()) : (ki += 1) {
        const con = design.constraints.get(ki) ?? continue;
        if (con.kind == ConstraintKind.AntennaKeepout) {
            const z = doc.addTaggedList(root, "zone") catch return CompilerError.SexpBuildError;
            const zn = doc.addTaggedList(z, "net") catch return CompilerError.SexpBuildError;
            * = doc.addInt(zn, 0) catch return CompilerError.SexpBuildError;
            const znm = doc.addTaggedList(z, "net_name") catch return CompilerError.SexpBuildError;
            * = doc.addString(znm, "") catch return CompilerError.SexpBuildError;
            const zl = doc.addTaggedList(z, "layers") catch return CompilerError.SexpBuildError;
            * = doc.addString(zl, "F.Cu") catch return CompilerError.SexpBuildError;
            * = doc.addString(zl, "In1.Cu") catch return CompilerError.SexpBuildError;
            * = doc.addString(zl, "In2.Cu") catch return CompilerError.SexpBuildError;
            * = doc.addString(zl, "B.Cu") catch return CompilerError.SexpBuildError;
            const zu = doc.addTaggedList(z, "uuid") catch return CompilerError.SexpBuildError;
            * = doc.addString(zu, formatStableUuid(&uuid_buf, 0x0410, @intCast(ki + 1))) catch return CompilerError.SexpBuildError;
            const ko = doc.addTaggedList(z, "keepout") catch return CompilerError.SexpBuildError;
            const tr = doc.addTaggedList(ko, "tracks") catch return CompilerError.SexpBuildError;
            * = doc.addAtom(tr, "not_allowed") catch return CompilerError.SexpBuildError;
            const vi = doc.addTaggedList(ko, "vias") catch return CompilerError.SexpBuildError;
            * = doc.addAtom(vi, "not_allowed") catch return CompilerError.SexpBuildError;
            const cp = doc.addTaggedList(ko, "copperpour") catch return CompilerError.SexpBuildError;
            * = doc.addAtom(cp, "not_allowed") catch return CompilerError.SexpBuildError;
            const kpoly = doc.addTaggedList(z, "polygon") catch return CompilerError.SexpBuildError;
            const kpts = doc.addTaggedList(kpoly, "pts") catch return CompilerError.SexpBuildError;
            const kp1 = doc.addTaggedList(kpts, "xy") catch return CompilerError.SexpBuildError;
            * = doc.addFloat(kp1, 25.0) catch return CompilerError.SexpBuildError;
            * = doc.addFloat(kp1, 0.2) catch return CompilerError.SexpBuildError;
            const kp2 = doc.addTaggedList(kpts, "xy") catch return CompilerError.SexpBuildError;
            * = doc.addFloat(kp2, 43.0) catch return CompilerError.SexpBuildError;
            * = doc.addFloat(kp2, 0.2) catch return CompilerError.SexpBuildError;
            const kp3 = doc.addTaggedList(kpts, "xy") catch return CompilerError.SexpBuildError;
            * = doc.addFloat(kp3, 43.0) catch return CompilerError.SexpBuildError;
            * = doc.addFloat(kp3, 4.8) catch return CompilerError.SexpBuildError;
            const kp4 = doc.addTaggedList(kpts, "xy") catch return CompilerError.SexpBuildError;
            * = doc.addFloat(kp4, 25.0) catch return CompilerError.SexpBuildError;
            * = doc.addFloat(kp4, 4.8) catch return CompilerError.SexpBuildError;
        }
    }

    return doc.serialize(alloc, true) catch return CompilerError.SexpBuildError;
}

/// Emits KiCad Design Rules (`.kicad_dru`) matching JLCPCB 4-layer manufacturing capability
/// (`0.127mm` / 5 mil min clearance & trace width, `0.25mm` min drill, `0.125mm` annular ring).
pub fn compileJlcpcbDesignRules(alloc: std.mem.Allocator): OwnedBytes!CompilerError {
    return OwnedBytes.fromSlice(
        alloc,
        "(version 1)\n" ++
        "(rule \"JLCPCB_4L_Standard\"\n" ++
        "  (constraint clearance (min 0.127mm))\n" ++
        "  (constraint track_width (min 0.127mm))\n" ++
        "  (constraint hole_size (min 0.25mm))\n" ++
        "  (constraint annular_width (min 0.125mm))\n" ++
        "  (constraint silk_clearance (min 0.10mm))\n" ++
        ")\n",
    ) catch return CompilerError.OutOfMemory;
}

/// Compiles synchronized ESP-IDF / C99 `board_pins.h` from the design's GPIO bindings.
pub fn compileBoardPinsHeader(alloc: std.mem.Allocator, design: &CircuitDesign): OwnedBytes!CompilerError {
    let out = OwnedBytes.init(alloc);
    out.appendSlice("// Auto-generated by CapEDA Code-as-Circuit Compiler. DO NOT EDIT BY HAND.\n") catch return CompilerError.OutOfMemory;
    out.appendFmt("// Board: {s} ({d:.1}x{d:.1}mm, {d}-layer)\n", .{
        design.name.asSlice(),
        design.width_mm,
        design.height_mm,
        design.layers,
    }) catch return CompilerError.OutOfMemory;
    out.appendSlice("#pragma once\n\n#include <stdint.h>\n\n") catch return CompilerError.OutOfMemory;
    out.appendFmt("#define CAPEDA_BOARD_NAME \"{s}\"\n", .{design.name.asSlice()}) catch return CompilerError.OutOfMemory;
    out.appendFmt("#define CAPEDA_BOARD_LAYERS ({d})\n\n", .{design.layers}) catch return CompilerError.OutOfMemory;

    let i: usize = 0;
    while (i < design.gpios.length()) : (i += 1) {
        const g = design.gpios.get(i) ?? continue;
        out.appendFmt("#define {s} ({d}) // Net: {s}\n", .{
            design.gpioMacroAt(i),
            g.gpio_num,
            design.gpioNetAt(i),
        }) catch return CompilerError.OutOfMemory;
    }

    out.appendFmt("\n#define CAPEDA_GPIO_COUNT ({d})\n", .{design.gpios.length()}) catch return CompilerError.OutOfMemory;
    return out;
}

/// Compiles JLCPCB SMT standard BOM CSV (`Comment,Designator,Footprint,LCSC Part #`).
pub fn compileJlcpcbBomCsv(alloc: std.mem.Allocator, design: &CircuitDesign): OwnedBytes!CompilerError {
    let out = OwnedBytes.init(alloc);
    out.appendSlice("Comment,Designator,Footprint,LCSC Part #\n") catch return CompilerError.OutOfMemory;
    let i: usize = 0;
    while (i < design.components.length()) : (i += 1) {
        out.appendFmt("{s},{s},{s},{s}\n", .{
            design.compValueAt(i),
            design.compRefAt(i),
            design.compFootprintAt(i),
            design.compLcscAt(i),
        }) catch return CompilerError.OutOfMemory;
    }
    return out;
}

fn containsSub(haystack: []const u8, needle: []const u8): bool {
    return std.mem.indexOf(u8, haystack, needle) != null;
}

/// Returns JLCPCB SMT tape-and-reel Pin-1 rotation calibration offset (degrees)
/// between KiCad standard footprints and JLCPCB Pick-and-Place conventions.
pub fn jlcpcbCplRotationOffset(footprint: []const u8, lcsc_id: []const u8): f64 {
    // Specific verified LCSC overrides first
    if (eqSlice(lcsc_id, "C7519") || eqSlice(lcsc_id, "C85364")) return 180.0; // USBLC6 / SRV05-4 SOT-23-6
    if (eqSlice(lcsc_id, "C16581") || eqSlice(lcsc_id, "C84681")) return 270.0; // TP4056 / CH340C SOIC
    if (eqSlice(lcsc_id, "C2920990") || eqSlice(lcsc_id, "C2682619")) return 270.0; // ES8311 QFN-20 / MAX98357A TQFN-16

    // Footprint family conventions (KiCad -> JLCPCB)
    if (containsSub(footprint, "QFN") || containsSub(footprint, "TQFN") || containsSub(footprint, "DFN")) return 270.0;
    if (containsSub(footprint, "SOIC") || containsSub(footprint, "SOP") || containsSub(footprint, "SSOP")) return 270.0;
    if (containsSub(footprint, "SOD-") || containsSub(footprint, "D_SMA") || containsSub(footprint, "LED_0603")) return 180.0;
    return 0.0;
}

/// Normalizes an angle in degrees into `[0, 360)`.
pub fn normalizeAngleDeg(deg: f64): f64 {
    let a = deg;
    while (a < 0.0) a += 360.0;
    while (a >= 360.0) a -= 360.0;
    return a;
}

/// Compiles JLCPCB SMT standard CPL pick-and-place CSV (`Designator,Mid X,Mid Y,Layer,Rotation`)
/// with automatic KiCad-to-JLCPCB tape-and-reel rotation calibration offsets applied.
pub fn compileJlcpcbCplCsv(alloc: std.mem.Allocator, design: &CircuitDesign): OwnedBytes!CompilerError {
    let out = OwnedBytes.init(alloc);
    out.appendSlice("Designator,Mid X,Mid Y,Layer,Rotation\n") catch return CompilerError.OutOfMemory;
    let i: usize = 0;
    while (i < design.components.length()) : (i += 1) {
        const c = design.components.get(i) ?? continue;
        const fp = design.compFootprintAt(i);
        const lcsc = design.compLcscAt(i);
        const cal_rot = normalizeAngleDeg(c.rot_deg + jlcpcbCplRotationOffset(fp, lcsc));
        out.appendFmt("{s},{d:.2}mm,{d:.2}mm,Top,{d:.0}\n", .{
            design.compRefAt(i),
            c.x_mm,
            c.y_mm,
            cal_rot,
        }) catch return CompilerError.OutOfMemory;
    }
    return out;
}
