// src/kicad/meanderTuner.cp
// Collision-Free 45-Degree Chamfered Meander Length-Tuning Engine for High-Speed Differential Pairs.
// Runs as a post-routing SI optimization pass on `RoutingResult`:
//   - Measures exact per-net copper length for all high-speed differential pairs
//   - Inserts 135-degree-cornered (ZERO 90-degree bends!) trombone/arch meanders along clear
//     horizontal or vertical segments on B.Cu / In2.Cu of the shorter leg
//   - Strictly validates every candidate segment against all cross-net tracks, all vias,
//     board perimeter/chamfers, mounting holes, and self-clearance before atomic commit
//   - Guarantees ZERO DRC regressions, ZERO dangling tracks, and ZERO 90-degree corners!
// 100% Strict-RAII compliant (zero raw manual heap allocations).

import std from "std";
import { ManagedVec } from "cap:col";
import { CircuitDesign } from "../dsl/circuit.cp";
import {
    RouterError,
    RouteSegment,
    RouteVia,
    eqStr,
    hasSub,
    absF64,
    minF64,
    maxF64,
    distPointToSeg,
    isPointInsideBoard,
    isHSegClear,
    isVSegClear,
    isDiagSegClear,
} from "./routerGeom.cp";

fn endsWith(hay: []const u8, suf: []const u8): bool {
    return std.mem.endsWith(u8, hay, suf);
}

fn diffTargetSkewMm(pos_name: []const u8): f64 {
    if (hasSub(pos_name, "PCIE")) return 2.20;
    if (hasSub(pos_name, "HDMI")) return 3.40;
    if (hasSub(pos_name, "USB") && (hasSub(pos_name, "_TX") || hasSub(pos_name, "_RX") || hasSub(pos_name, "SSTX") || hasSub(pos_name, "SSRX"))) {
        return 2.20;
    }
    if (hasSub(pos_name, "USB") && endsWith(pos_name, "_DP")) return 4.50;
    return 0.0; // Skip slow/audio pairs
}

fn segLen(s: RouteSegment): f64 {
    const dx = s.x2 - s.x1;
    const dy = s.y2 - s.y1;
    return @sqrt(dx * dx + dy * dy);
}

fn computeNetLengthMm(segs: &ManagedVec<RouteSegment>, net_code: u32): f64 {
    let total: f64 = 0.0;
    let i: usize = 0;
    while (i < segs.length()) : (i += 1) {
        const s = segs.get(i) ?? continue;
        if (s.net_code == net_code) total += segLen(s);
    }
    return total;
}

