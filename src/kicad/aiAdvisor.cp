// src/kicad/aiAdvisor.cp
// AI-Native Hardware DFM Readiness Scorer & Actionable Self-Healing Advisor.
// Synthesizes real KiCad 11 ERC JSON, real KiCad 11 DRC JSON, and High-Speed SI Audit
// metrics into a 0-100 DFM Readiness Score, production sign-off status, and concrete
// machine-actionable fix patches for AI self-healing loops & expert review handoff.
// 100% Strict-RAII compliant (zero raw manual heap allocations).

import std from "std";
import { OwnedBytes, ManagedVec } from "cap:col";
import { auditKicadPcbSi, diffProtocolName } from "./siAudit.cp";

pub err AdvisorError {
    OutOfMemory,
    AuditFailed,
}

pub enum SignoffGrade: u8 {
    ProductionReady, // Score >= 90, 0 ERC/DRC/Unconn, 0 Power Rail Fail
    NeedsSiTuning,   // 0 ERC/DRC/Unconn, advisory SI length-tuning remaining
    BlockedByDrcErc, // Any ERC error, DRC error, Unconnected item, or Power Rail Fail
}

pub enum ActionSeverity: u8 {
    Critical, // Must fix before fab
    Advisory, // Recommended high-speed SI / DFM polish
}

pub struct FixAction {
    pub severity: ActionSeverity,
    pub code_off: u32,
    pub code_len: u32,
    pub target_off: u32,
    pub target_len: u32,
    pub detail_off: u32,
    pub detail_len: u32,
}

pub struct HardwareReviewPacket {
    pub score: u32,
    pub grade: SignoffGrade,
    pub erc_errors: u32,
    pub erc_func_warnings: u32,
    pub drc_errors: u32,
    pub drc_unconnected: u32,
    pub filled_zones: u32,
    pub power_rails_pass: u32,
    pub power_rails_fail: u32,
    pub diff_pairs_pass: u32,
    pub diff_pairs_total: u32,
    pub actions: ManagedVec<FixAction>,
    pub text: OwnedBytes,

    pub static fn init(alloc: std.mem.Allocator): HardwareReviewPacket {
        return HardwareReviewPacket{
            score: 100,
            grade: SignoffGrade.ProductionReady,
            erc_errors: 0,
            erc_func_warnings: 0,
            drc_errors: 0,
            drc_unconnected: 0,
            filled_zones: 0,
            power_rails_pass: 0,
            power_rails_fail: 0,
            diff_pairs_pass: 0,
            diff_pairs_total: 0,
            actions: ManagedVec<FixAction>.init(alloc),
            text: OwnedBytes.init(alloc),
        };
    }

    pub fn pushAction(*_, sev: ActionSeverity, code: []const u8, target: []const u8, detail: []const u8): void!AdvisorError {
        const co: u32 = @intCast(_.text.length());
        _.text.appendSlice(code) catch return AdvisorError.OutOfMemory;
        const to: u32 = @intCast(_.text.length());
        _.text.appendSlice(target) catch return AdvisorError.OutOfMemory;
        const d_off: u32 = @intCast(_.text.length());
        _.text.appendSlice(detail) catch return AdvisorError.OutOfMemory;

        _.actions.push(FixAction{
            severity: sev,
            code_off: co,
            code_len: @intCast(code.len),
            target_off: to,
            target_len: @intCast(target.len),
            detail_off: d_off,
            detail_len: @intCast(detail.len),
        }) catch return AdvisorError.OutOfMemory;
    }

    pub fn codeAt(idx: usize): []const u8 {
        if (a := _.actions.get(idx)) return _.text.asSlice()[a.code_off .. a.code_off + a.code_len];
        return "";
    }

    pub fn targetAt(idx: usize): []const u8 {
        if (a := _.actions.get(idx)) return _.text.asSlice()[a.target_off .. a.target_off + a.target_len];
        return "";
    }

    pub fn detailAt(idx: usize): []const u8 {
        if (a := _.actions.get(idx)) return _.text.asSlice()[a.detail_off .. a.detail_off + a.detail_len];
        return "";
    }

