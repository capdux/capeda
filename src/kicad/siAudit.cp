// src/kicad/siAudit.cp
// Real KiCad 8/9/11 PCB Signal Integrity (SI), Differential Pair Skew,
// Power Rail IPC-2152 Width & Reference Plane Auditor.
// Parses real routed `.kicad_pcb` S-Expressions and emits structured JSON & Markdown reports
// for AI self-healing loops, CLI `capeda audit`, and manufacturing review packets.
// 100% Strict-RAII compliant (zero raw manual heap allocations).

import std from "std";
import { OwnedBytes, ManagedVec } from "cap:col";
import { SexpDoc, SexpKind, INVALID_NODE } from "./sexp.cp";

pub err SiAuditError {
    OutOfMemory,
    ParseFailed,
}

/// FR-4 effective signal propagation delay (~6.5 ps/mm for microstrip/stripline average).
pub const FR4_PROP_DELAY_PS_PER_MM: f64 = 6.5;

pub struct NetTraceMetrics {
    pub net_id: i32,
    pub name_off: u32,
    pub name_len: u32,
    pub total_length_mm: f64,
    pub min_width_mm: f64,
    pub max_width_mm: f64,
    pub segment_count: u32,
    pub via_count: u32,
    pub fcu_length_mm: f64,
    pub bcu_length_mm: f64,
    pub in2_length_mm: f64,
}

pub enum DiffProtocol: u8 {
    Pcie,
    Usb3SuperSpeed,
    HdmiTmds,
    Usb2HighSpeed,
    AudioDiff,
    GenericDiff,
}

pub struct DiffPairAudit {
    pub pos_net_idx: u32,
    pub neg_net_idx: u32,
    pub protocol: DiffProtocol,
    pub pos_length_mm: f64,
    pub neg_length_mm: f64,
    pub skew_mm: f64,
    pub skew_ps: f64,
    pub limit_mm: f64,
    pub within_spec: bool,
    pub via_delta: u32,
}

pub struct PowerRailAudit {
    pub net_idx: u32,
    pub required_width_mm: f64,
    pub actual_max_width_mm: f64,
    pub actual_min_width_mm: f64,
    pub pass: bool,
}

pub struct SiAuditReport {
    pub nets: ManagedVec<NetTraceMetrics>,
    pub net_names: OwnedBytes,
    pub diff_pairs: ManagedVec<DiffPairAudit>,
    pub power_rails: ManagedVec<PowerRailAudit>,
    pub total_segments: u32,
    pub total_vias: u32,
    pub total_copper_mm: f64,
    pub filled_zone_polygons: u32,
    pub diff_pairs_pass: u32,
    pub diff_pairs_warn: u32,
    pub power_rails_pass: u32,
    pub power_rails_fail: u32,

    pub static fn init(alloc: std.mem.Allocator): SiAuditReport {
        return SiAuditReport{
            nets: ManagedVec<NetTraceMetrics>.init(alloc),
            net_names: OwnedBytes.init(alloc),
            diff_pairs: ManagedVec<DiffPairAudit>.init(alloc),
            power_rails: ManagedVec<PowerRailAudit>.init(alloc),
            total_segments: 0,
            total_vias: 0,
            total_copper_mm: 0.0,
            filled_zone_polygons: 0,
            diff_pairs_pass: 0,
            diff_pairs_warn: 0,
            power_rails_pass: 0,
            power_rails_fail: 0,
        };
    }

    pub fn netNameAt(idx: usize): []const u8 {
        if (m := _.nets.get(idx)) {
            const s = _.net_names.asSlice();
            return s[m.name_off .. m.name_off + m.name_len];
        }
        return "";
    }

    pub fn findNetById(net_id: i32): usize? {
        let i: usize = 0;
        while (i < _.nets.length()) : (i += 1) {
            if (m := _.nets.get(i)) {
                if (m.net_id == net_id) return i;
            }
        }
        return null;
    }

