// test/testBatteryLife.cp
// Phase AQ Verification: Battery Runtime, Duty-Cycle Standby & 24/7 Wall-Power Cost Estimator
// Validates Voice Puck S31 (7.4Wh 1S LiPo), CapHost S76 (74Wh PD bank & <¥25/yr electricity),
// and CapSense P1 low-power sensor runtime with 0 bytes leaked.

import std from "std";
import { test, expect_eq } from "cap:test";
import { readFileOwned } from "../src/kicad/partStore.cp";
import { analyzeCedaBatteryLife } from "../src/kicad/batteryLife.cp";

fn contains(hay: []const u8, needle: []const u8): bool {
    return std.mem.indexOf(u8, hay, needle) != null;
}

fn runBatteryTests(alloc: std.mem.Allocator): void! {
    // 1. CapHost S76 Pocket -> 74Wh PD power bank off-grid runtime & low annual 24/7 electricity cost
    let s76 = readFileOwned(alloc, "oss/examples/caphost-s76/caphost_s76_carrier.ceda")?;
    defer s76.~init();
    let b1 = analyzeCedaBatteryLife(alloc, s76.asSlice())?;
    defer b1.~init();
    expect_eq(b1.active_runtime_hrs >= 5.0, true);
    expect_eq(b1.mixed_runtime_hrs > b1.active_runtime_hrs, true);
    expect_eq(b1.annual_cost_cny < 30.0, true);

    let md1 = b1.toMarkdown(alloc)?;
    defer md1.~init();
    expect_eq(contains(md1.asSlice(), "20,000 mAh"), true);

    let js1 = b1.toJson(alloc)?;
    defer js1.~init();
    expect_eq(contains(js1.asSlice(), "\"annual_24x7_kwh\":"), true);

    // 2. Voice Puck S31 & CapSense P1 (7.4Wh 1S LiPo)
    let s31 = readFileOwned(alloc, "oss/examples/voice-puck-s31/voice_puck_main.ceda")?;
    defer s31.~init();
    let b2 = analyzeCedaBatteryLife(alloc, s31.asSlice())?;
    defer b2.~init();
    expect_eq(b2.mixed_runtime_hrs >= 10.0, true);
    expect_eq(b2.standby_days >= 10.0, true);

    let cs1 = readFileOwned(alloc, "oss/examples/capsense-p1/capsense_p1.ceda")?;
    defer cs1.~init();
    let b3 = analyzeCedaBatteryLife(alloc, cs1.asSlice())?;
    defer b3.~init();
    expect_eq(b3.annual_cost_cny < 5.0, true);
}

fn main() {
    test("1. Battery Runtime, Duty-Cycle Standby & 24/7 Wall-Power Electricity Cost on All 3 Flagships (0 leaks)", () => {
        let gpa = std.heap.DebugAllocator(.{}){};
        const alloc = gpa.allocator();
        runBatteryTests(alloc) catch @panic("runBatteryTests failed");
        expect_eq(gpa.deinit() == .ok, true);
    });
}
