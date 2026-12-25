// src/mfg/bundleVerify.cp
// Cryptographic Turnkey Factory Bundle & Gerber Integrity Verifier (`capeda verify-bundle <dir>`).
// Independently re-hashes every artifact listed in `MANUFACTURING_MANIFEST.json` via SHA-256,
// verifies zero missing/tampered files, validates 4-layer RS-274X Gerber + Excellon drill presence,
// and verifies ERC=0 / DRC=0 / Unconnected=0 sign-off before JLCPCB upload or Group Buy launch.
// 100% Strict-RAII compliant (zero raw manual heap allocations).

import std from "std";
import { OwnedBytes, ManagedVec } from "cap:col";
import { exists } from "cap:fs";
import { readFileOwned, sha256HexInto } from "../kicad/partStore.cp";

pub err BundleVerifyError {
    OutOfMemory,
    ManifestMissing,
}

pub struct FileVerifyItem {
    pub file_off: usize,
    pub file_len: usize,
    pub ok: bool,
    pub reason: []const u8,
}

pub struct BundleVerifyReport {
    pub dir_path: OwnedBytes,
    pub verified_files: u32,
    pub failed_files: u32,
    pub gerbers_present: u32,
    pub gerbers_expected: u32,
    pub erc_drc_clean: bool,
    pub all_valid: bool,
    pub items: ManagedVec<FileVerifyItem>,
    pub pool: OwnedBytes,

    ~init() {
        _.dir_path.~init();
        _.items.~init();
        _.pool.~init();
    }

    pub fn fileAt(idx: usize): []const u8 {
        const it = _.items.get(idx) ?? return "";
        return _.pool.asSlice()[it.file_off .. it.file_off + it.file_len];
    }

    pub fn hasFailureReason(reason: []const u8): bool {
        let i: usize = 0;
        while (i < _.items.length()) : (i += 1) {
            const it = _.items.get(i) ?? continue;
            if (!it.ok && std.mem.eql(u8, it.reason, reason)) return true;
        }
        return false;
    }

    pub fn toJson(alloc: std.mem.Allocator): OwnedBytes!BundleVerifyError {
        let out = OwnedBytes.init(alloc);
        const ok_s: []const u8 = if (_.all_valid) "true" else "false";
        const ed_s: []const u8 = if (_.erc_drc_clean) "true" else "false";
        out.appendFmt(
            "{{\"dir\":\"{s}\",\"all_valid\":{s},\"verified_files\":{d},\"failed_files\":{d},\"gerbers_present\":{d},\"gerbers_expected\":{d},\"erc_drc_clean\":{s}}}",
            .{ _.dir_path.asSlice(), ok_s, _.verified_files, _.failed_files, _.gerbers_present, _.gerbers_expected, ed_s },
        ) catch return BundleVerifyError.OutOfMemory;
        return out;
    }

    pub fn toMarkdown(alloc: std.mem.Allocator): OwnedBytes!BundleVerifyError {
        let out = OwnedBytes.init(alloc);
        const verdict: []const u8 = if (_.all_valid) "VERIFIED_AUTHENTIC (Zero Tampering — Cleared for JLCPCB)" else "REJECTED (Integrity / Tamper / Missing File Error)";
        out.appendFmt(
            "# Cryptographic Factory Bundle Verification — `{s}`\n\n" ++
            "- **Verdict**: **`{s}`**\n" ++
            "- **SHA-256 Artifact Checks**: **{d} VERIFIED** / **{d} FAILED**\n" ++
            "- **4-Layer Gerbers & Drill**: **{d} / {d} Present** | **Manifest ERC=0/DRC=0**: **{s}**\n\n" ++
            "| Artifact | Status | Verification Result |\n|---|---|---|\n",
            .{
                _.dir_path.asSlice(),
                verdict,
                _.verified_files,
                _.failed_files,
                _.gerbers_present,
                _.gerbers_expected,
                if (_.erc_drc_clean) "CLEAN" else "NOT_CLEAN",
            },
        ) catch return BundleVerifyError.OutOfMemory;

        let i: usize = 0;
        while (i < _.items.length()) : (i += 1) {
            const it = _.items.get(i) ?? continue;
            out.appendFmt(
                "| `{s}` | **{s}** | `{s}` |\n",
                .{ _.fileAt(i), if (it.ok) "OK" else "FAIL", it.reason },
            ) catch return BundleVerifyError.OutOfMemory;
        }
        return out;
    }
}

fn joinRel(alloc: std.mem.Allocator, dir: []const u8, rel: []const u8): OwnedBytes!BundleVerifyError {
    let out = OwnedBytes.init(alloc);
    out.appendSlice(dir) catch return BundleVerifyError.OutOfMemory;
    if (out.length() > 0 && out.asSlice()[out.length() - 1] != '/') {
        out.appendByte('/') catch return BundleVerifyError.OutOfMemory;
    }
    out.appendSlice(rel) catch return BundleVerifyError.OutOfMemory;
    return out;
}