    pub fn findNetByName(name: []const u8): usize? {
        let i: usize = 0;
        while (i < _.nets.length()) : (i += 1) {
            if (std.mem.eql(u8, _.netNameAt(i), name)) return i;
        }
        return null;
    }

    pub fn ensureNet(*_, net_id: i32, name: []const u8): usize!SiAuditError {
        if (name.len > 0) {
            if (existing := _.findNetByName(name)) return existing;
        }
        if (net_id >= 0) {
            if (existing := _.findNetById(net_id)) return existing;
        }
        const off: u32 = @intCast(_.net_names.length());
        _.net_names.appendSlice(name) catch return SiAuditError.OutOfMemory;
        const idx = _.nets.length();
        _.nets.push(NetTraceMetrics{
            net_id: net_id,
            name_off: off,
            name_len: @intCast(name.len),
            total_length_mm: 0.0,
            min_width_mm: 999.0,
            max_width_mm: 0.0,
            segment_count: 0,
            via_count: 0,
            fcu_length_mm: 0.0,
            bcu_length_mm: 0.0,
            in2_length_mm: 0.0,
        }) catch return SiAuditError.OutOfMemory;
        return idx;
    }

    /// Formats the SI audit as machine-readable JSON for API / AI self-healing / CapChat cards.
    pub fn toJson(alloc: std.mem.Allocator): OwnedBytes!SiAuditError {
        let out = OwnedBytes.init(alloc);
        out.appendFmt(
            "{{\"total_segments\":{d},\"total_vias\":{d},\"total_copper_mm\":{d:.2},\"filled_zone_polygons\":{d},\"power_rails_pass\":{d},\"power_rails_fail\":{d},\"diff_pairs_total\":{d},\"diff_pairs_pass\":{d},\"diff_pairs_warn\":{d},\"diff_pairs\":[",
            .{
                _.total_segments,
                _.total_vias,
                _.total_copper_mm,
                _.filled_zone_polygons,
                _.power_rails_pass,
                _.power_rails_fail,
                _.diff_pairs.length(),
                _.diff_pairs_pass,
                _.diff_pairs_warn,
            },
        ) catch return SiAuditError.OutOfMemory;

        let i: usize = 0;
        while (i < _.diff_pairs.length()) : (i += 1) {
            const dp = _.diff_pairs.get(i) ?? continue;
            if (i > 0) out.appendSlice(",") catch return SiAuditError.OutOfMemory;
            const pos_name = _.netNameAt(dp.pos_net_idx);
            const neg_name = _.netNameAt(dp.neg_net_idx);
            const proto_str = diffProtocolName(dp.protocol);
            const ok_str: []const u8 = if (dp.within_spec) "true" else "false";
            out.appendFmt(
                "{{\"pos\":\"{s}\",\"neg\":\"{s}\",\"protocol\":\"{s}\",\"pos_mm\":{d:.2},\"neg_mm\":{d:.2},\"skew_mm\":{d:.2},\"skew_ps\":{d:.1},\"limit_mm\":{d:.2},\"via_delta\":{d},\"within_spec\":{s}}}",
                .{ pos_name, neg_name, proto_str, dp.pos_length_mm, dp.neg_length_mm, dp.skew_mm, dp.skew_ps, dp.limit_mm, dp.via_delta, ok_str },
            ) catch return SiAuditError.OutOfMemory;
        }
        out.appendSlice("],\"power_rails\":[") catch return SiAuditError.OutOfMemory;

        let p: usize = 0;
        while (p < _.power_rails.length()) : (p += 1) {
            const pr = _.power_rails.get(p) ?? continue;
            if (p > 0) out.appendSlice(",") catch return SiAuditError.OutOfMemory;
            const nm = _.netNameAt(pr.net_idx);
            const ok_str: []const u8 = if (pr.pass) "true" else "false";
            out.appendFmt(
                "{{\"net\":\"{s}\",\"required_mm\":{d:.2},\"max_width_mm\":{d:.2},\"min_width_mm\":{d:.2},\"pass\":{s}}}",
                .{ nm, pr.required_width_mm, pr.actual_max_width_mm, pr.actual_min_width_mm, ok_str },
            ) catch return SiAuditError.OutOfMemory;
        }
        out.appendSlice("]}") catch return SiAuditError.OutOfMemory;
        return out;
    }

