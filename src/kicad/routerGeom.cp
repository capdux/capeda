// src/kicad/routerGeom.cp
// Core PCB Routing Types, IPC-2152 Net-Class Width Rules, Specctra DSN Exporter,
// and Exact 2D Clearance / Keepout / Intersection Geometry Primitives.
// Extracted from `src/kicad/router.cp` to enforce strict <= 1,500 lines/file modularity.
// 100% Strict-RAII compliant (zero raw manual heap allocations).

import std from "std";
import { OwnedBytes, ManagedVec } from "cap:col";
import { CircuitDesign } from "../dsl/circuit.cp";

pub err RouterError {
    OutOfMemory,
}

pub struct RouteSegment {
    pub x1: f64,
    pub y1: f64,
    pub x2: f64,
    pub y2: f64,
    pub width_mm: f64,
    pub net_code: u32,
    pub layer_idx: u8, // 0=F.Cu, 1=In1.Cu, 2=In2.Cu, 3=B.Cu
}

pub struct RouteVia {
    pub x: f64,
    pub y: f64,
    pub size_mm: f64,
    pub drill_mm: f64,
    pub net_code: u32,
}

pub fn eqStr(a: []const u8, b: []const u8): bool {
    return std.mem.eql(u8, a, b);
}

pub fn hasSub(hay: []const u8, needle: []const u8): bool {
    return std.mem.indexOf(u8, hay, needle) != null;
}

pub fn absF64(v: f64): f64 {
    return if (v < 0.0) -v else v;
}

pub fn minF64(a: f64, b: f64): f64 {
    return if (a < b) a else b;
}

pub fn maxF64(a: f64, b: f64): f64 {
    return if (a > b) a else b;
}

/// Identifies high-speed differential nets (PCIe, HDMI TMDS, USB 3.2 SS, USB 2.0 HS)
/// so the multilayer router schedules them into clean parallel corridors ahead of slow GPIOs.
pub fn isHighSpeedDiffNet(net_name: []const u8): bool {
    if (hasSub(net_name, "PCIE_TX") || hasSub(net_name, "PCIE_RX") || hasSub(net_name, "PCIE_REFCLK")) return true;
    if (hasSub(net_name, "HDMI_TX")) return true;
    if (hasSub(net_name, "USB_") && (hasSub(net_name, "_DP") || hasSub(net_name, "_DM") || hasSub(net_name, "_TX") || hasSub(net_name, "_RX") || hasSub(net_name, "SSTX") || hasSub(net_name, "SSRX"))) {
        return true;
    }
    return eqStr(net_name, "USB_DP") || eqStr(net_name, "USB_DM");
}

/// IPC-2152 / Multilayer Net-Class Trace Width Selector.
pub fn netClassTraceWidth(net_name: []const u8, is_circular: bool): f64 {
    if (eqStr(net_name, "VBUS_IN") || eqStr(net_name, "VBUS_5V") || eqStr(net_name, "VSYS") ||
        eqStr(net_name, "VBUS_PD_12V") || eqStr(net_name, "VSYS_5V") || eqStr(net_name, "SW_5V") ||
        eqStr(net_name, "VBUS_HUB_5V") || eqStr(net_name, "VBUS_CAM_5V") ||
        eqStr(net_name, "VBAT") || eqStr(net_name, "SW_BUCK") || eqStr(net_name, "SPK_P") ||
        eqStr(net_name, "SPK_N") || eqStr(net_name, "RGB_VDD"))
    {
        return 0.55;
    }
    if (eqStr(net_name, "VDD_DIG_3V3") || eqStr(net_name, "AVDD_3V3") || eqStr(net_name, "VDD_3V3") ||
        eqStr(net_name, "SW_3V3") || eqStr(net_name, "MIC_VDD") || eqStr(net_name, "TOP_3V3") || eqStr(net_name, "3V3"))
    {
        return 0.35;
    }
    if (isHighSpeedDiffNet(net_name)) {
        return 0.20;
    }
    return if (is_circular) 0.18 else 0.20;
}

