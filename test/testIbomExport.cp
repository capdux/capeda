// test/testIbomExport.cp
// Verifies Zero-Dependency Pure-CP Interactive HTML BOM (iBOM) generation across
// all 3 flagship geometries (Circular Voice Puck S31, Chamfered CapHost S76, Rectangular CapSense P1).

import std from "std";
import { test, expect_eq } from "cap:test";
import { readFileOwned } from "../src/kicad/partStore.cp";
import { generateCedaIbom } from "../src/mfg/ibomExport.cp";

fn has(h: []const u8, n: []const u8): bool {
    return std.mem.indexOf(u8, h, n) != null;
}

test("1. Zero-Dep Interactive HTML BOM (iBOM) across Circular, Chamfered & Rectangular Flagships (0 leaks)", fn () {
    let gpa = std.heap.DebugAllocator(.{}){};
    {
        const alloc = gpa.allocator();

        // 1. CapHost S76 (Chamfered 76x76mm 4L octagon)
        let host_dsl = readFileOwned(alloc, "oss/examples/caphost-s76/caphost_s76_carrier.ceda")?;
        defer host_dsl.~init();
        let host_ibom = generateCedaIbom(alloc, host_dsl.asSlice())?;
        defer host_ibom.~init();
        expect_eq(host_ibom.component_count >= 50, true);
        expect_eq(host_ibom.is_circular, false);
        expect_eq(has(host_ibom.html.asSlice(), "<!DOCTYPE html>"), true);
        expect_eq(has(host_ibom.html.asSlice(), "<polygon points="), true);
        expect_eq(has(host_ibom.html.asSlice(), "item.szlcsc.com"), true);
        expect_eq(has(host_ibom.html.asSlice(), "localStorage"), true);
        let hjs = host_ibom.toJson(alloc)?;
        defer hjs.~init();
        expect_eq(has(hjs.asSlice(), "\"ok\":true"), true);

        // 2. Voice Puck S31 (Circular Ø68mm 4L)
        let puck_dsl = readFileOwned(alloc, "oss/examples/voice-puck-s31/voice_puck_main.ceda")?;
        defer puck_dsl.~init();
        let puck_ibom = generateCedaIbom(alloc, puck_dsl.asSlice())?;
        defer puck_ibom.~init();
        expect_eq(puck_ibom.is_circular, true);
        expect_eq(puck_ibom.component_count >= 15, true);
        expect_eq(has(puck_ibom.html.asSlice(), "<circle cx="), true);

        // 3. CapSense P1 (Rectangular 58x42mm 4L)
        let sense_dsl = readFileOwned(alloc, "oss/examples/capsense-p1/capsense_p1.ceda")?;
        defer sense_dsl.~init();
        let sense_ibom = generateCedaIbom(alloc, sense_dsl.asSlice())?;
        defer sense_ibom.~init();
        expect_eq(sense_ibom.is_circular, false);
        expect_eq(sense_ibom.component_count >= 15, true);
        expect_eq(has(sense_ibom.html.asSlice(), "<rect x=\"0\" y=\"0\""), true);
    }
    expect_eq(gpa.deinit() == .ok, true);
});