    /// Formats a human-readable engineering Markdown SI report for factory/review handoff.
    pub fn toMarkdown(alloc: std.mem.Allocator, board_name: []const u8): OwnedBytes!SiAuditError {
        let out = OwnedBytes.init(alloc);
        out.appendFmt(
            "# Signal Integrity & Power Width Audit — `{s}`\n\n- **Total Routed Segments**: {d} ({d:.2} mm copper)\n- **Total Vias**: {d}\n- **Filled Reference Plane Polygons**: {d}\n- **IPC-2152 Power Rails**: {d} PASS / {d} FAIL\n- **Differential Pairs**: {d} total ({d} within tight spec, {d} advisory length-tune)\n\n",
            .{
                board_name,
                _.total_segments,
                _.total_copper_mm,
                _.total_vias,
                _.filled_zone_polygons,
                _.power_rails_pass,
                _.power_rails_fail,
                _.diff_pairs.length(),
                _.diff_pairs_pass,
                _.diff_pairs_warn,
            },
        ) catch return SiAuditError.OutOfMemory;

        if (_.diff_pairs.length() > 0) {
            out.appendSlice("## Differential Pair Length & Skew\n\n| Positive Net | Negative Net | Protocol | Len+ (mm) | Len- (mm) | Skew (mm / ps) | Limit | Via Δ | Status |\n|---|---|---|---:|---:|---:|---:|---:|---|\n") catch return SiAuditError.OutOfMemory;
            let i: usize = 0;
            while (i < _.diff_pairs.length()) : (i += 1) {
                const dp = _.diff_pairs.get(i) ?? continue;
                const status_s: []const u8 = if (dp.within_spec) "PASS" else "TUNE";
                out.appendFmt(
                    "| `{s}` | `{s}` | {s} | {d:.2} | {d:.2} | {d:.2} mm ({d:.1} ps) | <= {d:.2} mm | {d} | {s} |\n",
                    .{
                        _.netNameAt(dp.pos_net_idx),
                        _.netNameAt(dp.neg_net_idx),
                        diffProtocolName(dp.protocol),
                        dp.pos_length_mm,
                        dp.neg_length_mm,
                        dp.skew_mm,
                        dp.skew_ps,
                        dp.limit_mm,
                        dp.via_delta,
                        status_s,
                    },
                ) catch return SiAuditError.OutOfMemory;
            }
            out.appendSlice("\n") catch return SiAuditError.OutOfMemory;
        }

        if (_.power_rails.length() > 0) {
            out.appendSlice("## Power Rail Width Compliance (IPC-2152)\n\n| Power Net | Required Trunk (mm) | Actual Max (mm) | Actual Min (mm) | Status |\n|---|---:|---:|---:|---|\n") catch return SiAuditError.OutOfMemory;
            let p: usize = 0;
            while (p < _.power_rails.length()) : (p += 1) {
                const pr = _.power_rails.get(p) ?? continue;
                const st: []const u8 = if (pr.pass) "PASS" else "FAIL";
                out.appendFmt(
                    "| `{s}` | >= {d:.2} | {d:.2} | {d:.2} | {s} |\n",
                    .{ _.netNameAt(pr.net_idx), pr.required_width_mm, pr.actual_max_width_mm, pr.actual_min_width_mm, st },
                ) catch return SiAuditError.OutOfMemory;
            }
        }
        return out;
    }

    ~init() {
        _.nets.~init();
        _.net_names.~init();
        _.diff_pairs.~init();
        _.power_rails.~init();
    }
}