pub fn netClassFanoutWidth(net_name: []const u8, fine_pitch: bool): f64 {
    if (fine_pitch) return 0.13;
    if (eqStr(net_name, "VBUS_IN") || eqStr(net_name, "VBUS_5V") || eqStr(net_name, "VSYS") ||
        eqStr(net_name, "VBUS_PD_12V") || eqStr(net_name, "VSYS_5V") || eqStr(net_name, "SW_5V") ||
        eqStr(net_name, "VBUS_HUB_5V") || eqStr(net_name, "VBUS_CAM_5V") ||
        eqStr(net_name, "VBAT") || eqStr(net_name, "SW_BUCK") || eqStr(net_name, "SPK_P") ||
        eqStr(net_name, "SPK_N") || eqStr(net_name, "RGB_VDD"))
    {
        return 0.35;
    }
    if (eqStr(net_name, "VDD_DIG_3V3") || eqStr(net_name, "AVDD_3V3") || eqStr(net_name, "VDD_3V3") ||
        eqStr(net_name, "SW_3V3") || eqStr(net_name, "MIC_VDD") || eqStr(net_name, "TOP_3V3") || eqStr(net_name, "3V3") || eqStr(net_name, "GND"))
    {
        return 0.25;
    }
    return 0.18;
}

/// Exports a standard Specctra `.dsn` file ready for FreeRouting headless autorouting.
pub fn exportSpecctraDsn(alloc: std.mem.Allocator, design: &CircuitDesign): OwnedBytes!RouterError {
    let out = OwnedBytes.init(alloc);
    out.appendFmt("(pcb \"{s}.dsn\"\n", .{design.name.asSlice()}) catch return RouterError.OutOfMemory;
    out.appendSlice("  (parser (string_quote \") (space_in_quoted_tokens on) (host_cad \"CapEDA\") (host_version \"0.9.0\"))\n") catch return RouterError.OutOfMemory;
    out.appendSlice("  (resolution um 10)\n  (unit um)\n") catch return RouterError.OutOfMemory;

    out.appendSlice("  (structure\n") catch return RouterError.OutOfMemory;
    out.appendSlice("    (layer F.Cu (type signal))\n") catch return RouterError.OutOfMemory;
    if (design.layers >= 4) {
        out.appendSlice("    (layer In1.Cu (type power))\n") catch return RouterError.OutOfMemory;
        out.appendSlice("    (layer In2.Cu (type power))\n") catch return RouterError.OutOfMemory;
    }
    out.appendSlice("    (layer B.Cu (type signal))\n") catch return RouterError.OutOfMemory;
    out.appendFmt(
        "    (boundary (path pcb 0 0 0 {d:.0} 0 {d:.0} {d:.0} 0 {d:.0} 0 0))\n",
        .{ design.width_mm * 1000.0, design.width_mm * 1000.0, design.height_mm * 1000.0, design.height_mm * 1000.0 },
    ) catch return RouterError.OutOfMemory;
    out.appendSlice("    (rule (width 200) (clearance 150))\n  )\n") catch return RouterError.OutOfMemory;

    out.appendSlice("  (placement\n") catch return RouterError.OutOfMemory;
    let ci: usize = 0;
    while (ci < design.components.length()) : (ci += 1) {
        const c = design.components.get(ci) ?? continue;
        out.appendFmt(
            "    (component \"{s}\" (place {s} {d:.1} {d:.1} front {d:.0}))\n",
            .{ design.compFootprintAt(ci), design.compRefAt(ci), c.x_mm * 1000.0, c.y_mm * 1000.0, c.rot_deg },
        ) catch return RouterError.OutOfMemory;
    }
    out.appendSlice("  )\n") catch return RouterError.OutOfMemory;

    out.appendSlice("  (network\n") catch return RouterError.OutOfMemory;
    let ni: usize = 0;
    while (ni < design.nets.length()) : (ni += 1) {
        const net_name = design.netNameAt(ni);
        out.appendFmt("    (net \"{s}\" (pins", .{net_name}) catch return RouterError.OutOfMemory;
        let ki: usize = 0;
        while (ki < design.connections.length()) : (ki += 1) {
            if (eqStr(design.connNetAt(ki), net_name)) {
                out.appendFmt(" {s}-{s}", .{ design.connRefAt(ki), design.connPinAt(ki) }) catch return RouterError.OutOfMemory;
            }
        }
        out.appendSlice("))\n") catch return RouterError.OutOfMemory;
    }
    out.appendSlice("  )\n)\n") catch return RouterError.OutOfMemory;
    return out;
}