    pub fn toJson(alloc: std.mem.Allocator): OwnedBytes!AdvisorError {
        let out = OwnedBytes.init(alloc);
        out.appendFmt(
            "{{\"readiness_score\":{d},\"grade\":\"{s}\",\"erc_errors\":{d},\"erc_func_warnings\":{d},\"drc_errors\":{d},\"drc_unconnected\":{d},\"filled_zones\":{d},\"power_rails_pass\":{d},\"power_rails_fail\":{d},\"diff_pairs_pass\":{d},\"diff_pairs_total\":{d},\"actions\":[",
            .{
                _.score,
                signoffGradeName(_.grade),
                _.erc_errors,
                _.erc_func_warnings,
                _.drc_errors,
                _.drc_unconnected,
                _.filled_zones,
                _.power_rails_pass,
                _.power_rails_fail,
                _.diff_pairs_pass,
                _.diff_pairs_total,
            },
        ) catch return AdvisorError.OutOfMemory;

        let i: usize = 0;
        while (i < _.actions.length()) : (i += 1) {
            const a = _.actions.get(i) ?? continue;
            if (i > 0) out.appendSlice(",") catch return AdvisorError.OutOfMemory;
            const sev_s: []const u8 = if (a.severity == ActionSeverity.Critical) "critical" else "advisory";
            out.appendFmt(
                "{{\"severity\":\"{s}\",\"code\":\"{s}\",\"target\":\"{s}\",\"detail\":\"{s}\"}}",
                .{ sev_s, _.codeAt(i), _.targetAt(i), _.detailAt(i) },
            ) catch return AdvisorError.OutOfMemory;
        }
        out.appendSlice("]}") catch return AdvisorError.OutOfMemory;
        return out;
    }

    pub fn toMarkdown(alloc: std.mem.Allocator, board_name: []const u8): OwnedBytes!AdvisorError {
        let out = OwnedBytes.init(alloc);
        out.appendFmt(
            "# AI Hardware DFM Sign-Off Report — `{s}`\n\n- **DFM Readiness Score**: **{d} / 100** (`{s}`)\n- **KiCad 11 ERC**: {d} errors, {d} functional warnings\n- **KiCad 11 DRC**: {d} errors, {d} unconnected items\n- **Reference Plane Fill**: {d} filled In1.Cu polygon(s)\n- **IPC-2152 Power Rails**: {d} PASS / {d} FAIL\n- **High-Speed Diff Pairs**: {d} / {d} within tight spec\n\n",
            .{
                board_name,
                _.score,
                signoffGradeName(_.grade),
                _.erc_errors,
                _.erc_func_warnings,
                _.drc_errors,
                _.drc_unconnected,
                _.filled_zones,
                _.power_rails_pass,
                _.power_rails_fail,
                _.diff_pairs_pass,
                _.diff_pairs_total,
            },
        ) catch return AdvisorError.OutOfMemory;

        if (_.actions.length() == 0) {
            out.appendSlice("✅ **Zero blocking or advisory findings — cleared for immediate JLCPCB fab & SMT.**\n") catch return AdvisorError.OutOfMemory;
            return out;
        }

        out.appendSlice("## Actionable Self-Healing & SI Recommendations\n\n| Severity | Code | Target | Recommended Fix |\n|---|---|---|---|\n") catch return AdvisorError.OutOfMemory;
        let i: usize = 0;
        while (i < _.actions.length()) : (i += 1) {
            const a = _.actions.get(i) ?? continue;
            const sev_s: []const u8 = if (a.severity == ActionSeverity.Critical) "CRITICAL" else "ADVISORY";
            out.appendFmt(
                "| **{s}** | `{s}` | `{s}` | {s} |\n",
                .{ sev_s, _.codeAt(i), _.targetAt(i), _.detailAt(i) },
            ) catch return AdvisorError.OutOfMemory;
        }
        return out;
    }

    ~init() {
        _.actions.~init();
        _.text.~init();
    }
}

pub fn signoffGradeName(g: SignoffGrade): []const u8 {
    return switch (g) {
        SignoffGrade.ProductionReady => "PRODUCTION_READY",
        SignoffGrade.NeedsSiTuning => "NEEDS_SI_TUNING",
        SignoffGrade.BlockedByDrcErc => "BLOCKED_BY_ERC_DRC",
    };
}

fn countSubstr(hay: []const u8, needle: []const u8): u32 {
    if (needle.len == 0 || needle.len > hay.len) return 0;
    let cnt: u32 = 0;
    let i: usize = 0;
    const lim = hay.len - needle.len + 1;
    while (i < lim) {
        if (std.mem.eql(u8, hay[i .. i + needle.len], needle)) {
            cnt += 1;
            i += needle.len;
        } else {
            i += 1;
        }
    }
    return cnt;
}

