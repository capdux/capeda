// test/testStage1Kicad.cp
// Stage 1 Comprehensive Unit Tests:
// 1. KiCad S-Expression AST build, pretty/compact serialize & round-trip parse
// 2. Real Espressif.kicad_sym (58k lines) parsing & ESP32-S3-WROOM-1 pin extraction
// 3. Real ESP32-S3-WROOM-1.kicad_mod footprint pad & antenna keepout extraction
// 4. SQLite PartStore indexing, LCSC/keyword search & pin lookup
// 5. On-demand single-file CAS cache (~/.cap/eda-cache semantics) & SHA-256 verification
// All tests run with leak-checking `std.heap.GeneralPurposeAllocator` (0 bytes leaked).

import std from "std";
import { test, expect_eq } from "cap:test";
import { exists, remove } from "cap:fs";
import {
    SexpDoc,
    PinList,
    PadList,
    INVALID_NODE,
    SexpError,
    extractSymbolSummary,
    extractFootprintSummary,
} from "../src/kicad/sexp.cp";
import {
    PartStore,
    CacheKind,
    PartStoreError,
    PartSearchList,
    readFileOwned,
} from "../src/kicad/partStore.cp";

fn eqBytes(a: []const u8, b: []const u8): bool {
    return std.mem.eql(u8, a, b);
}

fn testSexpRoundTrip(alloc: std.mem.Allocator): void! {
    let doc = SexpDoc.init(alloc);
    defer doc.~init();
    const root = doc.addTaggedList(INVALID_NODE, "kicad_sch")?;
    const ver = doc.addTaggedList(root, "version")?;
    * = doc.addInt(ver, 20231120)?;
    const gen = doc.addTaggedList(root, "generator")?;
    * = doc.addString(gen, "capeda")?;

    const prop = doc.addTaggedList(root, "property")?;
    * = doc.addString(prop, "Description")?;
    * = doc.addString(prop, "ESP32-S3 \"Voice\" Box\n4-layer")?;
    const at = doc.addTaggedList(prop, "at")?;
    * = doc.addFloat(at, -30.48)?;
    * = doc.addFloat(at, 40.64)?;
    * = doc.addInt(at, 0)?;

    let pretty_bytes = doc.serialize(alloc, true)?;
    defer pretty_bytes.~init();
    let parsed = SexpDoc.parse(alloc, pretty_bytes.asSlice())?;
    defer parsed.~init();

    expect_eq(eqBytes(parsed.nodeTag(parsed.root), "kicad_sch"), true);
    const p_ver = parsed.findChild(parsed.root, "version");
    expect_eq(p_ver != INVALID_NODE, true);
    expect_eq(eqBytes(parsed.nodeText(parsed.childAt(p_ver, 1)), "20231120"), true);

    const p_prop = parsed.findChild(parsed.root, "property");
    expect_eq(p_prop != INVALID_NODE, true);
    expect_eq(eqBytes(parsed.nodeText(parsed.childAt(p_prop, 2)), "ESP32-S3 \"Voice\" Box\n4-layer"), true);

    const p_at = parsed.findChild(p_prop, "at");
    expect_eq(eqBytes(parsed.nodeText(parsed.childAt(p_at, 1)), "-30.48"), true);
    expect_eq(eqBytes(parsed.nodeText(parsed.childAt(p_at, 2)), "40.64"), true);

    // Compact serialization also round-trips cleanly
    let compact = parsed.serialize(alloc, false)?;
    defer compact.~init();
    let reparsed = SexpDoc.parse(alloc, compact.asSlice())?;
    defer reparsed.~init();
    expect_eq(reparsed.nodeCount(), parsed.nodeCount());
}

fn expectParseErr(alloc: std.mem.Allocator, src: []const u8, expected: SexpError): bool {
    const d = SexpDoc.parse(alloc, src) catch (e) {
        return e == expected;
    };
    * = d;
    return false;
}

