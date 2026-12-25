// test/testDiagScript.cp
// Phase AR Verification: Automated On-Board Factory Self-Test Script Generator (`capeda diag-script`)
// Verifies Linux ARM64 bash script generation for CapHost S76 (i2cdetect 0x51 + lspci NVMe + HDMI)
// and ESP-IDF C99 self-test generation for Voice Puck S31 (0x40 ES7210 + 0x18 ES8311) & CapSense P1 (0x76 BME688) (0 leaks).

import std from "std";
import { test, expect_eq } from "cap:test";
import { readFileOwned } from "../src/kicad/partStore.cp";
import { generateCedaDiagScript } from "../src/dsl/bringupScript.cp";

fn contains(hay: []const u8, needle: []const u8): bool {
    return std.mem.indexOf(u8, hay, needle) != null;
}

fn runDiagScriptTests(alloc: std.mem.Allocator): void! {
    // 1. CapHost S76 -> Linux bash script with HYM8563 0x51 + NVMe + HDMI
    let s76 = readFileOwned(alloc, "oss/examples/caphost-s76/caphost_s76_carrier.ceda")?;
    defer s76.~init();
    let d1 = generateCedaDiagScript(alloc, s76.asSlice())?;
    defer d1.~init();
    expect_eq(d1.is_linux_host, true);
    expect_eq(d1.has_nvme, true);
    expect_eq(d1.has_hdmi, true);
    expect_eq(d1.i2c_count >= 1, true);
    expect_eq(contains(d1.script_code.asSlice(), "i2cdetect -y 1"), true);
    expect_eq(contains(d1.script_code.asSlice(), "HYM8563_RTC"), true);
    expect_eq(contains(d1.script_code.asSlice(), "lspci"), true);

    // 2. Voice Puck S31 -> ESP-IDF C99 self-test with ES7210 (0x40) + ES8311 (0x18)
    let s31 = readFileOwned(alloc, "oss/examples/voice-puck-s31/voice_puck_main.ceda")?;
    defer s31.~init();
    let d2 = generateCedaDiagScript(alloc, s31.asSlice())?;
    defer d2.~init();
    expect_eq(d2.is_linux_host, false);
    expect_eq(d2.has_audio, true);
    expect_eq(d2.i2c_count, 2);
    expect_eq(contains(d2.script_code.asSlice(), "0x40"), true);
    expect_eq(contains(d2.script_code.asSlice(), "0x18"), true);

    // 3. CapSense P1 -> ESP-IDF C99 self-test with BME688 (0x76) + RS-485
    let cs1 = readFileOwned(alloc, "oss/examples/capsense-p1/capsense_p1.ceda")?;
    defer cs1.~init();
    let d3 = generateCedaDiagScript(alloc, cs1.asSlice())?;
    defer d3.~init();
    expect_eq(d3.has_rs485, true);
    expect_eq(d3.i2c_count, 1);
    expect_eq(contains(d3.script_code.asSlice(), "0x76"), true);

    let js3 = d3.toJson(alloc)?;
    defer js3.~init();
    expect_eq(contains(js3.asSlice(), "\"has_rs485\":true"), true);
}

fn main() {
    test("1. Automated Factory Bring-Up Self-Test Scripts (Linux Bash & ESP-IDF C99) on All 3 Flagships (0 leaks)", () => {
        let gpa = std.heap.DebugAllocator(.{}){};
        const alloc = gpa.allocator();
        runDiagScriptTests(alloc) catch @panic("runDiagScriptTests failed");
        expect_eq(gpa.deinit() == .ok, true);
    });
}
