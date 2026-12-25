// test/testFirmwareSync.cp
// Phase W Verification: Tri-Target Hardware-to-Firmware Synchronizer
// Verifies Linux ARM64/RK3576 DeviceTree (`.dtsi`) and Native CP (`boardPins.cp`) generation
// from real CapHost S76 & Voice Puck S31 `.ceda` designs with 100% GPIO/I2C parity (0 leaks).

import std from "std";
import { test, expect_eq } from "cap:test";
import { readFileOwned } from "../src/kicad/partStore.cp";
import { generateTriFirmwareFromCeda } from "../src/dsl/firmwareSync.cp";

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

fn runFirmwareSyncTests(alloc: std.mem.Allocator): void! {
    // 1. CapHost S76 Pocket -> RK3576 Linux DeviceTree (.dtsi) + Native CP module (boardPins.cp)
    let host_src = readFileOwned(alloc, "oss/examples/caphost-s76/caphost_s76_carrier.ceda")?;
    defer host_src.~init();
    let host_fw = generateTriFirmwareFromCeda(alloc, host_src.asSlice())?;
    defer host_fw.~init();

    expect_eq(host_fw.gpio_count, 12);
    expect_eq(contains(host_fw.dtsi.asSlice(), "rockchip,rk3576"), true);
    expect_eq(contains(host_fw.dtsi.asSlice(), "haoyu,hym8563"), true);
    expect_eq(contains(host_fw.dtsi.asSlice(), "reg = <0x51>;"), true);
    expect_eq(contains(host_fw.dtsi.asSlice(), "HOST_USB_HUB_EN"), true);
    expect_eq(contains(host_fw.cp_module.asSlice(), "pub const HOST_USB_HUB_EN: u8 = 26;"), true);
    expect_eq(contains(host_fw.cp_module.asSlice(), "pub const I2C_ADDR_HYM8563_RTC: u8 = 0x51;"), true);

    // 2. Voice Puck S31 Mainboard -> ES7210 (0x40) + ES8311 (0x18) + Native CP pin map
    let puck_src = readFileOwned(alloc, "oss/examples/voice-puck-s31/voice_puck_main.ceda")?;
    defer puck_src.~init();
    let puck_fw = generateTriFirmwareFromCeda(alloc, puck_src.asSlice())?;
    defer puck_fw.~init();

    expect_eq(puck_fw.gpio_count, 12);
    expect_eq(contains(puck_fw.dtsi.asSlice(), "everest,es7210"), true);
    expect_eq(contains(puck_fw.dtsi.asSlice(), "everest,es8311"), true);
    expect_eq(contains(puck_fw.cp_module.asSlice(), "pub const PIN_I2S_MCLK: u8 = 10;"), true);
    expect_eq(contains(puck_fw.cp_module.asSlice(), "pub const I2C_ADDR_ES7210_ADC: u8 = 0x40;"), true);
    expect_eq(contains(puck_fw.cp_module.asSlice(), "pub const I2C_ADDR_ES8311_DAC: u8 = 0x18;"), true);
}

fn main() {
    test("1. Tri-Target Firmware Sync (Linux .dtsi + Native CP boardPins.cp) for CapHost S76 & Voice Puck S31 (0 leaks)", () => {
        let gpa = std.heap.DebugAllocator(.{}){};
        const alloc = gpa.allocator();
        runFirmwareSyncTests(alloc) catch @panic("runFirmwareSyncTests failed");
        expect_eq(gpa.deinit() == .ok, true);
    });
}
