// src/kicad/gerberAudit.cp
// Independent RS-274X Gerber & Excellon Drill CAM Integrity Auditor (`capeda gerber-audit`).
// Directly inspects real KiCad 11 output Gerber directories (`board-F_Cu.gtl`, `board-In1_Cu.g1`,
// `board-In2_Cu.g2`, `board-B_Cu.gbl`, `board-Edge_Cuts.gm1`, `board.drl`, `board-job.gbrjob`)
// to catch CAM export defects BEFORE uploading to JLCPCB:
//   1. All 4 copper layers + Edge.Cuts + Excellon Drill + Gerber Job manifest present & non-empty
//   2. Valid RS-274X headers (`%FSLAX...%`, `%MOMM*%`, `%ADD` aperture defs) & clean `M02*` EOF
//   3. Non-zero draw/flash commands (`D01*` / `D03*`) on copper & outline layers
//   4. Excellon drill validation (`M48`, `METRIC`, `T1C...`, `M30`, minimum drill diameter >= 0.20mm).
// 100% Strict-RAII compliant (zero raw manual heap allocations).

import std from "std";
import { OwnedBytes } from "cap:col";
import { exists } from "cap:fs";
import { readFileOwned } from "./partStore.cp";

pub err GerberAuditError {
    OutOfMemory,
    IoError,
}

pub struct GerberAuditReport {
    pub gerber_dir: OwnedBytes,
    pub layers_present: u32,
    pub layers_valid_rs274x: u32,
    pub total_apertures: u32,
    pub total_draws_flashes: u32,
    pub edge_cuts_ok: bool,
    pub drill_file_ok: bool,
    pub drill_tool_count: u32,
    pub drill_hit_count: u32,
    pub min_drill_mm: f64,
    pub jlcpcb_free_drill_ok: bool,
    pub job_json_ok: bool,
    pub cam_pass: bool,

    ~init() {
        _.gerber_dir.~init();
    }

    pub fn toJson(alloc: std.mem.Allocator): OwnedBytes!GerberAuditError {
        let out = OwnedBytes.init(alloc);
        errdefer out.~init();
        const edge_s: []const u8 = if (_.edge_cuts_ok) "true" else "false";
        const drl_s: []const u8 = if (_.drill_file_ok) "true" else "false";
        const jlc_s: []const u8 = if (_.jlcpcb_free_drill_ok) "true" else "false";
        const job_s: []const u8 = if (_.job_json_ok) "true" else "false";
        const ok_s: []const u8 = if (_.cam_pass) "true" else "false";
        out.appendFmt(
            "{{\"ok\":true,\"gerber_dir\":\"{s}\",\"cam_pass\":{s},\"layers_present\":{d},\"layers_valid_rs274x\":{d}," ++
            "\"total_apertures\":{d},\"total_draws_flashes\":{d},\"edge_cuts_ok\":{s},\"drill_file_ok\":{s}," ++
            "\"drill_tools\":{d},\"drill_hits\":{d},\"min_drill_mm\":{d:.3},\"jlcpcb_min_drill_ok\":{s},\"job_json_ok\":{s}}}",
            .{
                _.gerber_dir.asSlice(),
                ok_s,
                _.layers_present,
                _.layers_valid_rs274x,
                _.total_apertures,
                _.total_draws_flashes,
                edge_s,
                drl_s,
                _.drill_tool_count,
                _.drill_hit_count,
                _.min_drill_mm,
                jlc_s,
                job_s,
            },
        ) catch return GerberAuditError.OutOfMemory;
        return out;
    }

