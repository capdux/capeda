// src/cad3d/scultaWorker.cp
// Isolated OS Subprocess Bridge to the pure-Rust Sculta 3D Engine (`bin/sculta`).
// Evaluates parametric Sculta-Pipe scripts in an isolated GPL-3.0 worker process and
// produces watertight `.step`, `.3mf`, `.glb` and multi-angle headless `.png` inspection renders.
// 100% Strict-RAII compliant (zero raw manual heap allocations).

import std from "std";
import { OwnedBytes } from "cap:col";
import { exists, mkdir, writeFileSync } from "cap:fs";

pub err ScultaWorkerError {
    OutOfMemory,
    BinaryNotFound,
    ProcessFailed,
    IoError,
    OutputMissing,
}

pub struct ScultaExportPaths {
    pub script_path: []const u8,
    pub glb_path: []const u8,
    pub step_path: []const u8,
    pub threemf_path: []const u8,
    pub png_path: []const u8,
}

pub struct ScultaRunResult {
    pub exit_code: i32,
    pub stdout_text: OwnedBytes,
    pub glb_exists: bool,
    pub step_exists: bool,
    pub threemf_exists: bool,
    pub png_exists: bool,

    ~init() {
        _.stdout_text.~init();
    }
}

fn ensureParentDir(path: []const u8) {
    let i: usize = 1;
    while (i < path.len) : (i += 1) {
        if (path[i] == '/') {
            const sub = path[0..i];
            if (!exists(sub)) {
                mkdir(sub);
            }
        }
    }
}

/// Resolves the isolated Sculta binary path (`bin/sculta` or `_ref/sculta/target/release/sculta`).
pub fn resolveScultaBinary(): string? {
    if (exists("bin/sculta")) return "bin/sculta";
    if (exists("_ref/sculta/target/release/sculta")) return "_ref/sculta/target/release/sculta";
    return null;
}

/// Runs the isolated Sculta OS worker binary via `std.process.Child.run` (zero in-process GPL linking).
pub fn runScultaEval(
    alloc: std.mem.Allocator,
    script_content: []const u8,
    paths: ScultaExportPaths,
): ScultaRunResult!ScultaWorkerError {
    const bin = resolveScultaBinary() ?? return ScultaWorkerError.BinaryNotFound;

    ensureParentDir(paths.script_path);
    ensureParentDir(paths.glb_path);
    ensureParentDir(paths.step_path);
    ensureParentDir(paths.threemf_path);
    ensureParentDir(paths.png_path);

    writeFileSync(paths.script_path, script_content);

    // 1. Evaluate & verify strict watertightness, export GLB + 4-view PNG inspection render
    let out_buf = OwnedBytes.init(alloc);
    let r1 = runScultaCmd3(alloc, bin, paths.glb_path, paths.png_path, paths.script_path)?;
    defer r1.~init();
    out_buf.appendSlice(r1.asSlice()) catch return ScultaWorkerError.OutOfMemory;

    // 2. Export analytic B-Rep STEP (.step) for CNC/injection molding
    let r2 = runScultaCmd2(alloc, bin, paths.step_path, paths.script_path)?;
    defer r2.~init();

    // 3. Export 3MF (.3mf) for 3D printing
    let r3 = runScultaCmd2(alloc, bin, paths.threemf_path, paths.script_path)?;
    defer r3.~init();

    const glb_ok = exists(paths.glb_path);
    const step_ok = exists(paths.step_path);
    const mf_ok = exists(paths.threemf_path);
    const png_ok = exists(paths.png_path);
    if (!glb_ok || !step_ok || !mf_ok || !png_ok) {
        return ScultaWorkerError.OutputMissing;
    }

    return ScultaRunResult{
        exit_code: 0,
        stdout_text: out_buf,
        glb_exists: glb_ok,
        step_exists: step_ok,
        threemf_exists: mf_ok,
        png_exists: png_ok,
    };
}

fn runScultaCmd3(alloc: std.mem.Allocator, bin: []const u8, out_path: []const u8, png_path: []const u8, script_path: []const u8): OwnedBytes!ScultaWorkerError {
    let cmd = OwnedBytes.init(alloc);
    defer cmd.~init();
    cmd.appendFmt("'{s}' eval --strict --scene --aa --unit mm --out '{s}' --render '{s}' '{s}' 2>&1", .{ bin, out_path, png_path, script_path }) catch return ScultaWorkerError.OutOfMemory;
    cmd.appendByte(0) catch return ScultaWorkerError.OutOfMemory;

    let captured = OwnedBytes.init(alloc);
    const rc = execCaptureInto(&captured, cmd.asSlice())?;
    if (rc != 0) return ScultaWorkerError.ProcessFailed;
    return captured;
}

fn runScultaCmd2(alloc: std.mem.Allocator, bin: []const u8, out_path: []const u8, script_path: []const u8): OwnedBytes!ScultaWorkerError {
    let cmd = OwnedBytes.init(alloc);
    defer cmd.~init();
    cmd.appendFmt("'{s}' eval --strict --scene --unit mm --out '{s}' '{s}' 2>&1", .{ bin, out_path, script_path }) catch return ScultaWorkerError.OutOfMemory;
    cmd.appendByte(0) catch return ScultaWorkerError.OutOfMemory;

    let captured = OwnedBytes.init(alloc);
    const rc = execCaptureInto(&captured, cmd.asSlice())?;
    if (rc != 0) return ScultaWorkerError.ProcessFailed;
    return captured;
}

@c extern fn popen(command: [*:0]const u8, mode: [*:0]const u8): *!?;
@c extern fn fread(ptr: *!, size: usize, nmemb: usize, stream: *!): usize;
@c extern fn pclose(stream: *!): i32;

fn execCaptureInto(out: *OwnedBytes, cmd_z: []const u8): i32!ScultaWorkerError {
    let pipe_opt: *!? = null;
    unsafe {
        const c_cmd: [*:0]const u8 = @ptrCast(cmd_z.ptr);
        pipe_opt = popen(c_cmd, "r");
    }
    const pipe = pipe_opt ?? return ScultaWorkerError.ProcessFailed;

    let buf: [4096]u8 = undefined;
    while (true) {
        let n: usize = 0;
        unsafe {
            n = fread(@ptrCast(&buf), 1, buf.len, pipe);
        }
        if (n == 0) break;
        out.appendSlice(buf[0..n]) catch return ScultaWorkerError.OutOfMemory;
    }

    let status: i32 = 0;
    unsafe {
        status = pclose(pipe);
    }
    return status;
}