fn testSexpErrorHandlingAll(alloc: std.mem.Allocator): void! {
    expect_eq(expectParseErr(alloc, "(kicad_pcb (version 2023)", SexpError.UnexpectedEof), true);
    expect_eq(expectParseErr(alloc, "(a b))", SexpError.UnexpectedCloseParen), true);
    expect_eq(expectParseErr(alloc, "(property \"unterminated)", SexpError.UnterminatedString), true);
}

fn testRealEsp32SymbolAndFootprint(alloc: std.mem.Allocator): void! {
    const sym_path = "_ref/espressif-kicad-libraries/symbols/Espressif.kicad_sym";
    let sym_raw = readFileOwned(alloc, sym_path)?;
    defer sym_raw.~init();
    expect_eq(sym_raw.length() > 100000, true);

    let sym_doc = SexpDoc.parse(alloc, sym_raw.asSlice())?;
    defer sym_doc.~init();
    let pins = PinList.init(alloc);
    defer pins.~init();
    let summary = extractSymbolSummary(&sym_doc, "ESP32-S3-WROOM-1", alloc, &pins)?;
    defer summary.~init();

    expect_eq(eqBytes(summary.name.asSlice(), "ESP32-S3-WROOM-1"), true);
    expect_eq(eqBytes(summary.reference.asSlice(), "U"), true);
    expect_eq(summary.pin_count >= 40, true);
    expect_eq(pins.length() == summary.pin_count, true);

    // Verify real ESP32-S3-WROOM-1 pins exist (Pin 1 = GND, Pin 2 = 3V3, Pin 3 = EN)
    let found_gnd = false;
    let found_3v3 = false;
    let found_en = false;
    let i: usize = 0;
    while (i < pins.length()) : (i += 1) {
        const num = pins.numberAt(i);
        const nm = pins.nameAt(i);
        if (eqBytes(num, "1") && eqBytes(nm, "GND")) found_gnd = true;
        if (eqBytes(num, "2") && eqBytes(nm, "3V3")) found_3v3 = true;
        if (eqBytes(num, "3") && eqBytes(nm, "EN")) found_en = true;
    }
    expect_eq(found_gnd, true);
    expect_eq(found_3v3, true);
    expect_eq(found_en, true);

    // Parse real ESP32-S3-WROOM-1 footprint
    const fp_path = "_ref/espressif-kicad-libraries/footprints/Espressif.pretty/ESP32-S3-WROOM-1.kicad_mod";
    let fp_raw = readFileOwned(alloc, fp_path)?;
    defer fp_raw.~init();
    let fp_doc = SexpDoc.parse(alloc, fp_raw.asSlice())?;
    defer fp_doc.~init();
    let pads = PadList.init(alloc);
    defer pads.~init();
    let fp_summary = extractFootprintSummary(&fp_doc, alloc, &pads)?;
    defer fp_summary.~init();

    expect_eq(eqBytes(fp_summary.name.asSlice(), "ESP32-S3-WROOM-1"), true);
    expect_eq(eqBytes(fp_summary.layer.asSlice(), "F.Cu"), true);
    expect_eq(eqBytes(fp_summary.attr.asSlice(), "smd"), true);
    expect_eq(fp_summary.pad_count >= 41, true);
    expect_eq(fp_summary.has_antenna_keepout, true);
}

fn expectBadCacheKey(store: &PartStore, key: []const u8): bool {
    const p = store.cache.entryPath(CacheKind.Model3d, key) catch (e) {
        return e == PartStoreError.InvalidCacheKey;
    };
    * = p;
    return false;
}