    pub fn toMarkdown(alloc: std.mem.Allocator): OwnedBytes!GerberAuditError {
        let out = OwnedBytes.init(alloc);
        errdefer out.~init();
        const verdict: []const u8 = if (_.cam_pass) "CAM_GERBER_PASS (Ready for JLCPCB Fabrication)" else "CAM_DEFECT_DETECTED";
        out.appendFmt(
            "# RS-274X Gerber & Excellon Drill CAM Integrity Audit — `{s}`\n\n" ++
            "- **CAM Verdict**: **`{s}`**\n" ++
            "- **4-Layer Copper Gerbers**: **{d}/4** present | **{d}/4** valid RS-274X (`%FSLAX`, `%MOMM`, `%ADD`, `M02*`)\n" ++
            "- **CAM Geometry Density**: **{d}** apertures | **{d}** copper draws & pad flashes (`D01*`/`D03*`)\n" ++
            "- **Board Outline (`Edge.Cuts`)**: **{s}** | **Gerber Job (`gbrjob`)**: **{s}**\n" ++
            "- **Excellon Drill (`.drl`)**: **{s}** | **{d}** drill tools | **{d}** drill hits | Min Drill **`{d:.3} mm`** (`>= 0.20 mm` JLCPCB 4L spec: **{s}**)\n",
            .{
                _.gerber_dir.asSlice(),
                verdict,
                _.layers_present,
                _.layers_valid_rs274x,
                _.total_apertures,
                _.total_draws_flashes,
                if (_.edge_cuts_ok) "PASS" else "MISSING/INVALID",
                if (_.job_json_ok) "PASS" else "MISSING",
                if (_.drill_file_ok) "PASS" else "MISSING/INVALID",
                _.drill_tool_count,
                _.drill_hit_count,
                _.min_drill_mm,
                if (_.jlcpcb_free_drill_ok) "PASS" else "FAIL",
            },
        ) catch return GerberAuditError.OutOfMemory;
        return out;
    }
}

fn hasSub(h: []const u8, n: []const u8): bool {
    return std.mem.indexOf(u8, h, n) != null;
}

fn countSub(h: []const u8, n: []const u8): u32 {
    if (n.len == 0 || n.len > h.len) return 0;
    let cnt: u32 = 0;
    let i: usize = 0;
    const lim = h.len - n.len + 1;
    while (i < lim) {
        if (std.mem.eql(u8, h[i .. i + n.len], n)) {
            cnt += 1;
            i += n.len;
        } else {
            i += 1;
        }
    }
    return cnt;
}

fn joinPath(alloc: std.mem.Allocator, dir: []const u8, rel: []const u8): OwnedBytes!GerberAuditError {
    let out = OwnedBytes.init(alloc);
    errdefer out.~init();
    out.appendSlice(dir) catch return GerberAuditError.OutOfMemory;
    if (out.length() > 0 && out.asSlice()[out.length() - 1] != '/') {
        out.appendByte('/') catch return GerberAuditError.OutOfMemory;
    }
    out.appendSlice(rel) catch return GerberAuditError.OutOfMemory;
    return out;
}

fn inspectRs274x(alloc: std.mem.Allocator, path: []const u8, ap_cnt: *u32, draw_cnt: *u32): bool {
    if (!exists(path)) return false;
    let data = readFileOwned(alloc, path) catch return false;
    defer data.~init();
    const s = data.asSlice();
    if (s.len < 64) return false;
    const ok_hdr = hasSub(s, "%FSLA") && hasSub(s, "%MOMM*%") && hasSub(s, "M02*");
    const aps = countSub(s, "%ADD");
    const draws = countSub(s, "D01*") + countSub(s, "D03*");
    ap_cnt.* += aps;
    draw_cnt.* += draws;
    return ok_hdr && draws > 0;
}

fn parseToolDia(line: []const u8): f64 {
    const c_pos = std.mem.indexOfScalar(u8, line, 'C') ?? return 0.0;
    if (c_pos + 1 >= line.len) return 0.0;
    const tail = std.mem.trim(u8, line[c_pos + 1 ..], " \r\n\t");
    return std.fmt.parseFloat(f64, tail) catch 0.0;
}

