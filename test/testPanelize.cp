// test/testPanelize.cp
// Phase AA Verification: Automated JLCPCB SMT Panelization & Array Yield Optimizer
// Verifies Tab-Route + Mouse-Bites enforcement for circular (Voice Puck S31) & chamfered (CapHost S76)
// PCBs vs zero-kerf V-Score for pure rectangular PCBs, strict <= 250x250mm envelope & 0 bytes leaked.

import std from "std";
import { test, expect_eq } from "cap:test";
import { readFileOwned } from "../src/kicad/partStore.cp";
import { computeCedaPanelPlan, DepanelMethod } from "../src/mfg/panelize.cp";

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

fn runPanelizeTests(alloc: std.mem.Allocator): void! {
    // 1. CapHost S76 (76x76mm 8mm chamfered) at Qty 100 -> 3x3=9 boards/panel, 242x242mm <= 250mm, Tab-Route
    let host_src = readFileOwned(alloc, "oss/examples/caphost-s76/caphost_s76_carrier.ceda")?;
    defer host_src.~init();
    let hp = computeCedaPanelPlan(alloc, host_src.asSlice(), 100)?;
    defer hp.~init();
    expect_eq(hp.depanel == DepanelMethod.TabRouteMouseBites, true);
    expect_eq(hp.boards_per_panel, 9);
    expect_eq(hp.panel_w_mm <= 250.0, true);
    expect_eq(hp.panel_h_mm <= 250.0, true);
    expect_eq(hp.panels_required, 12); // 12 * 9 = 108 >= 100

    // 2. Voice Puck S31 (Ø68mm circular) at Qty 100 -> 3x3=9 boards/panel, Tab-Route (never V-Score!)
    let puck_src = readFileOwned(alloc, "oss/examples/voice-puck-s31/voice_puck_main.ceda")?;
    defer puck_src.~init();
    let pp = computeCedaPanelPlan(alloc, puck_src.asSlice(), 100)?;
    defer pp.~init();
    expect_eq(pp.depanel == DepanelMethod.TabRouteMouseBites, true);
    expect_eq(pp.boards_per_panel, 9);
    expect_eq(pp.panel_w_mm <= 250.0, true);

    // 3. Pure Rectangular Voice Box (68x54mm) at Qty 100 -> V-Score zero-kerf!
    let vbox_src = readFileOwned(alloc, "oss/examples/esp32-s3-voice-box/voice_box.ceda")?;
    defer vbox_src.~init();
    let vp = computeCedaPanelPlan(alloc, vbox_src.asSlice(), 100)?;
    defer vp.~init();
    expect_eq(vp.depanel == DepanelMethod.VScore, true);
    expect_eq(vp.kerf_mm == 0.0, true);
    expect_eq(vp.boards_per_panel >= 12, true);

    let hmd = hp.toMarkdown(alloc)?;
    defer hmd.~init();
    expect_eq(contains(hmd.asSlice(), "Tab-Route + Mouse-Bites"), true);
    expect_eq(contains(hmd.asSlice(), "Global SMT Fiducials"), true);

    let hjs = hp.toJson(alloc)?;
    defer hjs.~init();
    expect_eq(contains(hjs.asSlice(), "\"boards_per_panel\":9"), true);
}

fn main() {
    test("1. JLCPCB SMT Panelization (Circular/Chamfered Tab-Route vs Rectangular V-Score, <=250mm, 0 leaks)", () => {
        let gpa = std.heap.DebugAllocator(.{}){};
        const alloc = gpa.allocator();
        runPanelizeTests(alloc) catch @panic("runPanelizeTests failed");
        expect_eq(gpa.deinit() == .ok, true);
    });
}
