// src/kicad/realKicad.cp
// Isolated OS Subprocess Bridge to the real trimmed headless KiCad 11.0.0 binary
// (`bin/kicad-headless/kicad-cli`).
// Runs authoritative industrial KiCad ERC, PCB DRC, Gerber export & Excellon Drill export
// and parses real JSON violation/unconnected counts.
// 100% Strict-RAII compliant (zero raw manual heap allocations).

import std from "std";
import { OwnedBytes } from "cap:col";
import { exists, mkdir } from "cap:fs";
import { readFileOwned } from "./partStore.cp";

pub err RealKicadError {
    OutOfMemory,
    BinaryNotFound,
    ProcessFailed,
    IoError,
}

pub struct RealKicadCheckResult {
    pub error_count: u32,
    pub warning_count: u32,
    /// Functional schematic/PCB warnings excluding headless missing-global-symbol-table `lib_symbol_issues`.
    pub functional_warning_count: u32,
    pub unconnected_count: u32,
    pub report_json: OwnedBytes,

    ~init() {
        _.report_json.~init();
    }
}

pub fn resolveHeadlessKicadCli(): string? {
    if (exists("bin/kicad-headless/kicad-cli")) return "bin/kicad-headless/kicad-cli";
    return null;
}

@c extern fn popen(command: [*:0]const u8, mode: [*:0]const u8): *!?;
@c extern fn fread(ptr: *!, size: usize, nmemb: usize, stream: *!): usize;
@c extern fn pclose(stream: *!): i32;

fn execShellCapture(alloc: std.mem.Allocator, cmd_z: []const u8): OwnedBytes!RealKicadError {
    let pipe_opt: *!? = null;
    unsafe {
        const c_cmd: [*:0]const u8 = @ptrCast(cmd_z.ptr);
        pipe_opt = popen(c_cmd, "r");
    }
    const pipe = pipe_opt ?? return RealKicadError.ProcessFailed;

    let out = OwnedBytes.init(alloc);
    let buf: [4096]u8 = undefined;
    while (true) {
        let n: usize = 0;
        unsafe {
            n = fread(@ptrCast(&buf), 1, buf.len, pipe);
        }
        if (n == 0) break;
        out.appendSlice(buf[0..n]) catch return RealKicadError.OutOfMemory;
    }
    unsafe {
        * = pclose(pipe);
    }
    return out;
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

fn ensureParentDir(path: []const u8) {
    let i: usize = 1;
    while (i < path.len) : (i += 1) {
        if (path[i] == '/') {
            const sub = path[0..i];
            if (!exists(sub)) mkdir(sub);
        }
    }
}

/// Runs real `kicad-cli sch erc --format json` and parses authoritative error/warning counts.
pub fn runRealKicadErc(alloc: std.mem.Allocator, sch_path: []const u8, out_json_path: []const u8): RealKicadCheckResult!RealKicadError {
    const cli = resolveHeadlessKicadCli() ?? return RealKicadError.BinaryNotFound;
    ensureParentDir(out_json_path);

    let cmd = OwnedBytes.init(alloc);
    defer cmd.~init();
    cmd.appendFmt("LD_LIBRARY_PATH='bin/kicad-headless' '{s}' sch erc --format json -o '{s}' '{s}' 2>&1", .{ cli, out_json_path, sch_path }) catch return RealKicadError.OutOfMemory;
    cmd.appendByte(0) catch return RealKicadError.OutOfMemory;

    let log = execShellCapture(alloc, cmd.asSlice())?;
    defer log.~init();

    let json = readFileOwned(alloc, out_json_path) catch return RealKicadError.IoError;
    const errs = countSubstr(json.asSlice(), "\"severity\": \"error\"");
    const warns = countSubstr(json.asSlice(), "\"severity\": \"warning\"");
    const lib_warns = countSubstr(json.asSlice(), "\"type\": \"lib_symbol_issues\"");
    const func_warns = if (warns > lib_warns) warns - lib_warns else 0;
    return RealKicadCheckResult{
        error_count: errs,
        warning_count: warns,
        functional_warning_count: func_warns,
        unconnected_count: 0,
        report_json: json,
    };
}

/// Runs real `kicad-cli pcb drc --format json` and parses authoritative error/warning/unconnected counts.
pub fn runRealKicadDrc(alloc: std.mem.Allocator, pcb_path: []const u8, out_json_path: []const u8): RealKicadCheckResult!RealKicadError {
    const cli = resolveHeadlessKicadCli() ?? return RealKicadError.BinaryNotFound;
    ensureParentDir(out_json_path);

    let cmd = OwnedBytes.init(alloc);
    defer cmd.~init();
    cmd.appendFmt("LD_LIBRARY_PATH='bin/kicad-headless' '{s}' pcb drc --format json --refill-zones --save-board -o '{s}' '{s}' 2>&1", .{ cli, out_json_path, pcb_path }) catch return RealKicadError.OutOfMemory;
    cmd.appendByte(0) catch return RealKicadError.OutOfMemory;

    let log = execShellCapture(alloc, cmd.asSlice())?;
    defer log.~init();

    let json = readFileOwned(alloc, out_json_path) catch return RealKicadError.IoError;
    const errs = countSubstr(json.asSlice(), "\"severity\": \"error\"");
    const warns = countSubstr(json.asSlice(), "\"severity\": \"warning\"");
    // Count entries inside `"unconnected_items": [...]` by checking for `"type": "unconnected_items"`
    const unconn = countSubstr(json.asSlice(), "\"type\": \"unconnected_items\"");
    return RealKicadCheckResult{
        error_count: errs,
        warning_count: warns,
        functional_warning_count: warns,
        unconnected_count: unconn,
        report_json: json,
    };
}

/// Runs real `kicad-cli pcb export gerbers` and `pcb export drill`.
pub fn runRealKicadExportManufacturing(alloc: std.mem.Allocator, pcb_path: []const u8, out_dir: []const u8): void!RealKicadError {
    const cli = resolveHeadlessKicadCli() ?? return RealKicadError.BinaryNotFound;
    if (!exists(out_dir)) {
        ensureParentDir(out_dir);
        mkdir(out_dir);
    }

    let cmd = OwnedBytes.init(alloc);
    defer cmd.~init();
    cmd.appendFmt(
        "LD_LIBRARY_PATH='bin/kicad-headless' '{s}' pcb export gerbers --check-zones -o '{s}' '{s}' 2>&1 && LD_LIBRARY_PATH='bin/kicad-headless' '{s}' pcb export drill -o '{s}' '{s}' 2>&1",
        .{ cli, out_dir, pcb_path, cli, out_dir, pcb_path },
    ) catch return RealKicadError.OutOfMemory;
    cmd.appendByte(0) catch return RealKicadError.OutOfMemory;

    let log = execShellCapture(alloc, cmd.asSlice())?;
    defer log.~init();
}