pub fn distPointToSeg(px: f64, py: f64, x1: f64, y1: f64, x2: f64, y2: f64): f64 {
    const dx = x2 - x1;
    const dy = y2 - y1;
    const len2 = dx * dx + dy * dy;
    if (len2 < 1e-9) {
        return @sqrt((px - x1) * (px - x1) + (py - y1) * (py - y1));
    }
    let t = ((px - x1) * dx + (py - y1) * dy) / len2;
    if (t < 0.0) t = 0.0;
    if (t > 1.0) t = 1.0;
    const cx = x1 + t * dx;
    const cy = y1 + t * dy;
    return @sqrt((px - cx) * (px - cx) + (py - cy) * (py - cy));
}

pub fn distToHSeg(px: f64, py: f64, x1: f64, x2: f64, y: f64): f64 {
    const lo = minF64(x1, x2);
    const hi = maxF64(x1, x2);
    const cx = if (px < lo) lo else if (px > hi) hi else px;
    const dx = px - cx;
    const dy = py - y;
    return @sqrt(dx * dx + dy * dy);
}

pub fn distToVSeg(px: f64, py: f64, x: f64, y1: f64, y2: f64): f64 {
    const lo = minF64(y1, y2);
    const hi = maxF64(y1, y2);
    const cy = if (py < lo) lo else if (py > hi) hi else py;
    const dx = px - x;
    const dy = py - cy;
    return @sqrt(dx * dx + dy * dy);
}

pub fn isPointClearOfFootprints(x: f64, y: f64, design: &CircuitDesign): bool {
    let i: usize = 0;
    while (i < design.components.length()) : (i += 1) {
        const comp = design.components.get(i) ?? continue;
        const fp = design.compFootprintAt(i);
        let hw: f64 = 2.15;
        let hh: f64 = 1.85;
        if (hasSub(fp, "ESP32-S31-WROOM-3")) {
            hw = 11.4; hh = 12.4;
        } else if (hasSub(fp, "ESP32-S3")) {
            hw = 10.2; hh = 11.2;
        } else if (hasSub(fp, "USB_C")) {
            hw = 5.4; hh = 4.6;
        } else if (hasSub(fp, "FPC_12P")) {
            hw = 4.8; hh = 2.6;
        } else if (hasSub(fp, "DPDT_Slide")) {
            hw = 2.9; hh = 4.3;
        } else if (hasSub(fp, "Inductor_SMD") || hasSub(fp, "L_4.0x4.0")) {
            hw = 2.9; hh = 2.9;
        } else if (hasSub(fp, "SOIC-8")) {
            hw = 4.0; hh = 3.2;
        } else if (hasSub(fp, "QFN-32") || hasSub(fp, "VQFN-24")) {
            hw = 3.2; hh = 3.2;
        } else if (hasSub(fp, "U.FL") || hasSub(fp, "IPEX")) {
            hw = 2.5; hh = 2.2;
        } else if (hasSub(fp, "SW_SPST")) {
            hw = 2.95; hh = 1.95;
        } else if (hasSub(fp, "JST_PH")) {
            hw = 3.4; hh = 2.6;
        } else if (hasSub(fp, "RK3576_SOM_Mezz")) {
            hw = 13.5; hh = 13.5;
        } else if (hasSub(fp, "Mini_HDMI_19P")) {
            hw = 6.2; hh = 4.6;
        } else if (hasSub(fp, "M2_KeyM_2242")) {
            hw = 11.8; hh = 3.6;
        } else if (hasSub(fp, "WiFi6_RTL8852BS")) {
            hw = 7.4; hh = 7.4;
        } else if (hasSub(fp, "CR1220_Holder")) {
            hw = 8.4; hh = 7.2;
        } else if (hasSub(fp, "USB_C_24P_USB3")) {
            hw = 5.4; hh = 4.6;
        } else if (hasSub(fp, "ESSOP-10")) {
            hw = 3.6; hh = 3.2;
        } else if (hasSub(fp, "Crystal_SMD_3215") || hasSub(fp, "SOD-123")) {
            hw = 2.4; hh = 1.6;
        } else if (hasSub(fp, "TouchSpring")) {
            hw = 3.8; hh = 3.8;
        } else if (hasSub(fp, "QFN") || hasSub(fp, "AW87390") || hasSub(fp, "INMP441") || hasSub(fp, "MEMS_BottomPort")) {
            hw = 2.6; hh = 2.9;
        }
        if (absF64(x - comp.x_mm) < hw && absF64(y - comp.y_mm) < hh) {
            return false;
        }
    }
    return true;
}