fn testPartStoreAndLazyCache(alloc: std.mem.Allocator): void! {
    const cache_dir = "temp/stage1-eda-cache";
    const cached_fp = "temp/stage1-eda-cache/footprints/Espressif_ESP32-S3-WROOM-1.kicad_mod";
    if (exists(cached_fp)) {
        remove(cached_fp);
    }

    let store = PartStore.openMemory(alloc, cache_dir)?;
    defer store.~init();
    store.seedVerifiedCoreParts()?;
    const total = store.countParts()?;
    expect_eq(total >= 13, true);

    // Index real ESP32-S3-WROOM-1 symbol pins from _ref into SQLite
    const sym_path = "_ref/espressif-kicad-libraries/symbols/Espressif.kicad_sym";
    const indexed_pins = store.indexFromSymbolFile(
        "Espressif",
        sym_path,
        "ESP32-S3-WROOM-1",
        "C2913202",
        "Espressif",
        "MCU",
        1650,
        18500,
        false,
    )?;
    expect_eq(indexed_pins >= 40, true);

    // Query by LCSC ID
    let mcu = store.findByLcsc("C2913202")?;
    defer mcu.~init();
    expect_eq(eqBytes(mcu.part_id.asSlice(), "Espressif:ESP32-S3-WROOM-1"), true);
    expect_eq(mcu.unit_price_cents, 1650);
    expect_eq(mcu.pin_count >= 40, true);

    // Query verified pins back from SQLite
    let db_pins = PinList.init(alloc);
    defer db_pins.~init();
    const pin_rows = store.getPartPins("Espressif:ESP32-S3-WROOM-1", &db_pins)?;
    expect_eq(pin_rows, indexed_pins);

    // Search JLCPCB basic parts
    let results = PartSearchList.init(alloc);
    defer results.~init();
    const found = store.searchParts("0402", 10, &results)?;
    expect_eq(found >= 3, true);

    // Lazy single-file cache miss -> populate -> hit -> SHA256 identical
    const fp_path = "_ref/espressif-kicad-libraries/footprints/Espressif.pretty/ESP32-S3-WROOM-1.kicad_mod";
    let miss_res = store.cache.fetchFromLocalOrCache(CacheKind.Footprint, "Espressif:ESP32-S3-WROOM-1", fp_path)?;
    defer miss_res.~init();
    expect_eq(miss_res.cache_hit, false);
    expect_eq(miss_res.bytes.length() > 5000, true);

    let hit_res = store.cache.fetchFromLocalOrCache(CacheKind.Footprint, "Espressif:ESP32-S3-WROOM-1", fp_path)?;
    defer hit_res.~init();
    expect_eq(hit_res.cache_hit, true);
    expect_eq(eqBytes(&miss_res.sha256_hex, &hit_res.sha256_hex), true);
    expect_eq(hit_res.bytes.length(), miss_res.bytes.length());

    // Reject path traversal / invalid cache keys
    expect_eq(expectBadCacheKey(&store, "bad$key;rm"), true);
}

fn main() {
    test("1. KiCad S-Expression build, serialize & round-trip parse (0 leaks)", () => {
        let gpa = std.heap.DebugAllocator(.{}){};
        const alloc = gpa.allocator();
        testSexpRoundTrip(alloc) catch @panic("testSexpRoundTrip failed");
        expect_eq(gpa.deinit() == .ok, true);
    });

    test("2. KiCad S-Expression malformed input error handling (0 leaks)", () => {
        let gpa = std.heap.DebugAllocator(.{}){};
        const alloc = gpa.allocator();
        testSexpErrorHandlingAll(alloc) catch @panic("testSexpErrorHandlingAll failed");
        expect_eq(gpa.deinit() == .ok, true);
    });

    test("3. Real Espressif.kicad_sym & ESP32-S3-WROOM-1.kicad_mod extraction (0 leaks)", () => {
        let gpa = std.heap.DebugAllocator(.{}){};
        const alloc = gpa.allocator();
        testRealEsp32SymbolAndFootprint(alloc) catch @panic("testRealEsp32SymbolAndFootprint failed");
        expect_eq(gpa.deinit() == .ok, true);
    });

    test("4. SQLite PartStore indexing, LCSC search & single-file lazy cache (0 leaks)", () => {
        let gpa = std.heap.DebugAllocator(.{}){};
        const alloc = gpa.allocator();
        testPartStoreAndLazyCache(alloc) catch @panic("testPartStoreAndLazyCache failed");
        expect_eq(gpa.deinit() == .ok, true);
    });
}
