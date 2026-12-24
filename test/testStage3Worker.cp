// test/testStage3Worker.cp
// Stage 3 Comprehensive Unit Tests:
// 1. Isolated OS Worker Pool IPC binary framing (CRC32 integrity) + lifecycle (recycle/crash/timeout/0MB idle)
// 2. Headless ERC/DRC diagnostics JSON + Automated Self-Healing loop (broken layout -> ERC=0, DRC=0)
// 3. Specctra .dsn export + Manhattan/Via autorouter + RS-274X Gerber & Excellon Drill bundle
// All tests run under DebugAllocator (0 bytes leaked).

import std from "std";
import { test, expect_eq } from "cap:test";
import {
    WorkerPool,
    WorkerPoolConfig,
    WorkerOp,
    WorkerPoolError,
    encodeFrame,
    decodeFrame,
} from "../src/worker/pool.cp";
import { parseCircuitDsl } from "../src/dsl/circuit.cp";
import {
    runErcCheck,
    runDrcCheck,
    selfHealToZero,
    exportGerberBundle,
} from "../src/kicad/runner.cp";
import {
    exportSpecctraDsn,
    routeDesignManhattan,
} from "../src/kicad/router.cp";

fn contains(hay: []const u8, needle: []const u8): bool {
    if (needle.len == 0) return true;
    if (needle.len > hay.len) return false;
    let i: usize = 0;
    const lim = hay.len - needle.len + 1;
    while (i < lim) : (i += 1) {
        if (std.mem.eql(u8, hay[i .. i + needle.len], needle)) return true;
    }
    return false;
}

fn expectChecksumMismatch(alloc: std.mem.Allocator, raw: []const u8): bool {
    let f = decodeFrame(alloc, raw) catch (e) {
        return e == WorkerPoolError.ChecksumMismatch;
    };
    f.~init();
    return false;
}

fn expectPoolExhausted(pool: *WorkerPool, now_ms: u64): bool {
    const _w = pool.acquire(now_ms) catch (e) {
        return e == WorkerPoolError.PoolExhausted;
    };
    * = _w;
    return false;
}

fn testWorkerPoolLifecycle(alloc: std.mem.Allocator): void! {
    // 1. IPC frame encode/decode + CRC32 tamper detection
    let wire = encodeFrame(alloc, WorkerOp.DrcCheck, 0x01, "{\"board\":\"esp32-s3-voice-box\"}")?;
    defer wire.~init();
    let decoded = decodeFrame(alloc, wire.asSlice())?;
    defer decoded.~init();
    expect_eq(decoded.op == WorkerOp.DrcCheck, true);
    expect_eq(decoded.flags, 1);
    expect_eq(contains(decoded.payload.asSlice(), "esp32-s3-voice-box"), true);

    // Flip 1 byte in payload -> CRC32 must reject
    let tampered = wire.asMutSlice();
    tampered[tampered.len - 2] ^= 0xFF;
    expect_eq(expectChecksumMismatch(alloc, wire.asSlice()), true);

    // 2. Worker Pool concurrency cap, max_jobs recycle, crash respawn, timeout kill & 0 MB idle
    let pool = WorkerPool.init(alloc, WorkerPoolConfig{
        max_workers: 2,
        max_jobs_per_worker: 2,
        idle_timeout_ms: 5000,
        job_timeout_ms: 1000,
    })?;
    defer pool.~init();

    const w0 = pool.acquire(100)?;
    const w1 = pool.acquire(100)?;
    expect_eq(expectPoolExhausted(&pool, 100), true);
    expect_eq(pool.metrics().busy_workers, 2);
    expect_eq(pool.metrics().estimated_rss_mb > 0, true);

    // Complete 2 jobs on w0 -> triggers automatic process recycle
    pool.release(w0, 200);
    const w0_again = pool.acquire(250)?;
    expect_eq(w0_again, w0);
    pool.release(w0_again, 300);
    expect_eq(pool.metrics().total_recycles, 1);

    // Simulate runaway timeout on w1 -> swept & SIGKILLed
    pool.sweep(1500);
    expect_eq(pool.metrics().total_timeouts_killed, 1);

    // Simulate crash & respawn
    const w_new = pool.acquire(2000)?;
    pool.reportCrash(w_new, 2100);
    expect_eq(pool.metrics().total_crash_restarts, 1);

    // Idle sweep returns 100% memory to OS (0 MB idle RSS)
    const w_idle = pool.acquire(2200)?;
    pool.release(w_idle, 2300);
    pool.sweep(10000);
    expect_eq(pool.metrics().active_workers, 0);
    expect_eq(pool.metrics().estimated_rss_mb, 0);
}

