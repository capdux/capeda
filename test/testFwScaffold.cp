// test/testFwScaffold.cp
// Verifies Ready-to-Compile Firmware Scaffold Generator (Linux ARM64 Makefile/C & ESP-IDF CMake/C).

import std from "std";
import { test, expect_eq } from "cap:test";
import { readFileOwned } from "../src/kicad/partStore.cp";
import { generateCedaFwScaffold } from "../src/dsl/fwScaffold.cp";

fn has(h: []const u8, n: []const u8): bool {
    return std.mem.indexOf(u8, h, n) != null;
}

test("1. Ready-to-Compile Firmware Scaffold Generator (Linux RK3576 & ESP-IDF ESP32-S3/S31, 0 leaks)", fn () {
    let gpa = std.heap.DebugAllocator(.{}){};
    {
        const alloc = gpa.allocator();

        let h_dsl = readFileOwned(alloc, "oss/examples/caphost-s76/caphost_s76_carrier.ceda")?;
        defer h_dsl.~init();
        let h_fw = generateCedaFwScaffold(alloc, h_dsl.asSlice())?;
        defer h_fw.~init();
        expect_eq(has(h_fw.target_os, "Linux"), true);
        expect_eq(has(h_fw.build_file.asSlice(), "aarch64-linux-gnu-gcc"), true);
        expect_eq(has(h_fw.main_source.asSlice(), "board_pins.h"), true);
        let h_js = h_fw.toJson(alloc)?;
        defer h_js.~init();
        expect_eq(has(h_js.asSlice(), "\"ok\":true"), true);

        let d_dsl = readFileOwned(alloc, "oss/examples/capdrive-m1/capdrive_m1.ceda")?;
        defer d_dsl.~init();
        let d_fw = generateCedaFwScaffold(alloc, d_dsl.asSlice())?;
        defer d_fw.~init();
        expect_eq(has(d_fw.target_os, "ESP-IDF"), true);
        expect_eq(has(d_fw.build_file.asSlice(), "cmake_minimum_required"), true);
        expect_eq(has(d_fw.main_source.asSlice(), "PIN_CAN_TX"), true);
        expect_eq(has(d_fw.main_source.asSlice(), "TJA1051T/3"), true);
    }
    expect_eq(gpa.deinit() == .ok, true);
});