/// Evaluates real KiCad 11 PCB + optional ERC/DRC JSON outputs into a deterministic
/// 0-100 DFM Readiness Score and structured AI self-healing fix list.
pub fn generateHardwareReviewPacket(
    alloc: std.mem.Allocator,
    pcb_text: []const u8,
    erc_json: []const u8,
    drc_json: []const u8,
): HardwareReviewPacket!AdvisorError {
    let pkt = HardwareReviewPacket.init(alloc);

    let si = auditKicadPcbSi(alloc, pcb_text) catch return AdvisorError.AuditFailed;
    defer si.~init();

    pkt.filled_zones = si.filled_zone_polygons;
    pkt.power_rails_pass = si.power_rails_pass;
    pkt.power_rails_fail = si.power_rails_fail;
    pkt.diff_pairs_pass = si.diff_pairs_pass;
    pkt.diff_pairs_total = @intCast(si.diff_pairs.length());

    if (erc_json.len > 0) {
        pkt.erc_errors = countSubstr(erc_json, "\"severity\": \"error\"");
        const w = countSubstr(erc_json, "\"severity\": \"warning\"");
        const lw = countSubstr(erc_json, "\"type\": \"lib_symbol_issues\"");
        pkt.erc_func_warnings = if (w > lw) w - lw else 0;
    }
    if (drc_json.len > 0) {
        pkt.drc_errors = countSubstr(drc_json, "\"severity\": \"error\"");
        pkt.drc_unconnected = countSubstr(drc_json, "\"type\": \"unconnected_items\"");
    }

    let penalty: u32 = 0;

    if (pkt.erc_errors > 0) {
        penalty += 40;
        pkt.pushAction(ActionSeverity.Critical, "ERC_ERROR", "board.kicad_sch", "Fix schematic ERC errors (pin conflicts or floating power pins) before PCB release.")?;
    }
    if (pkt.erc_func_warnings > 0) {
        penalty += 8;
        pkt.pushAction(ActionSeverity.Advisory, "ERC_FUNC_WARN", "board.kicad_sch", "Eliminate functional ERC warnings (overlapping labels or isolated pins).")?;
    }
    if (pkt.drc_errors > 0) {
        penalty += 45;
        pkt.pushAction(ActionSeverity.Critical, "DRC_ERROR", "board.kicad_pcb", "Resolve PCB clearance/courtyard/hole DRC violations before fab export.")?;
    }
    if (pkt.drc_unconnected > 0) {
        penalty += 45;
        pkt.pushAction(ActionSeverity.Critical, "UNCONNECTED_NET", "board.kicad_pcb", "Complete all remaining ratsnest connections (must be 0 unconnected).")?;
    }
    if (pkt.filled_zones == 0) {
        penalty += 12;
        pkt.pushAction(ActionSeverity.Advisory, "ZONE_UNFILLED", "In1.Cu", "Run kicad-cli pcb drc --refill-zones --save-board to fill solid GND reference plane.")?;
    }

    let pi: usize = 0;
    while (pi < si.power_rails.length()) : (pi += 1) {
        const pr = si.power_rails.get(pi) ?? continue;
        if (!pr.pass) {
            penalty += 15;
            let buf: [160]u8 = undefined;
            const detail = std.fmt.bufPrint(
                &buf,
                "Widen trunk copper from {d:.2}mm to >= {d:.2}mm per IPC-2152 thermal limit.",
                .{ pr.actual_max_width_mm, pr.required_width_mm },
            ) catch "Widen power rail trace width.";
            pkt.pushAction(ActionSeverity.Critical, "IPC2152_WIDTH", si.netNameAt(pr.net_idx), detail)?;
        }
    }

    let di: usize = 0;
    while (di < si.diff_pairs.length()) : (di += 1) {
        const dp = si.diff_pairs.get(di) ?? continue;
        if (!dp.within_spec) {
            penalty += 2;
            const shorter = if (dp.pos_length_mm < dp.neg_length_mm) si.netNameAt(dp.pos_net_idx) else si.netNameAt(dp.neg_net_idx);
            let pair_buf: [96]u8 = undefined;
            const pair_name = std.fmt.bufPrint(&pair_buf, "{s}/{s}", .{ si.netNameAt(dp.pos_net_idx), si.netNameAt(dp.neg_net_idx) }) catch "DIFF_PAIR";
            let det_buf: [192]u8 = undefined;
            const det = std.fmt.bufPrint(
                &det_buf,
                "{s} skew {d:.2}mm ({d:.1}ps > {d:.2}mm limit, via_delta={d}): meander-tune {s} by +{d:.2}mm.",
                .{ diffProtocolName(dp.protocol), dp.skew_mm, dp.skew_ps, dp.limit_mm, dp.via_delta, shorter, dp.skew_mm },
            ) catch "Length-match shorter differential leg.";
            pkt.pushAction(ActionSeverity.Advisory, "DIFF_SKEW_TUNE", pair_name, det)?;
        }
    }

    pkt.score = if (penalty >= 100) 0 else 100 - penalty;
    if (pkt.erc_errors > 0 || pkt.drc_errors > 0 || pkt.drc_unconnected > 0 || pkt.power_rails_fail > 0) {
        pkt.grade = SignoffGrade.BlockedByDrcErc;
    } else if (pkt.diff_pairs_pass < pkt.diff_pairs_total || pkt.filled_zones == 0) {
        pkt.grade = SignoffGrade.NeedsSiTuning;
    } else {
        pkt.grade = SignoffGrade.ProductionReady;
    }

    return pkt;
}