pub fn diffProtocolName(p: DiffProtocol): []const u8 {
    return switch (p) {
        DiffProtocol.Pcie => "PCIe Gen2/3",
        DiffProtocol.Usb3SuperSpeed => "USB 3.2 SS",
        DiffProtocol.HdmiTmds => "HDMI 2.1 TMDS",
        DiffProtocol.Usb2HighSpeed => "USB 2.0 HS",
        DiffProtocol.AudioDiff => "Audio Diff",
        DiffProtocol.GenericDiff => "Diff Pair",
    };
}

fn containsStr(hay: []const u8, needle: []const u8): bool {
    return std.mem.indexOf(u8, hay, needle) != null;
}

fn endsWithStr(hay: []const u8, suffix: []const u8): bool {
    return std.mem.endsWith(u8, hay, suffix);
}

fn parseFloatText(s: []const u8): f64 {
    return std.fmt.parseFloat(f64, s) catch 0.0;
}

fn parseIntText(s: []const u8): i32 {
    return std.fmt.parseInt(i32, s, 10) catch -1;
}

fn classifyDiffProtocol(pos_name: []const u8): DiffProtocol {
    if (containsStr(pos_name, "PCIE")) return DiffProtocol.Pcie;
    if (containsStr(pos_name, "HDMI")) return DiffProtocol.HdmiTmds;
    if (containsStr(pos_name, "TX1_") || containsStr(pos_name, "RX1_") || containsStr(pos_name, "SSTX") || containsStr(pos_name, "SSRX") || (containsStr(pos_name, "USB") && (containsStr(pos_name, "_TX_") || containsStr(pos_name, "_RX_")))) {
        return DiffProtocol.Usb3SuperSpeed;
    }
    if (containsStr(pos_name, "USB") && endsWithStr(pos_name, "_DP")) return DiffProtocol.Usb2HighSpeed;
    if (containsStr(pos_name, "SPK_") || containsStr(pos_name, "MIC")) return DiffProtocol.AudioDiff;
    return DiffProtocol.GenericDiff;
}

fn diffLimitMm(p: DiffProtocol): f64 {
    return switch (p) {
        DiffProtocol.Pcie => 2.54,
        DiffProtocol.Usb3SuperSpeed => 2.54,
        DiffProtocol.HdmiTmds => 3.81,
        DiffProtocol.Usb2HighSpeed => 5.08,
        DiffProtocol.AudioDiff => 25.0,
        DiffProtocol.GenericDiff => 5.08,
    };
}

/// Returns required IPC-2152 power trunk width (mm) or 0.0 if not a power rail.
fn requiredPowerRailWidthMm(net_name: []const u8): f64 {
    if (net_name.len == 0) return 0.0;
    if (std.mem.eql(u8, net_name, "GND") || std.mem.eql(u8, net_name, "AGND") || std.mem.eql(u8, net_name, "DGND")) {
        return 0.0; // Plane-referenced ground net
    }
    if (containsStr(net_name, "VBUS") || containsStr(net_name, "VSYS") || containsStr(net_name, "SW_5V") || containsStr(net_name, "SW_BUCK") || std.mem.eql(u8, net_name, "RGB_VDD")) {
        return 0.50;
    }
    if (containsStr(net_name, "VDD_") || containsStr(net_name, "AVDD") || std.mem.eql(u8, net_name, "MIC_VDD") || std.mem.eql(u8, net_name, "TOP_3V3") || containsStr(net_name, "VCC_3V3") || std.mem.eql(u8, net_name, "SW_3V3")) {
        return 0.30;
    }
    return 0.0;
}

fn resolveNetChild(doc: &SexpDoc, report: *SiAuditReport, item_node: u32): usize? {
    const net_node = doc.findChild(item_node, "net");
    if (net_node == INVALID_NODE) return null;
    const val_node = doc.childAt(net_node, 1);
    if (val_node == INVALID_NODE) return null;
    const n = doc.getNode(val_node) ?? return null;
    const txt = doc.nodeText(val_node);
    if (txt.len == 0) return null;
    if (n.kind == SexpKind.String) {
        return report.ensureNet(-1, txt) catch null;
    }
    const id = parseIntText(txt);
    if (id >= 0) {
        return report.findNetById(id);
    }
    return report.ensureNet(-1, txt) catch null;
}

