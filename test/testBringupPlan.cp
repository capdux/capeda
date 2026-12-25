// test/testBringupPlan.cp
// Phase V Verification: Automated Hardware Bring-Up, Power-Rail & 5-Unit Factory QA Checklist Generator
// Verifies Flagship #2 (CapHost S76: 12V PD, RK3576, HYM8563 0x51, HDMI, NVMe, Wi-Fi 6, Burn-in)
// and Flagship #1 (Voice Puck S31: 5V, ESP32-S31, ES7210 0x40, ES8311 0x18, DPDT Hard Mute)
// emit exact zero-smoke bring-up checklists with 0 bytes leaked.

import std from "std";
import { test, expect_eq } from "cap:test";
import { readFileOwned } from "../src/kicad/partStore.cp";
import { generateCedaBringupPlan } from "../src/mfg/bringupPlan.cp";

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

fn runBringupTests(alloc: std.mem.Allocator): void! {
    // 1. Flagship #2: CapHost S76 Carrier
    let host_src = readFileOwned(alloc, "oss/examples/caphost-s76/caphost_s76_carrier.ceda")?;
    defer host_src.~init();
    let host_plan = generateCedaBringupPlan(alloc, host_src.asSlice())?;
    defer host_plan.~init();

    expect_eq(host_plan.supply_voltage_mv, 12000);
    expect_eq(host_plan.rails.length() >= 4, true);
    expect_eq(host_plan.hasCheckCode("QA_PD_12V"), true);
    expect_eq(host_plan.hasCheckCode("QA_RK_BOOT"), true);
    expect_eq(host_plan.hasCheckCode("QA_I2C_RTC"), true);
    expect_eq(host_plan.hasCheckCode("QA_HDMI_4K"), true);
    expect_eq(host_plan.hasCheckCode("QA_NVME_PCIE"), true);
    expect_eq(host_plan.hasCheckCode("QA_WIFI6_BT"), true);
    expect_eq(host_plan.hasCheckCode("QA_GROUPBUY_5X"), true);

    let host_md = host_plan.toMarkdown(alloc)?;
    defer host_md.~init();
    expect_eq(contains(host_md.asSlice(), "0x51"), true);
    expect_eq(contains(host_md.asSlice(), "VBUS_PD_12V"), true);
    expect_eq(contains(host_md.asSlice(), "48.0"), true);

    let host_js = host_plan.toJson(alloc)?;
    defer host_js.~init();
    expect_eq(contains(host_js.asSlice(), "\"supply_mv\":12000"), true);

    // 2. Flagship #1: Voice Puck S31 Mainboard
    let puck_src = readFileOwned(alloc, "oss/examples/voice-puck-s31/voice_puck_main.ceda")?;
    defer puck_src.~init();
    let puck_plan = generateCedaBringupPlan(alloc, puck_src.asSlice())?;
    defer puck_plan.~init();

    expect_eq(puck_plan.supply_voltage_mv, 5000);
    expect_eq(puck_plan.rails.length() >= 3, true);
    expect_eq(puck_plan.hasCheckCode("QA_ESP_BOOT"), true);
    expect_eq(puck_plan.hasCheckCode("QA_I2C_ADC"), true);
    expect_eq(puck_plan.hasCheckCode("QA_I2C_DAC"), true);
    expect_eq(puck_plan.hasCheckCode("QA_HW_MUTE"), true);

    let puck_md = puck_plan.toMarkdown(alloc)?;
    defer puck_md.~init();
    expect_eq(contains(puck_md.asSlice(), "0x40"), true);
    expect_eq(contains(puck_md.asSlice(), "0x18"), true);
}

fn main() {
    test("1. Flagship #1 & #2 Automated Zero-Smoke Bring-Up & 5-Unit Factory QA Checklists (0 leaks)", () => {
        let gpa = std.heap.DebugAllocator(.{}){};
        const alloc = gpa.allocator();
        runBringupTests(alloc) catch @panic("runBringupTests failed");
        expect_eq(gpa.deinit() == .ok, true);
    });
}