fn testSelfHealAndManufacturing(alloc: std.mem.Allocator): void! {
    const dsl =
        "board \"esp32-s3-voice-box\" 68 54 4\n" ++
        "use @eda/esp32-s3-core at 34 14\n" ++
        "use @eda/typec-lipo-charger at 34 50\n" ++
        "use @eda/es8311-audio at 16 30\n" ++
        "use @eda/inmp441-mic at 12 18\n" ++
        "use @eda/max98357-amp at 54 32\n";

    let design = parseCircuitDsl(alloc, dsl)?;
    defer design.~init();

    // Deliberately inject 2 DRC faults: out-of-bounds component + colliding pair
    if (c1 := design.components.atMut(1)) {
        c1.x_mm = 0.2;
        c1.y_mm = 0.2;
    }
    if (c2 := design.components.atMut(2)) {
        if (c3 := design.components.atMut(3)) {
            c3.x_mm = c2.x_mm + 0.3;
            c3.y_mm = c2.y_mm + 0.3;
        }
    }

    let initial_drc = runDrcCheck(alloc, &design)?;
    defer initial_drc.~init();
    expect_eq(initial_drc.error_count >= 2, true);
    let diag_json = initial_drc.toJson(alloc)?;
    defer diag_json.~init();
    expect_eq(contains(diag_json.asSlice(), "DRC002"), true);
    expect_eq(contains(diag_json.asSlice(), "DRC003"), true);

    // Run automated self-healing loop -> converges to ERC=0, DRC=0
    const heal = selfHealToZero(alloc, &design, 8)?;
    expect_eq(heal.initial_drc_errors >= 2, true);
    expect_eq(heal.final_erc_errors, 0);
    expect_eq(heal.final_drc_errors, 0);
    expect_eq(heal.fixes_applied >= 2, true);

    // Double check ERC & DRC are strictly 0
    let final_erc = runErcCheck(alloc, &design)?;
    defer final_erc.~init();
    let final_drc = runDrcCheck(alloc, &design)?;
    defer final_drc.~init();
    expect_eq(final_erc.error_count, 0);
    expect_eq(final_drc.error_count, 0);

    // Export Specctra .dsn & run Manhattan autorouter
    let dsn = exportSpecctraDsn(alloc, &design)?;
    defer dsn.~init();
    expect_eq(contains(dsn.asSlice(), "(pcb \"esp32-s3-voice-box.dsn\""), true);
    expect_eq(contains(dsn.asSlice(), "(layer In1.Cu"), true);

    let route = routeDesignManhattan(alloc, &design)?;
    defer route.~init();
    expect_eq(route.completion_pct, 100);
    expect_eq(route.total_nets_routed >= 5, true);
    expect_eq(route.segments.length() >= 10, true);
    let tracks_sexp = route.emitKicadTracksSexp(alloc)?;
    defer tracks_sexp.~init();
    expect_eq(contains(tracks_sexp.asSlice(), "(segment (start"), true);
    expect_eq(contains(tracks_sexp.asSlice(), "(via (at"), true);

    // Export RS-274X Gerber + Excellon Drill bundle
    let gerbers = exportGerberBundle(alloc, &design)?;
    defer gerbers.~init();
    expect_eq(contains(gerbers.edge_cuts_gbr.asSlice(), "FileFunction,Profile"), true);
    expect_eq(contains(gerbers.f_cu_gbr.asSlice(), "FileFunction,Copper,L1,Top"), true);
    expect_eq(contains(gerbers.b_cu_gbr.asSlice(), "FileFunction,Copper,L4,Bot"), true);
    expect_eq(contains(gerbers.drill_xln.asSlice(), "T1C3.200"), true);
}

fn main() {
    test("1. Isolated OS Worker Pool IPC CRC32 & supervisor lifecycle (0 leaks)", () => {
        let gpa = std.heap.DebugAllocator(.{}){};
        const alloc = gpa.allocator();
        testWorkerPoolLifecycle(alloc) catch @panic("testWorkerPoolLifecycle failed");
        expect_eq(gpa.deinit() == .ok, true);
    });

    test("2. ERC/DRC JSON diagnostics, self-healing to 0 errors, routing & RS-274X Gerbers (0 leaks)", () => {
        let gpa = std.heap.DebugAllocator(.{}){};
        const alloc = gpa.allocator();
        testSelfHealAndManufacturing(alloc) catch @panic("testSelfHealAndManufacturing failed");
        expect_eq(gpa.deinit() == .ok, true);
    });
}