pub fn isPointInsideBoard(x: f64, y: f64, design: &CircuitDesign, margin: f64): bool {
    if (design.is_circular) {
        const cx = design.width_mm * 0.5;
        const cy = design.height_mm * 0.5;
        const r = (if (cx < cy) cx else cy) - margin;
        const dx = x - cx;
        const dy = y - cy;
        return @sqrt(dx * dx + dy * dy) <= r;
    }
    if (x < margin || x > design.width_mm - margin || y < margin || y > design.height_mm - margin) return false;
    if (design.corner_chamfer_mm > 0.1) {
        const cx = design.width_mm * 0.5;
        const cy = design.height_mm * 0.5;
        if (absF64(x - cx) + absF64(y - cy) > (cx + cy) - design.corner_chamfer_mm - margin * 1.42) return false;
    }
    return true;
}

pub fn clearOfKeepouts(x: f64, y: f64, design: &CircuitDesign, min_d: f64): bool {
    if (!isPointInsideBoard(x, y, design, 1.45)) return false;
    const w = design.width_mm;
    const h = design.height_mm;
    if (design.is_circular) {
        const cx = w * 0.5;
        const cy = h * 0.5;
        const hr = (if (cx < cy) cx else cy) - 4.0;
        const chx: [3]f64 = [cx, cx - hr * 0.866025, cx + hr * 0.866025];
        const chy: [3]f64 = [cy - hr, cy + hr * 0.5, cy + hr * 0.5];
        let i: usize = 0;
        while (i < 3) : (i += 1) {
            const dx = x - chx[i];
            const dy = y - chy[i];
            if (@sqrt(dx * dx + dy * dy) < min_d) return false;
        }
        let ci: usize = 0;
        while (ci < design.components.length()) : (ci += 1) {
            if (hasSub(design.compFootprintAt(ci), "MEMS_BottomPort")) {
                if (comp := design.components.get(ci)) {
                    const dx = x - comp.x_mm;
                    const dy = y - comp.y_mm;
                    if (@sqrt(dx * dx + dy * dy) < 1.25) return false;
                }
            }
        }
        return true;
    }
    const inset: f64 = if (design.corner_chamfer_mm > 0.1) 6.5 else 4.0;
    const hxs: [4]f64 = [inset, w - inset, inset, w - inset];
    const hys: [4]f64 = [inset, inset, h - inset, h - inset];
    let i: usize = 0;
    while (i < 4) : (i += 1) {
        const dx = x - hxs[i];
        const dy = y - hys[i];
        if (@sqrt(dx * dx + dy * dy) < min_d) return false;
    }
    if (design.corner_chamfer_mm <= 0.1 && x >= 24.2 && x <= 43.8 && y <= 5.6) return false;
    return true;
}

