// test/testLogistics.cp
// Phase AP Verification: Physical Mass (FR-4 + CNC Aluminum + PA12) & Group-Buy Logistics Estimator
// Validates realistic weights, 20-unit master carton (<15 kg), and freight brackets across all 3 flagships (0 leaks).

import std from "std";
import { test, expect_eq } from "cap:test";
import { readFileOwned } from "../src/kicad/partStore.cp";
import { computeCedaLogistics } from "../src/mfg/logistics.cp";

fn contains(hay: []const u8, needle: []const u8): bool {
    return std.mem.indexOf(u8, hay, needle) != null;
}

fn runLogisticsTests(alloc: std.mem.Allocator): void! {
    // 1. Flagship #2 CapHost S76 (6061-T6 passive heatsink aluminum box)
    let s76 = readFileOwned(alloc, "oss/examples/caphost-s76/caphost_s76_carrier.ceda")?;
    defer s76.~init();
    let l1 = computeCedaLogistics(alloc, s76.asSlice())?;
    defer l1.~init();
    expect_eq(l1.product_net_mass_g > 220.0 && l1.product_net_mass_g < 320.0, true);
    expect_eq(l1.box_gross_mass_g > l1.product_net_mass_g, true);
    expect_eq(l1.carton_20pcs_kg < 15.0, true);
    expect_eq(l1.domestic_sf_cny > 0 && l1.intl_air_cny > l1.domestic_sf_cny, true);

    let md1 = l1.toMarkdown(alloc)?;
    defer md1.~init();
    expect_eq(contains(md1.asSlice(), "Master Export Carton"), true);

    let js1 = l1.toJson(alloc)?;
    defer js1.~init();
    expect_eq(contains(js1.asSlice(), "\"domestic_sf_cny\":"), true);

    // 2. Flagship #1 Voice Puck S31 & Flagship #3 CapSense P1
    let s31 = readFileOwned(alloc, "oss/examples/voice-puck-s31/voice_puck_main.ceda")?;
    defer s31.~init();
    let l2 = computeCedaLogistics(alloc, s31.asSlice())?;
    defer l2.~init();
    expect_eq(l2.product_net_mass_g > 140.0 && l2.product_net_mass_g < l1.product_net_mass_g, true);

    let cs1 = readFileOwned(alloc, "oss/examples/capsense-p1/capsense_p1.ceda")?;
    defer cs1.~init();
    let l3 = computeCedaLogistics(alloc, cs1.asSlice())?;
    defer l3.~init();
    expect_eq(l3.product_net_mass_g < l2.product_net_mass_g, true);
}

fn main() {
    test("1. Physical Mass, Packaging & Global Group-Buy Logistics Estimator on All 3 Flagships (0 leaks)", () => {
        let gpa = std.heap.DebugAllocator(.{}){};
        const alloc = gpa.allocator();
        runLogisticsTests(alloc) catch @panic("runLogisticsTests failed");
        expect_eq(gpa.deinit() == .ok, true);
    });
}
