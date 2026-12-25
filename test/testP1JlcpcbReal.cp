// test/testP1JlcpcbReal.cp
// P1 Production Hardening Test:
//   - Verified real JLCPCB/LCSC SQLite catalog (`data/jlcpcb_basic_top5000.sqlite`) with ZERO synthetic placeholders
//   - Strict `isValidLcscId` validator
//   - JLCPCB SMT tape-and-reel CPL rotation calibration (`TP4056` +270, `USBLC6` +180, `ES8311` +270, `MAX98357A` +270)
//   - Strict-RAII 0-byte memory leak verification

import std from "std";
import { expect, test } from "cap:test";
import { Database } from "cap:sqlite";
import { exists } from "cap:fs";
import { isValidLcscId, readFileOwned } from "../src/kicad/partStore.cp";
import { parseCircuitDsl } from "../src/dsl/circuit.cp";
import { compileJlcpcbCplCsv, jlcpcbCplRotationOffset } from "../src/dsl/compiler.cp";

fn testRealJlcpcbCatalogAndCpl(alloc: std.mem.Allocator) {
    // 1. Validate LCSC validator logic
    expect(isValidLcscId("C2913202")).toBeTrue();
    expect(isValidLcscId("C1525")).toBeTrue();
    expect(isValidLcscId("C16581")).toBeTrue();
    expect(isValidLcscId("C100001")).toBeFalse(); // Synthetic placeholder rejected!
    expect(isValidLcscId("C105432")).toBeFalse(); // Synthetic placeholder rejected!
    expect(isValidLcscId("")).toBeFalse();
    expect(isValidLcscId("X12345")).toBeFalse();

    // 2. Verify real rebuilt SQLite catalog on disk has 100+ real LCSC parts & 0 synthetic placeholders
    const db_path = "data/jlcpcb_basic_top5000.sqlite";
    expect(exists(db_path)).toBeTrue();
    let db = Database.openDefault(db_path) catch @panic("open sqlite failed");
    defer db.~init();

    let stmt = db.prepare("SELECT lcsc_id, cpl_rot_offset_deg FROM parts WHERE lcsc_id != '';") catch @panic("prepare failed");
    defer stmt.~init();

    let real_count: u32 = 0;
    let calibrated_count: u32 = 0;
    while (stmt.step() catch @panic("step failed")) {
        const lcsc = stmt.columnText(0);
        const rot = stmt.columnDouble(1);
        expect(isValidLcscId(lcsc)).toBeTrue();
        real_count += 1;
        if (rot > 0.0) calibrated_count += 1;
    }
    expect(real_count >= 100).toBeTrue();
    expect(calibrated_count >= 12).toBeTrue();

    // 3. Verify CPL rotation calibration on ESP32-S3 Voice Box
    let src = readFileOwned(alloc, "oss/examples/esp32-s3-voice-box/voice_box.ceda") catch @panic("read ceda failed");
    defer src.~init();
    let design = parseCircuitDsl(alloc, src.asSlice()) catch @panic("parse ceda failed");
    defer design.~init();

    let cpl = compileJlcpcbCplCsv(alloc, &design) catch @panic("compile cpl failed");
    defer cpl.~init();
    const cpl_txt = cpl.asSlice();

    // Check specific JLCPCB reel rotation calibrations:
    // U1 (ESP32-S3-WROOM-1): 0 deg
    // U2 (TP4056 SOIC-8, C16581): 270 deg
    // D1 (USBLC6 SOT-23-6, C7519): 180 deg
    // U4 (ES8311 QFN-20, C2920990): 270 deg
    // U6 (MAX98357A TQFN-16, C2682619): 270 deg
    expect(std.mem.indexOf(u8, cpl_txt, "U1,34.00mm,14.00mm,Top,0\n") != null).toBeTrue();
    expect(std.mem.indexOf(u8, cpl_txt, "U2,22.00mm,42.00mm,Top,270\n") != null).toBeTrue();
    expect(std.mem.indexOf(u8, cpl_txt, "D1,34.00mm,42.50mm,Top,180\n") != null).toBeTrue();
    expect(std.mem.indexOf(u8, cpl_txt, "U4,16.00mm,30.00mm,Top,270\n") != null).toBeTrue();
    expect(std.mem.indexOf(u8, cpl_txt, "U6,54.00mm,32.00mm,Top,270\n") != null).toBeTrue();
    expect(jlcpcbCplRotationOffset("Diode_SMD:D_SOD-123", "C8598") == 180.0).toBeTrue();
}

pub fn main() {
    test("1. P1 Real JLCPCB/LCSC catalog (0 synthetic SKUs) & SMT CPL rotation calibration (0 leaks)", fn() {
        let gpa = std.heap.DebugAllocator(.{}){};
        const alloc = gpa.allocator();
        testRealJlcpcbCatalogAndCpl(alloc);
        expect(gpa.deinit() == .ok).toBeTrue();
    });
}