/// Audits a real KiCad 8/9/11 `.kicad_pcb` file for trace lengths, differential-pair skew,
/// IPC-2152 power trunk widths, via counts, and reference plane copper fill.
pub fn auditKicadPcbSi(alloc: std.mem.Allocator, pcb_text: []const u8): SiAuditReport!SiAuditError {
    let doc = SexpDoc.parse(alloc, pcb_text) catch return SiAuditError.ParseFailed;
    defer doc.~init();

    let report = SiAuditReport.init(alloc);
    if (doc.nodeCount() == 0) return report;

    const root = doc.getNode(0) ?? return report;

    // Pass 1: Collect top-level `(net <id> "<name>")` declarations
    let cur = root.first_child;
    while (cur != INVALID_NODE) {
        const cn = doc.getNode(cur) ?? break;
        if (cn.kind == SexpKind.List) {
            const tag = doc.nodeTag(cur);
            if (std.mem.eql(u8, tag, "net")) {
                const id_node = doc.childAt(cur, 1);
                const name_node = doc.childAt(cur, 2);
                if (id_node != INVALID_NODE && name_node != INVALID_NODE) {
                    const nid = parseIntText(doc.nodeText(id_node));
                    const nname = doc.nodeText(name_node);
                    if (nname.len > 0) {
                        * = report.ensureNet(nid, nname)?;
                    }
                }
            }
        }
        cur = cn.next_sibling;
    }

    // Pass 2: Accumulate `(segment ...)`, `(via ...)`, and `(zone ... (filled_polygon ...))`
    cur = root.first_child;
    while (cur != INVALID_NODE) {
        const cn = doc.getNode(cur) ?? break;
        if (cn.kind == SexpKind.List) {
            const tag = doc.nodeTag(cur);
            if (std.mem.eql(u8, tag, "segment")) {
                const start_n = doc.findChild(cur, "start");
                const end_n = doc.findChild(cur, "end");
                const width_n = doc.findChild(cur, "width");
                const layer_n = doc.findChild(cur, "layer");
                if (start_n != INVALID_NODE && end_n != INVALID_NODE) {
                    const x1 = parseFloatText(doc.nodeText(doc.childAt(start_n, 1)));
                    const y1 = parseFloatText(doc.nodeText(doc.childAt(start_n, 2)));
                    const x2 = parseFloatText(doc.nodeText(doc.childAt(end_n, 1)));
                    const y2 = parseFloatText(doc.nodeText(doc.childAt(end_n, 2)));
                    const dx = x2 - x1;
                    const dy = y2 - y1;
                    const seg_len = @sqrt(dx * dx + dy * dy);
                    const w = if (width_n != INVALID_NODE) parseFloatText(doc.nodeText(doc.childAt(width_n, 1))) else 0.20;
                    const layer_txt = if (layer_n != INVALID_NODE) doc.nodeText(doc.childAt(layer_n, 1)) else "";

                    report.total_segments += 1;
                    report.total_copper_mm += seg_len;

                    if (net_idx := resolveNetChild(&doc, &report, cur)) {
                        if (m := report.nets.atMut(net_idx)) {
                            m.total_length_mm += seg_len;
                            m.segment_count += 1;
                            if (w > 0.0 && w < m.min_width_mm) m.min_width_mm = w;
                            if (w > m.max_width_mm) m.max_width_mm = w;
                            if (std.mem.eql(u8, layer_txt, "F.Cu")) {
                                m.fcu_length_mm += seg_len;
                            } else if (std.mem.eql(u8, layer_txt, "B.Cu")) {
                                m.bcu_length_mm += seg_len;
                            } else if (std.mem.eql(u8, layer_txt, "In2.Cu")) {
                                m.in2_length_mm += seg_len;
                            }
                        }
                    }
                }
            } else if (std.mem.eql(u8, tag, "via")) {
                report.total_vias += 1;
                if (net_idx := resolveNetChild(&doc, &report, cur)) {
                    if (m := report.nets.atMut(net_idx)) {
                        m.via_count += 1;
                    }
                }
            } else if (std.mem.eql(u8, tag, "zone")) {
                let zc = cn.first_child;
                while (zc != INVALID_NODE) {
                    const zn = doc.getNode(zc) ?? break;
                    if (zn.kind == SexpKind.List && std.mem.eql(u8, doc.nodeTag(zc), "filled_polygon")) {
                        report.filled_zone_polygons += 1;
                    }
                    zc = zn.next_sibling;
                }
            }
        }
        cur = cn.next_sibling;
    }

    // Pass 3: Detect Differential Pairs (`*_DP`/`*_DM` and `*_P`/`*_N`) & Power Rail Width Compliance
    let ni: usize = 0;
    while (ni < report.nets.length()) : (ni += 1) {
        const m = report.nets.get(ni) ?? continue;
        const name = report.netNameAt(ni);
        if (m.segment_count == 0) continue;

        // Power rail check
        const req_w = requiredPowerRailWidthMm(name);
        if (req_w > 0.0) {
            const ok = m.max_width_mm + 0.005 >= req_w;
            const actual_min = if (m.min_width_mm > 900.0) 0.0 else m.min_width_mm;
            report.power_rails.push(PowerRailAudit{
                net_idx: @intCast(ni),
                required_width_mm: req_w,
                actual_max_width_mm: m.max_width_mm,
                actual_min_width_mm: actual_min,
                pass: ok,
            }) catch return SiAuditError.OutOfMemory;
            if (ok) report.power_rails_pass += 1 else report.power_rails_fail += 1;
        }

        // Differential pair positive-side match
        let neg_buf: [128]u8 = undefined;
        let neg_name: []const u8 = "";
        if (endsWithStr(name, "_DP") && name.len + 1 <= neg_buf.len) {
            const stem = name[0 .. name.len - 3];
            neg_name = std.fmt.bufPrint(&neg_buf, "{s}_DM", .{stem}) catch "";
        } else if (endsWithStr(name, "_P") && name.len + 1 <= neg_buf.len) {
            const stem = name[0 .. name.len - 2];
            neg_name = std.fmt.bufPrint(&neg_buf, "{s}_N", .{stem}) catch "";
        }

        if (neg_name.len > 0) {
            if (neg_idx := report.findNetByName(neg_name)) {
                if (neg_m := report.nets.get(neg_idx)) {
                    if (neg_m.segment_count > 0) {
                        const proto = classifyDiffProtocol(name);
                        const lim = diffLimitMm(proto);
                        const skew = @abs(m.total_length_mm - neg_m.total_length_mm);
                        const skew_ps = skew * FR4_PROP_DELAY_PS_PER_MM;
                        const vdelta: u32 = if (m.via_count >= neg_m.via_count) m.via_count - neg_m.via_count else neg_m.via_count - m.via_count;
                        const ok = skew <= lim;
                        report.diff_pairs.push(DiffPairAudit{
                            pos_net_idx: @intCast(ni),
                            neg_net_idx: @intCast(neg_idx),
                            protocol: proto,
                            pos_length_mm: m.total_length_mm,
                            neg_length_mm: neg_m.total_length_mm,
                            skew_mm: skew,
                            skew_ps: skew_ps,
                            limit_mm: lim,
                            within_spec: ok,
                            via_delta: vdelta,
                        }) catch return SiAuditError.OutOfMemory;
                        if (ok) report.diff_pairs_pass += 1 else report.diff_pairs_warn += 1;
                    }
                }
            }
        }
    }

    return report;
}