pub fn isPointClearOfOtherSegs(
    x: f64,
    y: f64,
    net_code: u32,
    segs: &ManagedVec<RouteSegment>,
    via_sz: f64,
): bool {
    let i: usize = 0;
    while (i < segs.length()) : (i += 1) {
        const s = segs.get(i) ?? continue;
        if (s.net_code == net_code) continue;
        const req_d = via_sz * 0.5 + s.width_mm * 0.5 + 0.22;
        if (distPointToSeg(x, y, s.x1, s.y1, s.x2, s.y2) < req_d) return false;
    }
    return true;
}

pub fn isPointClearOfAllVias(
    x: f64,
    y: f64,
    net_code: u32,
    vias: &ManagedVec<RouteVia>,
    min_cross_sep: f64,
    min_same_sep: f64,
): bool {
    let i: usize = 0;
    while (i < vias.length()) : (i += 1) {
        const v = vias.get(i) ?? continue;
        const dx = x - v.x;
        const dy = y - v.y;
        const d = @sqrt(dx * dx + dy * dy);
        if (v.net_code == net_code) {
            if (d >= 0.02 && d < min_same_sep) return false;
        } else {
            if (d < min_cross_sep) return false;
        }
    }
    return true;
}

pub fn addViaUnique(
    vias: *ManagedVec<RouteVia>,
    x: f64,
    y: f64,
    size_mm: f64,
    drill_mm: f64,
    net_code: u32,
): void!RouterError {
    let i: usize = 0;
    while (i < vias.length()) : (i += 1) {
        const v = vias.get(i) ?? continue;
        if (v.net_code == net_code) {
            const dx = x - v.x;
            const dy = y - v.y;
            if (@sqrt(dx * dx + dy * dy) < 0.02) return;
        }
    }
    vias.push(RouteVia{
        x: x, y: y, size_mm: size_mm, drill_mm: drill_mm, net_code: net_code,
    }) catch return RouterError.OutOfMemory;
}

pub fn isVSegClear(
    x: f64,
    y1: f64,
    y2: f64,
    width_mm: f64,
    layer: u8,
    net_code: u32,
    vias: &ManagedVec<RouteVia>,
    segs: &ManagedVec<RouteSegment>,
    design: &CircuitDesign,
): bool {
    const w = design.width_mm;
    const h = design.height_mm;
    const half_w = width_mm * 0.5;
    if (x < 1.5 + half_w || x > w - 1.5 - half_w) return false;
    const lo = minF64(y1, y2);
    const hi = maxF64(y1, y2);
    if (!isPointInsideBoard(x, lo, design, 1.45 + half_w) || !isPointInsideBoard(x, hi, design, 1.45 + half_w)) return false;
    if (design.is_circular) {
        const cx = w * 0.5;
        const cy = h * 0.5;
        const hr = (if (cx < cy) cx else cy) - 4.0;
        const chx: [3]f64 = [cx, cx - hr * 0.866025, cx + hr * 0.866025];
        const chy: [3]f64 = [cy - hr, cy + hr * 0.5, cy + hr * 0.5];
        let hi_idx: usize = 0;
        while (hi_idx < 3) : (hi_idx += 1) {
            if (distToVSeg(chx[hi_idx], chy[hi_idx], x, lo, hi) < 2.0 + half_w) return false;
        }
        let ci: usize = 0;
        while (ci < design.components.length()) : (ci += 1) {
            if (hasSub(design.compFootprintAt(ci), "MEMS_BottomPort")) {
                if (comp := design.components.get(ci)) {
                    if (distToVSeg(comp.x_mm, comp.y_mm, x, lo, hi) < 1.05 + half_w) return false;
                }
            }
        }
    } else {
        const inset: f64 = if (design.corner_chamfer_mm > 0.1) 6.5 else 4.0;
        const hxs: [4]f64 = [inset, w - inset, inset, w - inset];
        const hys: [4]f64 = [inset, inset, h - inset, h - inset];
        let hi_idx: usize = 0;
        while (hi_idx < 4) : (hi_idx += 1) {
            if (distToVSeg(hxs[hi_idx], hys[hi_idx], x, lo, hi) < 2.1 + half_w) return false;
        }
        if (design.corner_chamfer_mm <= 0.1 && x >= 24.2 - half_w && x <= 43.8 + half_w && lo <= 5.6 + half_w) return false;
    }
    let vi: usize = 0;
    while (vi < vias.length()) : (vi += 1) {
        const v = vias.get(vi) ?? continue;
        if (v.net_code == net_code) continue;
        const req_v = half_w + v.size_mm * 0.5 + 0.16;
        if (distToVSeg(v.x, v.y, x, lo, hi) < req_v) return false;
    }
    let si: usize = 0;
    while (si < segs.length()) : (si += 1) {
        const s = segs.get(si) ?? continue;
        if (s.layer_idx != layer || s.net_code == net_code) continue;
        const req_s = half_w + s.width_mm * 0.5 + 0.16;
        const slo = minF64(s.y1, s.y2);
        const shi = maxF64(s.y1, s.y2);
        const sxlo = minF64(s.x1, s.x2);
        const sxhi = maxF64(s.x1, s.x2);
        if (x >= sxlo - req_s && x <= sxhi + req_s && hi >= slo - req_s && lo <= shi + req_s) {
            return false;
        }
    }
    return true;
}

