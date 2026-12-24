// src/dsl/compiler.cp
// Deterministic Code-as-Circuit Compiler:
// Compiles a verified `CircuitDesign` into:
//   1. KiCad Schematic (.kicad_sch) via SexpDoc
//   2. KiCad Netlist (.net) via SexpDoc
//   3. Initial KiCad PCB (.kicad_pcb) with Edge.Cuts, M3 mounting holes, footprints & antenna keepout zone
//   4. Synchronized ESP-IDF / C99 firmware pin header (`board_pins.h`)
//   5. JLCPCB-ready BOM CSV & CPL pick-and-place CSV
// 100% Strict-RAII compliant (zero raw manual heap allocations).

import std from "std";
import { OwnedBytes } from "cap:col";
import { SexpDoc, INVALID_NODE } from "../kicad/sexp.cp";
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

/// Compiles `design` into a valid KiCad 8/9 `.kicad_sch` S-Expression document.
pub fn compileSchematic(alloc: std.mem.Allocator, design: &CircuitDesign): OwnedBytes!CompilerError {
    let doc = SexpDoc.init(alloc);
    defer doc.~init();

    const root = doc.addTaggedList(INVALID_NODE, "kicad_sch") catch return CompilerError.SexpBuildError;
    const ver = doc.addTaggedList(root, "version") catch return CompilerError.SexpBuildError;
    * = doc.addInt(ver, 20231120) catch return CompilerError.SexpBuildError;

    const gen = doc.addTaggedList(root, "generator") catch return CompilerError.SexpBuildError;
    * = doc.addString(gen, "capeda") catch return CompilerError.SexpBuildError;

    const gen_ver = doc.addTaggedList(root, "generator_version") catch return CompilerError.SexpBuildError;
    * = doc.addString(gen_ver, "0.2.0") catch return CompilerError.SexpBuildError;

    let uuid_buf: [40]u8 = undefined;
    const u_node = doc.addTaggedList(root, "uuid") catch return CompilerError.SexpBuildError;
    * = doc.addString(u_node, formatStableUuid(&uuid_buf, 0x0001, 1)) catch return CompilerError.SexpBuildError;

    const paper = doc.addTaggedList(root, "paper") catch return CompilerError.SexpBuildError;
    * = doc.addString(paper, "A4") catch return CompilerError.SexpBuildError;

    const tb = doc.addTaggedList(root, "title_block") catch return CompilerError.SexpBuildError;
    const title = doc.addTaggedList(tb, "title") catch return CompilerError.SexpBuildError;
    * = doc.addString(title, design.name.asSlice()) catch return CompilerError.SexpBuildError;

    // Emit placed schematic symbols on a clean 30mm grid
    let i: usize = 0;
    while (i < design.components.length()) : (i += 1) {
        const sym = doc.addTaggedList(root, "symbol") catch return CompilerError.SexpBuildError;
        const lib_id = doc.addTaggedList(sym, "lib_id") catch return CompilerError.SexpBuildError;
        * = doc.addString(lib_id, design.compPartIdAt(i)) catch return CompilerError.SexpBuildError;

        const col: usize = i % 5;
        const row: usize = i / 5;
        const sx: f64 = 40.64 + @as(f64, @floatFromInt(col)) * 45.72;
        const sy: f64 = 40.64 + @as(f64, @floatFromInt(row)) * 35.56;

        const at = doc.addTaggedList(sym, "at") catch return CompilerError.SexpBuildError;
        * = doc.addFloat(at, sx) catch return CompilerError.SexpBuildError;
        * = doc.addFloat(at, sy) catch return CompilerError.SexpBuildError;
        * = doc.addInt(at, 0) catch return CompilerError.SexpBuildError;

        const in_bom = doc.addTaggedList(sym, "in_bom") catch return CompilerError.SexpBuildError;
        * = doc.addAtom(in_bom, "yes") catch return CompilerError.SexpBuildError;
        const on_board = doc.addTaggedList(sym, "on_board") catch return CompilerError.SexpBuildError;
        * = doc.addAtom(on_board, "yes") catch return CompilerError.SexpBuildError;

        const su = doc.addTaggedList(sym, "uuid") catch return CompilerError.SexpBuildError;
        * = doc.addString(su, formatStableUuid(&uuid_buf, 0x0010, @intCast(i + 1))) catch return CompilerError.SexpBuildError;

        const p_ref = doc.addTaggedList(sym, "property") catch return CompilerError.SexpBuildError;
        * = doc.addString(p_ref, "Reference") catch return CompilerError.SexpBuildError;
        * = doc.addString(p_ref, design.compRefAt(i)) catch return CompilerError.SexpBuildError;

        const p_val = doc.addTaggedList(sym, "property") catch return CompilerError.SexpBuildError;
        * = doc.addString(p_val, "Value") catch return CompilerError.SexpBuildError;
        * = doc.addString(p_val, design.compValueAt(i)) catch return CompilerError.SexpBuildError;

        const p_fp = doc.addTaggedList(sym, "property") catch return CompilerError.SexpBuildError;
        * = doc.addString(p_fp, "Footprint") catch return CompilerError.SexpBuildError;
        * = doc.addString(p_fp, design.compFootprintAt(i)) catch return CompilerError.SexpBuildError;

        const p_lcsc = doc.addTaggedList(sym, "property") catch return CompilerError.SexpBuildError;
        * = doc.addString(p_lcsc, "LCSC") catch return CompilerError.SexpBuildError;
        * = doc.addString(p_lcsc, design.compLcscAt(i)) catch return CompilerError.SexpBuildError;
    }

    // Emit global net labels for all nets
    let ni: usize = 0;
    while (ni < design.nets.length()) : (ni += 1) {
        const gl = doc.addTaggedList(root, "global_label") catch return CompilerError.SexpBuildError;
        * = doc.addString(gl, design.netNameAt(ni)) catch return CompilerError.SexpBuildError;
        const shape = doc.addTaggedList(gl, "shape") catch return CompilerError.SexpBuildError;
        * = doc.addAtom(shape, "bidirectional") catch return CompilerError.SexpBuildError;
        const at = doc.addTaggedList(gl, "at") catch return CompilerError.SexpBuildError;
        * = doc.addFloat(at, 20.32) catch return CompilerError.SexpBuildError;
        * = doc.addFloat(at, 25.4 + @as(f64, @floatFromInt(ni)) * 5.08) catch return CompilerError.SexpBuildError;
        * = doc.addInt(at, 0) catch return CompilerError.SexpBuildError;
        const nu = doc.addTaggedList(gl, "uuid") catch return CompilerError.SexpBuildError;
        * = doc.addString(nu, formatStableUuid(&uuid_buf, 0x0020, @intCast(ni + 1))) catch return CompilerError.SexpBuildError;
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

/// Compiles `design` into an initial KiCad `.kicad_pcb` with board outline, M3 holes,
/// pre-placed footprints, net declarations, and RF antenna keepout zones.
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

    // Rectangular board outline on Edge.Cuts: (0,0) -> (width_mm, height_mm)
    const w = design.width_mm;
    const h = design.height_mm;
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
    }

    // Placed component footprints
    let ci: usize = 0;
    while (ci < design.components.length()) : (ci += 1) {
        const comp = design.components.get(ci) ?? continue;
        const fp = doc.addTaggedList(root, "footprint") catch return CompilerError.SexpBuildError;
        * = doc.addString(fp, design.compFootprintAt(ci)) catch return CompilerError.SexpBuildError;
        const layer = doc.addTaggedList(fp, "layer") catch return CompilerError.SexpBuildError;
        * = doc.addString(layer, "F.Cu") catch return CompilerError.SexpBuildError;
        const at = doc.addTaggedList(fp, "at") catch return CompilerError.SexpBuildError;
        * = doc.addFloat(at, comp.x_mm) catch return CompilerError.SexpBuildError;
        * = doc.addFloat(at, comp.y_mm) catch return CompilerError.SexpBuildError;
        * = doc.addFloat(at, comp.rot_deg) catch return CompilerError.SexpBuildError;

        const pref = doc.addTaggedList(fp, "property") catch return CompilerError.SexpBuildError;
        * = doc.addString(pref, "Reference") catch return CompilerError.SexpBuildError;
        * = doc.addString(pref, design.compRefAt(ci)) catch return CompilerError.SexpBuildError;

        const pval = doc.addTaggedList(fp, "property") catch return CompilerError.SexpBuildError;
        * = doc.addString(pval, "Value") catch return CompilerError.SexpBuildError;
        * = doc.addString(pval, design.compValueAt(ci)) catch return CompilerError.SexpBuildError;
    }

    // Emit RF Antenna Keepout Zones from constraints
    let ki: usize = 0;
    while (ki < design.constraints.length()) : (ki += 1) {
        const con = design.constraints.get(ki) ?? continue;
        if (con.kind == ConstraintKind.AntennaKeepout) {
            const z = doc.addTaggedList(root, "zone") catch return CompilerError.SexpBuildError;
            const zn = doc.addTaggedList(z, "net") catch return CompilerError.SexpBuildError;
            * = doc.addInt(zn, 0) catch return CompilerError.SexpBuildError;
            const zl = doc.addTaggedList(z, "layers") catch return CompilerError.SexpBuildError;
            * = doc.addString(zl, "F.Cu") catch return CompilerError.SexpBuildError;
            * = doc.addString(zl, "B.Cu") catch return CompilerError.SexpBuildError;
            const ko = doc.addTaggedList(z, "keepout") catch return CompilerError.SexpBuildError;
            const tr = doc.addTaggedList(ko, "tracks") catch return CompilerError.SexpBuildError;
            * = doc.addAtom(tr, "not_allowed") catch return CompilerError.SexpBuildError;
            const vi = doc.addTaggedList(ko, "vias") catch return CompilerError.SexpBuildError;
            * = doc.addAtom(vi, "not_allowed") catch return CompilerError.SexpBuildError;
            const cp = doc.addTaggedList(ko, "copperpour") catch return CompilerError.SexpBuildError;
            * = doc.addAtom(cp, "not_allowed") catch return CompilerError.SexpBuildError;
        }
    }

    return doc.serialize(alloc, true) catch return CompilerError.SexpBuildError;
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

/// Compiles JLCPCB SMT standard CPL pick-and-place CSV (`Designator,Mid X,Mid Y,Layer,Rotation`).
pub fn compileJlcpcbCplCsv(alloc: std.mem.Allocator, design: &CircuitDesign): OwnedBytes!CompilerError {
    let out = OwnedBytes.init(alloc);
    out.appendSlice("Designator,Mid X,Mid Y,Layer,Rotation\n") catch return CompilerError.OutOfMemory;
    let i: usize = 0;
    while (i < design.components.length()) : (i += 1) {
        const c = design.components.get(i) ?? continue;
        out.appendFmt("{s},{d:.2}mm,{d:.2}mm,Top,{d:.0}\n", .{
            design.compRefAt(i),
            c.x_mm,
            c.y_mm,
            c.rot_deg,
        }) catch return CompilerError.OutOfMemory;
    }
    return out;
}
