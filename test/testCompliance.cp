// test/testCompliance.cp
// Phase AJ Verification: OSHWA Open-Source Hardware, RoHS/REACH/WEEE, UN38.3 Battery Shipping
// & Modular RF Approval Compliance Pack Generator (0 bytes leaked).

import std from "std";
import { test, expect_eq } from "cap:test";
import { readFileOwned } from "../src/kicad/partStore.cp";
import { generateCedaCompliance, BatteryClass } from "../src/mfg/compliance.cp";

fn contains(hay: []const u8, needle: []const u8): bool {
    return std.mem.indexOf(u8, hay, needle) != null;
}

fn runComplianceTests(alloc: std.mem.Allocator): void! {
    // 1. Flagship #1 Voice Puck S31 (Plug-in 0R Bypass Edition) -> Pure DC (zero air-freight battery restrictions!) + ESP32-S31 Modular RF reuse
    let s31 = readFileOwned(alloc, "oss/examples/voice-puck-s31/voice_puck_main.ceda")?;
    defer s31.~init();
    let c1 = generateCedaCompliance(alloc, s31.asSlice())?;
    defer c1.~init();
    expect_eq(c1.oshwa_eligible, true);
    expect_eq(c1.rohs_lead_free_ok, true);
    expect_eq(c1.has_rf_radio, true);
    expect_eq(c1.rf_modular_reusable, true);
    expect_eq(c1.battery_class == BatteryClass.NoneDcOnly, true);
    expect_eq(c1.est_cert_savings_cny, 95000);

    let md1 = c1.toMarkdown(alloc)?;
    defer md1.~init();
    expect_eq(contains(md1.asSlice(), "CERN-OHL-W-2.0"), true);
    expect_eq(contains(md1.asSlice(), "DC_ONLY_NO_BATTERY"), true);
    expect_eq(contains(md1.asSlice(), "SAC305"), true);

    // 2. Flagship #2 CapHost S76 -> RTC coin cell exempt (UN3091 PI970) + Wi-Fi 6 modular approval
    let s76 = readFileOwned(alloc, "oss/examples/caphost-s76/caphost_s76_carrier.ceda")?;
    defer s76.~init();
    let c2 = generateCedaCompliance(alloc, s76.asSlice())?;
    defer c2.~init();
    expect_eq(c2.oshwa_eligible, true);
    expect_eq(c2.has_rf_radio, true);
    expect_eq(c2.rf_modular_reusable, true);
    expect_eq(c2.battery_class == BatteryClass.CoinCellExempt, true);

    let js2 = c2.toJson(alloc)?;
    defer js2.~init();
    expect_eq(contains(js2.asSlice(), "UN3091_PI970_COIN_EXEMPT"), true);

    // 3. ESP32-S3 Voice Box (@eda/typec-lipo-charger + VBAT) -> triggers UN38.3 LiPo air-freight checklist!
    let vbox = readFileOwned(alloc, "oss/examples/esp32-s3-voice-box/voice_box.ceda")?;
    defer vbox.~init();
    let c3 = generateCedaCompliance(alloc, vbox.asSlice())?;
    defer c3.~init();
    expect_eq(c3.battery_class == BatteryClass.LiPoUn383Required, true);
    let md3 = c3.toMarkdown(alloc)?;
    defer md3.~init();
    expect_eq(contains(md3.asSlice(), "UN3481_PI967_UN38_3_REQUIRED"), true);
}

fn main() {
    test("1. OSHWA, RoHS/REACH, UN38.3 Battery Shipping & Modular RF Compliance Pack (0 leaks)", () => {
        let gpa = std.heap.DebugAllocator(.{}){};
        const alloc = gpa.allocator();
        runComplianceTests(alloc) catch @panic("runComplianceTests failed");
        expect_eq(gpa.deinit() == .ok, true);
    });
}