pub fn isHSegClear(
    x1: f64,
    x2: f64,
    y: f64,
    width_mm: f64,
    layer: u8,
    net_code: u32,
    vias: &ManagedVec<RouteVia>,
    segs: &ManagedVec<RouteSegment>,
    design: &CircuitDesign,
): bool {
    const w = design.width_mm;
    const h = design.height_mm;
    const half_w = width_mm * 0.5;
    if (y < 1.0 + half_w || y > h - 1.0 - half_w) return false;
    const lo = minF64(x1, x2);
    const hi = maxF64(x1, x2);
    if (!isPointInsideBoard(lo, y, design, 1.45 + half_w) || !isPointInsideBoard(hi, y, design, 1.45 + half_w)) return false;
    if (design.is_circular) {
        const cx = w * 0.5;
        const cy = h * 0.5;
        const hr = (if (cx < cy) cx else cy) - 4.0;
        const chx: [3]f64 = [cx, cx - hr * 0.866025, cx + hr * 0.866025];
        const chy: [3]f64 = [cy - hr, cy + hr * 0.5, cy + hr * 0.5];
        let hi_idx: usize = 0;
        while (hi_idx < 3) : (hi_idx += 1) {
            if (distToHSeg(chx[hi_idx], chy[hi_idx], lo, hi, y) < 2.0 + half_w) return false;
        }
        let ci: usize = 0;
        while (ci < design.components.length()) : (ci += 1) {
            if (hasSub(design.compFootprintAt(ci), "MEMS_BottomPort")) {
                if (comp := design.components.get(ci)) {
                    if (distToHSeg(comp.x_mm, comp.y_mm, lo, hi, y) < 1.05 + half_w) return false;
                }
            }
        }
    } else {
        const inset: f64 = if (design.corner_chamfer_mm > 0.1) 6.5 else 4.0;
        const hxs: [4]f64 = [inset, w - inset, inset, w - inset];
        const hys: [4]f64 = [inset, inset, h - inset, h - inset];
        let hi_idx: usize = 0;
        while (hi_idx < 4) : (hi_idx += 1) {
            if (distToHSeg(hxs[hi_idx], hys[hi_idx], lo, hi, y) < 2.1 + half_w) return false;
        }
        if (design.corner_chamfer_mm <= 0.1 && y <= 5.6 + half_w && hi >= 24.2 - half_w && lo <= 43.8 + half_w) return false;
    }
    let vi: usize = 0;
    while (vi < vias.length()) : (vi += 1) {
        const v = vias.get(vi) ?? continue;
        if (v.net_code == net_code) continue;
        const req_v = half_w + v.size_mm * 0.5 + 0.16;
        if (distToHSeg(v.x, v.y, lo, hi, y) < req_v) return false;
    }
    let si: usize = 0;
    while (si < segs.length()) : (si += 1) {
        const s = segs.get(si) ?? continue;
        if (s.layer_idx != layer || s.net_code == net_code) continue;
        const req_s = half_w + s.width_mm * 0.5 + 0.16;
        const slo = minF64(s.x1, s.x2);
        const shi = maxF64(s.x1, s.x2);
        const sylo = minF64(s.y1, s.y2);
        const syhi = maxF64(s.y1, s.y2);
        if (y >= sylo - req_s && y <= syhi + req_s && hi >= slo - req_s && lo <= shi + req_s) {
            return false;
        }
    }
    return true;
}