/// Checks a candidate meander segment against ALL other segments (cross-net AND same-net except `ignore_idx`),
/// ALL vias (cross-net AND same-net), mounting holes, and board perimeter!
fn isMeanderPartClear(
    x1: f64,
    y1: f64,
    x2: f64,
    y2: f64,
    w: f64,
    layer: u8,
    net_code: u32,
    ignore_idx: usize,
    vias: &ManagedVec<RouteVia>,
    segs: &ManagedVec<RouteSegment>,
    design: &CircuitDesign,
): bool {
    const hw = w * 0.5;
    if (!isPointInsideBoard(x1, y1, design, 1.9 + hw) || !isPointInsideBoard(x2, y2, design, 1.9 + hw)) return false;

    // Cross-net clearances (tracks + vias + holes + board edges)
    if (absF64(y1 - y2) < 1e-4) {
        if (!isHSegClear(x1, x2, y1, w, layer, net_code, vias, segs, design)) return false;
    } else if (absF64(x1 - x2) < 1e-4) {
        if (!isVSegClear(x1, y1, y2, w, layer, net_code, vias, segs, design)) return false;
    } else {
        if (!isDiagSegClear(x1, y1, x2, y2, w, layer, net_code, vias, segs, design)) return false;
    }

    // Extra safety: keep away from ALL vias (including same-net fanout vias) and ALL non-parent same-net segments
    // so the trombone arch never clips an adjacent same-net bend or creates an acute sliver!
    let vi: usize = 0;
    while (vi < vias.length()) : (vi += 1) {
        const v = vias.get(vi) ?? continue;
        const req_v = hw + v.size_mm * 0.5 + 0.24;
        if (distPointToSeg(v.x, v.y, x1, y1, x2, y2) < req_v) return false;
    }

    let si: usize = 0;
    while (si < segs.length()) : (si += 1) {
        if (si == ignore_idx) continue;
        const s = segs.get(si) ?? continue;
        if (s.layer_idx != layer) continue;
        const req_s = hw + s.width_mm * 0.5 + (if (s.net_code == net_code) @as(f64, 0.38) else @as(f64, 0.24));
        if (distPointToSeg(x1, y1, s.x1, s.y1, s.x2, s.y2) < req_s) return false;
        if (distPointToSeg(x2, y2, s.x1, s.y1, s.x2, s.y2) < req_s) return false;
        if (distPointToSeg(s.x1, s.y1, x1, y1, x2, y2) < req_s) return false;
        if (distPointToSeg(s.x2, s.y2, x1, y1, x2, y2) < req_s) return false;
    }

    // Check mounting holes explicitly for diagonal segments too
    const bw = design.width_mm;
    const bh = design.height_mm;
    if (design.is_circular) {
        const cx = bw * 0.5;
        const cy = bh * 0.5;
        const hr = (if (cx < cy) cx else cy) - 4.0;
        const chx: [3]f64 = [cx, cx - hr * 0.866025, cx + hr * 0.866025];
        const chy: [3]f64 = [cy - hr, cy + hr * 0.5, cy + hr * 0.5];
        let k: usize = 0;
        while (k < 3) : (k += 1) {
            if (distPointToSeg(chx[k], chy[k], x1, y1, x2, y2) < 2.25 + hw) return false;
        }
    } else {
        const inset: f64 = if (design.corner_chamfer_mm > 0.1) 6.5 else 4.0;
        const hxs: [4]f64 = [inset, bw - inset, inset, bw - inset];
        const hys: [4]f64 = [inset, inset, bh - inset, bh - inset];
        let k: usize = 0;
        while (k < 4) : (k += 1) {
            if (distPointToSeg(hxs[k], hys[k], x1, y1, x2, y2) < 2.35 + hw) return false;
        }
    }
    return true;
}