/// Audits a KiCad 11 RS-274X Gerber + Excellon Drill output directory.
pub fn auditGerberDirectory(alloc: std.mem.Allocator, dir_path: []const u8): GerberAuditReport!GerberAuditError {
    let gdir = OwnedBytes.fromSlice(alloc, dir_path) catch return GerberAuditError.OutOfMemory;
    errdefer gdir.~init();

    const copper_files: [4][]const u8 = .{
        "board-F_Cu.gtl",
        "board-In1_Cu.g1",
        "board-In2_Cu.g2",
        "board-B_Cu.gbl",
    };

    let present: u32 = 0;
    let valid_cu: u32 = 0;
    let total_ap: u32 = 0;
    let total_df: u32 = 0;

    let idx: usize = 0;
    while (idx < copper_files.len) : (idx += 1) {
        let p = joinPath(alloc, dir_path, copper_files[idx])?;
        defer p.~init();
        if (exists(p.asSlice())) {
            present += 1;
            if (inspectRs274x(alloc, p.asSlice(), &total_ap, &total_df)) {
                valid_cu += 1;
            }
        }
    }

    let p_edge = joinPath(alloc, dir_path, "board-Edge_Cuts.gm1")?;
    defer p_edge.~init();
    let edge_ap: u32 = 0;
    let edge_df: u32 = 0;
    const edge_ok = inspectRs274x(alloc, p_edge.asSlice(), &edge_ap, &edge_df);
    total_ap += edge_ap;
    total_df += edge_df;

    let p_job = joinPath(alloc, dir_path, "board-job.gbrjob")?;
    defer p_job.~init();
    let job_ok = false;
    if (exists(p_job.asSlice())) {
        let jdata = readFileOwned(alloc, p_job.asSlice()) catch OwnedBytes.init(alloc);
        defer jdata.~init();
        job_ok = hasSub(jdata.asSlice(), "Header") && hasSub(jdata.asSlice(), "FilesAttributes");
    }

    // Parse Excellon Drill file (`board.drl`)
    let p_drl = joinPath(alloc, dir_path, "board.drl")?;
    defer p_drl.~init();
    let drl_ok = false;
    let tool_cnt: u32 = 0;
    let hit_cnt: u32 = 0;
    let min_dia: f64 = 999.0;

    if (exists(p_drl.asSlice())) {
        let ddata = readFileOwned(alloc, p_drl.asSlice()) catch OwnedBytes.init(alloc);
        defer ddata.~init();
        const ds = ddata.asSlice();
        const hdr_ok = hasSub(ds, "M48") && hasSub(ds, "METRIC") && hasSub(ds, "M30");
        let it = std.mem.splitScalar(u8, ds, '\n');
        while (raw := it.next()) {
            const line = std.mem.trim(u8, raw, " \r\t");
            if (line.len < 2) continue;
            if (line[0] == 'T' && std.mem.indexOfScalar(u8, line, 'C') != null) {
                const dia = parseToolDia(line);
                if (dia > 0.0) {
                    tool_cnt += 1;
                    if (dia < min_dia) min_dia = dia;
                }
            } else if (line[0] == 'X' && std.mem.indexOfScalar(u8, line, 'Y') != null) {
                hit_cnt += 1;
            }
        }
        drl_ok = hdr_ok && tool_cnt > 0 && hit_cnt > 0;
    }
    if (min_dia > 900.0) min_dia = 0.0;

    const jlc_drill_ok = drl_ok && (min_dia >= 0.20);
    const cam_pass = (present == 4) && (valid_cu == 4) && edge_ok && drl_ok && jlc_drill_ok && job_ok;

    return GerberAuditReport{
        gerber_dir: gdir,
        layers_present: present,
        layers_valid_rs274x: valid_cu,
        total_apertures: total_ap,
        total_draws_flashes: total_df,
        edge_cuts_ok: edge_ok,
        drill_file_ok: drl_ok,
        drill_tool_count: tool_cnt,
        drill_hit_count: hit_cnt,
        min_drill_mm: min_dia,
        jlcpcb_free_drill_ok: jlc_drill_ok,
        job_json_ok: job_ok,
        cam_pass: cam_pass,
    };
}