pub fn segOrient(ax: f64, ay: f64, bx: f64, by: f64, cx: f64, cy: f64): f64 {
    return (bx - ax) * (cy - ay) - (by - ay) * (cx - ax);
}

pub fn segsIntersect(ax1: f64, ay1: f64, ax2: f64, ay2: f64, bx1: f64, by1: f64, bx2: f64, by2: f64): bool {
    if (maxF64(ax1, ax2) < minF64(bx1, bx2) - 1e-6 || maxF64(bx1, bx2) < minF64(ax1, ax2) - 1e-6) return false;
    if (maxF64(ay1, ay2) < minF64(by1, by2) - 1e-6 || maxF64(by1, by2) < minF64(ay1, ay2) - 1e-6) return false;
    const o1 = segOrient(ax1, ay1, ax2, ay2, bx1, by1);
    const o2 = segOrient(ax1, ay1, ax2, ay2, bx2, by2);
    const o3 = segOrient(bx1, by1, bx2, by2, ax1, ay1);
    const o4 = segOrient(bx1, by1, bx2, by2, ax2, ay2);
    if (((o1 > 0.0 && o2 < 0.0) || (o1 < 0.0 && o2 > 0.0)) &&
        ((o3 > 0.0 && o4 < 0.0) || (o3 < 0.0 && o4 > 0.0)))
    {
        return true;
    }
    return false;
}

pub fn isDiagSegClear(
    x1: f64,
    y1: f64,
    x2: f64,
    y2: f64,
    width_mm: f64,
    layer: u8,
    net_code: u32,
    vias: &ManagedVec<RouteVia>,
    segs: &ManagedVec<RouteSegment>,
    design: &CircuitDesign,
): bool {
    const half_w = width_mm * 0.5;
    if (!isPointInsideBoard(x1, y1, design, 1.45 + half_w) || !isPointInsideBoard(x2, y2, design, 1.45 + half_w)) return false;
    let vi: usize = 0;
    while (vi < vias.length()) : (vi += 1) {
        const v = vias.get(vi) ?? continue;
        if (v.net_code == net_code) continue;
        const req_v = half_w + v.size_mm * 0.5 + 0.16;
        if (distPointToSeg(v.x, v.y, x1, y1, x2, y2) < req_v) return false;
    }
    let si: usize = 0;
    while (si < segs.length()) : (si += 1) {
        const s = segs.get(si) ?? continue;
        if (s.layer_idx != layer || s.net_code == net_code) continue;
        if (segsIntersect(x1, y1, x2, y2, s.x1, s.y1, s.x2, s.y2)) return false;
        const req_s = half_w + s.width_mm * 0.5 + 0.16;
        if (distPointToSeg(x1, y1, s.x1, s.y1, s.x2, s.y2) < req_s) return false;
        if (distPointToSeg(x2, y2, s.x1, s.y1, s.x2, s.y2) < req_s) return false;
        if (distPointToSeg(s.x1, s.y1, x1, y1, x2, y2) < req_s) return false;
        if (distPointToSeg(s.x2, s.y2, x1, y1, x2, y2) < req_s) return false;
    }
    return true;
}

fn ptNear(ax: f64, ay: f64, bx: f64, by: f64): bool {
    const dx = ax - bx;
    const dy = ay - by;
    return (dx * dx + dy * dy) < 0.0025; // <= 0.05 mm
}