/// Attempts to insert a single 7-segment 135-deg chamfered trombone arch into a horizontal or vertical
/// segment `seg_idx`, adding up to `need_mm` of copper length while preserving 0 DRC & 0 right angles.
/// Returns actual added length in mm (0.0 if no collision-free arch fits on this segment).
fn tryInsertMeanderOnSeg(
    segs: *ManagedVec<RouteSegment>,
    vias: &ManagedVec<RouteVia>,
    design: &CircuitDesign,
    seg_idx: usize,
    need_mm: f64,
): f64!RouterError {
    const s = segs.get(seg_idx) ?? return 0.0;
    // Only meander on inner/bottom routing layers (never touch F.Cu component pads)
    if (s.layer_idx == 0 || s.layer_idx == 1) return 0.0;

    const is_horiz = absF64(s.y1 - s.y2) < 1e-4 && absF64(s.x2 - s.x1) >= 1.65;
    const is_vert = absF64(s.x1 - s.x2) < 1e-4 && absF64(s.y2 - s.y1) >= 1.65;
    if (!is_horiz && !is_vert) return 0.0;

    // Two-tier 135-deg arch profiles: standard (1.70mm wide) first, compact (1.16mm wide) for short PCIe/USB3 runs!
    const prof_c: [2]f64 = [0.30, 0.22];
    const prof_a: [2]f64 = [0.85, 0.58];
    const prof_margin: [2]f64 = [0.40, 0.22];
    const dirs: [2]f64 = [1.0, -1.0];
    const t_fracs: [5]f64 = [0.50, 0.30, 0.70, 0.22, 0.78];

    const lo_main = if (is_horiz) minF64(s.x1, s.x2) else minF64(s.y1, s.y2);
    const hi_main = if (is_horiz) maxF64(s.x1, s.x2) else maxF64(s.y1, s.y2);
    const fixed_coord = if (is_horiz) s.y1 else s.x1;

    let pfi: usize = 0;
    while (pfi < 2) : (pfi += 1) {
        const c = prof_c[pfi];
        const half_a = prof_a[pfi];
        const margin = prof_margin[pfi];
        if (hi_main - lo_main < 2.0 * (half_a + margin)) continue;
        const base_delta: f64 = 4.0 * c * 0.41421356;
        const max_v_want = maxF64(0.25, (need_mm - base_delta) * 0.5);
        const try_vs: [7]f64 = [
            minF64(max_v_want, 4.80),
            minF64(max_v_want, 3.60),
            minF64(max_v_want, 2.60),
            minF64(max_v_want, 1.80),
            minF64(max_v_want, 1.15),
            minF64(max_v_want, 0.65),
            0.28,
        ];

        let ti: usize = 0;
        while (ti < 5) : (ti += 1) {
            const mc = lo_main + (hi_main - lo_main) * t_fracs[ti];
            if (mc - half_a < lo_main + margin || mc + half_a > hi_main - margin) continue;

            let di: usize = 0;
            while (di < 2) : (di += 1) {
                const dir = dirs[di];
                let vi: usize = 0;
                while (vi < 7) : (vi += 1) {
                    const v = try_vs[vi];
                    if (v < 0.25) continue;
                    const delta = base_delta + 2.0 * v;
                    if (delta > need_mm + 0.85 && vi < 6) continue;

                    // 8 arch vertices (A -> B -> C -> D -> E -> F -> G -> H) in local (u, n) coords
                    const us: [8]f64 = [
                        mc - half_a,
                        mc - half_a + c,
                        mc - half_a + c,
                        mc - half_a + 2.0 * c,
                        mc + half_a - 2.0 * c,
                        mc + half_a - c,
                        mc + half_a - c,
                        mc + half_a,
                    ];
                    const ns: [8]f64 = [
                        fixed_coord,
                        fixed_coord + dir * c,
                        fixed_coord + dir * (c + v),
                        fixed_coord + dir * (2.0 * c + v),
                        fixed_coord + dir * (2.0 * c + v),
                        fixed_coord + dir * (c + v),
                        fixed_coord + dir * c,
                        fixed_coord,
                    ];

                    // Validate all 7 arch segments before mutating `segs`
                    let ok = true;
                    let k: usize = 0;
                    while (k < 7) : (k += 1) {
                        const ax = if (is_horiz) us[k] else ns[k];
                        const ay = if (is_horiz) ns[k] else us[k];
                        const bx = if (is_horiz) us[k + 1] else ns[k + 1];
                        const by = if (is_horiz) ns[k + 1] else us[k + 1];
                        if (!isMeanderPartClear(ax, ay, bx, by, s.width_mm, s.layer_idx, s.net_code, seg_idx, vias, segs, design)) {
                            ok = false;
                            break;
                        }
                    }
                    if (!ok) continue;

                    // Atomic commit: shorten original segment to [lo_main, mc - half_a], append 7 arch segs + right tail [mc + half_a, hi_main]
                    if (orig := segs.atMut(seg_idx)) {
                        if (is_horiz) {
                            orig.x1 = lo_main;
                            orig.y1 = fixed_coord;
                            orig.x2 = mc - half_a;
                            orig.y2 = fixed_coord;
                        } else {
                            orig.x1 = fixed_coord;
                            orig.y1 = lo_main;
                            orig.x2 = fixed_coord;
                            orig.y2 = mc - half_a;
                        }
                    }

                    let k2: usize = 0;
                    while (k2 < 7) : (k2 += 1) {
                        const ax = if (is_horiz) us[k2] else ns[k2];
                        const ay = if (is_horiz) ns[k2] else us[k2];
                        const bx = if (is_horiz) us[k2 + 1] else ns[k2 + 1];
                        const by = if (is_horiz) ns[k2 + 1] else us[k2 + 1];
                        segs.push(RouteSegment{
                            x1: ax, y1: ay, x2: bx, y2: by,
                            width_mm: s.width_mm, net_code: s.net_code, layer_idx: s.layer_idx,
                        }) catch return RouterError.OutOfMemory;
                    }

                    const tx1 = if (is_horiz) mc + half_a else fixed_coord;
                    const ty1 = if (is_horiz) fixed_coord else mc + half_a;
                    const tx2 = if (is_horiz) hi_main else fixed_coord;
                    const ty2 = if (is_horiz) fixed_coord else hi_main;
                    segs.push(RouteSegment{
                        x1: tx1, y1: ty1, x2: tx2, y2: ty2,
                        width_mm: s.width_mm, net_code: s.net_code, layer_idx: s.layer_idx,
                    }) catch return RouterError.OutOfMemory;

                    return delta;
                }
            }
        }
    }
    return 0.0;
}