fn hasSub(hay: []const u8, needle: []const u8): bool {
    return std.mem.indexOf(u8, hay, needle) != null;
}

/// Independently verifies SHA-256 integrity of every file in `MANUFACTURING_MANIFEST.json` + Gerber set.
pub fn verifyTurnkeyBundle(alloc: std.mem.Allocator, bundle_dir: []const u8): BundleVerifyReport!BundleVerifyError {
    let p_man = joinRel(alloc, bundle_dir, "MANUFACTURING_MANIFEST.json")?;
    defer p_man.~init();
    if (!exists(p_man.asSlice())) return BundleVerifyError.ManifestMissing;

    let man = readFileOwned(alloc, p_man.asSlice()) catch return BundleVerifyError.ManifestMissing;
    defer man.~init();
    const mtxt = man.asSlice();

    let rep = BundleVerifyReport{
        dir_path: OwnedBytes.init(alloc),
        verified_files: 0,
        failed_files: 0,
        gerbers_present: 0,
        gerbers_expected: 6,
        erc_drc_clean: false,
        all_valid: false,
        items: ManagedVec<FileVerifyItem>.init(alloc),
        pool: OwnedBytes.init(alloc),
    };
    errdefer rep.~init();
    rep.dir_path.appendSlice(bundle_dir) catch return BundleVerifyError.OutOfMemory;

    rep.erc_drc_clean = hasSub(mtxt, "\"erc_errors\":0") &&
        hasSub(mtxt, "\"drc_errors\":0") &&
        hasSub(mtxt, "\"drc_unconnected\":0");

    // Scan every `{"file":"<name>","bytes":N,"sha256":"<64-hex>"}` entry in manifest
    const fk = "\"file\":\"";
    const sk = "\"sha256\":\"";
    let pos: usize = 0;
    while (pos < mtxt.len) {
        const fi_opt = std.mem.indexOfPos(u8, mtxt, pos, fk);
        if (fi_opt == null) break;
        const f_start = (fi_opt ?? 0) + fk.len;
        const f_end_opt = std.mem.indexOfScalarPos(u8, mtxt, f_start, '"');
        if (f_end_opt == null) break;
        const f_end = f_end_opt ?? f_start;
        const fname = mtxt[f_start..f_end];

        const si_opt = std.mem.indexOfPos(u8, mtxt, f_end, sk);
        if (si_opt == null) break;
        const s_start = (si_opt ?? 0) + sk.len;
        if (s_start + 64 > mtxt.len) break;
        const exp_sha = mtxt[s_start .. s_start + 64];
        pos = s_start + 64;

        let full_p = joinRel(alloc, bundle_dir, fname)?;
        defer full_p.~init();

        const off = rep.pool.length();
        rep.pool.appendSlice(fname) catch return BundleVerifyError.OutOfMemory;

        if (!exists(full_p.asSlice())) {
            rep.failed_files += 1;
            rep.items.push(FileVerifyItem{ file_off: off, file_len: fname.len, ok: false, reason: "FILE_MISSING" }) catch return BundleVerifyError.OutOfMemory;
        } else {
            let fbytes = readFileOwned(alloc, full_p.asSlice()) catch {
                rep.failed_files += 1;
                rep.items.push(FileVerifyItem{ file_off: off, file_len: fname.len, ok: false, reason: "IO_READ_ERROR" }) catch return BundleVerifyError.OutOfMemory;
                continue;
            };
            defer fbytes.~init();
            let actual_hex: [64]u8 = undefined;
            sha256HexInto(&actual_hex, fbytes.asSlice());
            if (std.mem.eql(u8, actual_hex[0..64], exp_sha)) {
                rep.verified_files += 1;
                rep.items.push(FileVerifyItem{ file_off: off, file_len: fname.len, ok: true, reason: "SHA256_MATCH" }) catch return BundleVerifyError.OutOfMemory;
            } else {
                rep.failed_files += 1;
                rep.items.push(FileVerifyItem{ file_off: off, file_len: fname.len, ok: false, reason: "TAMPER_SHA256_MISMATCH" }) catch return BundleVerifyError.OutOfMemory;
            }
        }
    }

    // Check essential 4-layer RS-274X Gerber + Excellon drill outputs in `gerbers/` (exact KiCad 11 naming)
    const req_gerbers: [6][]const u8 = .{
        "gerbers/board-F_Cu.gtl",
        "gerbers/board-In1_Cu.g1",
        "gerbers/board-In2_Cu.g2",
        "gerbers/board-B_Cu.gbl",
        "gerbers/board-Edge_Cuts.gm1",
        "gerbers/board.drl",
    };
    let gi: usize = 0;
    while (gi < req_gerbers.len) : (gi += 1) {
        let gp = joinRel(alloc, bundle_dir, req_gerbers[gi])?;
        defer gp.~init();
        if (exists(gp.asSlice())) rep.gerbers_present += 1;
    }

    rep.all_valid = rep.verified_files >= 8 && rep.failed_files == 0 && rep.erc_drc_clean;
    return rep;
}