/// Removes exact/reversed duplicate copper segments AND shorter collinear overlapping
/// sub-segments sharing an endpoint on the same layer & net (eliminates 0.0-deg backtrack overlaps!).
pub fn dedupCollinearSegments(alloc: std.mem.Allocator, segs: *ManagedVec<RouteSegment>): void!RouterError {
    const n = segs.length();
    if (n <= 1) return;
    let keep = ManagedVec<u8>.init(alloc);
    defer keep.~init();
    let k: usize = 0;
    while (k < n) : (k += 1) keep.push(1) catch return RouterError.OutOfMemory;

    let i: usize = 0;
    while (i < n) : (i += 1) {
        if ((keep.get(i) ?? 0) == 0) continue;
        const a = segs.get(i) ?? continue;
        const adx = a.x2 - a.x1;
        const ady = a.y2 - a.y1;
        const alen = @sqrt(adx * adx + ady * ady);
        if (alen < 0.005) {
            if (p := keep.atMut(i)) p.* = 0;
            continue;
        }

        let j: usize = i + 1;
        while (j < n) : (j += 1) {
            if ((keep.get(j) ?? 0) == 0) continue;
            const b = segs.get(j) ?? continue;
            if (a.layer_idx != b.layer_idx || a.net_code != b.net_code) continue;

            // 1. Exact or reversed duplicate segment -> keep wider, drop j
            if ((ptNear(a.x1, a.y1, b.x1, b.y1) && ptNear(a.x2, a.y2, b.x2, b.y2)) ||
                (ptNear(a.x1, a.y1, b.x2, b.y2) && ptNear(a.x2, a.y2, b.x1, b.y1)))
            {
                if (b.width_mm > a.width_mm) {
                    if (ap := segs.atMut(i)) ap.width_mm = b.width_mm;
                }
                if (kp := keep.atMut(j)) kp.* = 0;
                continue;
            }

            // 2. Shared-endpoint collinear overlap (0.0-deg backtrack) -> drop shorter overlapping sub-segment
            const bdx = b.x2 - b.x1;
            const bdy = b.y2 - b.y1;
            const blen = @sqrt(bdx * bdx + bdy * bdy);
            if (blen < 0.005) {
                if (kp := keep.atMut(j)) kp.* = 0;
                continue;
            }

            let cos_same: f64 = -2.0;
            if (ptNear(a.x1, a.y1, b.x1, b.y1)) {
                cos_same = (adx * bdx + ady * bdy) / (alen * blen);
            } else if (ptNear(a.x1, a.y1, b.x2, b.y2)) {
                cos_same = (adx * (-bdx) + ady * (-bdy)) / (alen * blen);
            } else if (ptNear(a.x2, a.y2, b.x1, b.y1)) {
                cos_same = ((-adx) * bdx + (-ady) * bdy) / (alen * blen);
            } else if (ptNear(a.x2, a.y2, b.x2, b.y2)) {
                cos_same = ((-adx) * (-bdx) + (-ady) * (-bdy)) / (alen * blen);
            }

            if (cos_same > 0.992) {
                if (alen >= blen) {
                    if (b.width_mm > a.width_mm) {
                        if (ap := segs.atMut(i)) ap.width_mm = b.width_mm;
                    }
                    if (kp := keep.atMut(j)) kp.* = 0;
                } else {
                    if (a.width_mm > b.width_mm) {
                        if (bp := segs.atMut(j)) bp.width_mm = a.width_mm;
                    }
                    if (kp := keep.atMut(i)) kp.* = 0;
                    break;
                }
            }
        }
    }

    let cleaned = ManagedVec<RouteSegment>.init(alloc);
    defer cleaned.~init();
    let m: usize = 0;
    while (m < n) : (m += 1) {
        if ((keep.get(m) ?? 0) != 0) {
            const s = segs.get(m) ?? continue;
            cleaned.push(s) catch return RouterError.OutOfMemory;
        }
    }

    segs.truncate(0);
    let r: usize = 0;
    while (r < cleaned.length()) : (r += 1) {
        const s = cleaned.get(r) ?? continue;
        segs.push(s) catch return RouterError.OutOfMemory;
    }
}