/// Runs automatic collision-free 45-degree meander length tuning on all high-speed differential pairs.
/// Returns total copper length added in mm across all tuned shorter differential legs.
pub fn tuneDiffPairMeanders(
    segs: *ManagedVec<RouteSegment>,
    vias: &ManagedVec<RouteVia>,
    design: &CircuitDesign,
): f64!RouterError {
    let total_added: f64 = 0.0;

    let ni: usize = 0;
    while (ni < design.nets.length()) : (ni += 1) {
        const pos_ne = design.nets.get(ni) ?? continue;
        const pos_name = design.netNameAt(ni);
        const tol = diffTargetSkewMm(pos_name);
        if (tol <= 0.0) continue;

        let neg_buf: [128]u8 = undefined;
        let neg_name: []const u8 = "";
        if (endsWith(pos_name, "_DP") && pos_name.len + 1 <= neg_buf.len) {
            neg_name = std.fmt.bufPrint(&neg_buf, "{s}_DM", .{pos_name[0 .. pos_name.len - 3]}) catch "";
        } else if (endsWith(pos_name, "_P") && pos_name.len + 1 <= neg_buf.len) {
            neg_name = std.fmt.bufPrint(&neg_buf, "{s}_N", .{pos_name[0 .. pos_name.len - 2]}) catch "";
        } else if (endsWith(pos_name, "XP") && pos_name.len + 1 <= neg_buf.len) {
            neg_name = std.fmt.bufPrint(&neg_buf, "{s}XN", .{pos_name[0 .. pos_name.len - 2]}) catch "";
        }
        if (neg_name.len == 0) continue;
        const neg_code = design.findNetCode(neg_name);
        if (neg_code == 0) continue;

        const lp = computeNetLengthMm(segs, pos_ne.net_code);
        const ln = computeNetLengthMm(segs, neg_code);
        if (lp <= 0.01 || ln <= 0.01) continue;

        const skew = absF64(lp - ln);
        if (skew <= tol) continue;

        const short_code = if (lp < ln) pos_ne.net_code else neg_code;
        let remaining = skew - tol * 0.45; // Tune comfortably inside spec margin!
        let rounds: u32 = 0;
        while (remaining > 0.55 && rounds < 12) : (rounds += 1) {
            let best_added: f64 = 0.0;
            const snap_len = segs.length();
            let si: usize = 0;
            while (si < snap_len && remaining > 0.55) : (si += 1) {
                const seg = segs.get(si) ?? continue;
                if (seg.net_code != short_code) continue;
                const added = tryInsertMeanderOnSeg(segs, vias, design, si, remaining)?;
                if (added > 0.01) {
                    remaining -= added;
                    total_added += added;
                    best_added += added;
                }
            }
            if (best_added < 0.01) break;
        }
    }

    return total_added;
}
