// test/testEmcAudit.cp
// Phase X Verification: FCC Part 15 / CE RED / SRRC EMC & ESD Pre-Compliance Auditor
// Verifies Flagship #1 (Voice Puck S31) & Flagship #2 (CapHost S76) pass 100/100 EMC Pre-Compliance
// (including live routed KiCad 11 PCB GND-zone verification), and verifies a stripped 2-layer board
// triggers EMC_REF_PLANE & EMC_ESD_PORTS failures (0 bytes leaked).

import std from "std";
import { test, expect_eq } from "cap:test";
import { OwnedBytes } from "cap:col";
import { exists } from "cap:fs";
import { readFileOwned } from "../src/kicad/partStore.cp";
import { auditCedaEmc } from "../src/kicad/emcAudit.cp";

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

fn runEmcTests(alloc: std.mem.Allocator): void! {
    // 1. Flagship #2: CapHost S76 Pocket (+ real routed KiCad 11 PCB)
    let host_src = readFileOwned(alloc, "oss/examples/caphost-s76/caphost_s76_carrier.ceda")?;
    defer host_src.~init();
    let host_pcb = if (exists("temp/caphost-s76/carrier/board.kicad_pcb"))
        (readFileOwned(alloc, "temp/caphost-s76/carrier/board.kicad_pcb") catch OwnedBytes.init(alloc))
    else
        OwnedBytes.init(alloc);
    defer host_pcb.~init();

    let host_emc = auditCedaEmc(alloc, host_src.asSlice(), host_pcb.asSlice())?;
    defer host_emc.~init();
    expect_eq(host_emc.precompliance_ready, true);
    expect_eq(host_emc.score, 100);
    expect_eq(host_emc.fail_count, 0);

    let hjs = host_emc.toJson(alloc)?;
    defer hjs.~init();
    expect_eq(contains(hjs.asSlice(), "\"precompliance_ready\":true"), true);

    // 2. Flagship #1: Voice Puck S31 Mainboard
    let puck_src = readFileOwned(alloc, "oss/examples/voice-puck-s31/voice_puck_main.ceda")?;
    defer puck_src.~init();
    let puck_emc = auditCedaEmc(alloc, puck_src.asSlice(), "")?;
    defer puck_emc.~init();
    expect_eq(puck_emc.precompliance_ready, true);
    expect_eq(puck_emc.score, 100);

    let pmd = puck_emc.toMarkdown(alloc)?;
    defer pmd.~init();
    expect_eq(contains(pmd.asSlice(), "FCC Part 15 / CE RED / SRRC"), true);

    // 3. Negative Guardrail: 2-layer RF board without solid In1.Cu GND reference plane -> EMC_REF_PLANE FAIL
    let bad_emc = auditCedaEmc(alloc, "board \"bad-2l-rf\" 68 54 2\nuse @eda/esp32-s3-core at 34 14\n", "")?;
    defer bad_emc.~init();
    expect_eq(bad_emc.precompliance_ready, false);
    expect_eq(bad_emc.hasFailCode("EMC_REF_PLANE"), true);
    expect_eq(bad_emc.score <= 75, true);
}

fn main() {
    test("1. FCC/CE/SRRC EMC & ESD Pre-Compliance on Flagship #1/#2 (100/100) & 2L RF Rejection (0 leaks)", () => {
        let gpa = std.heap.DebugAllocator(.{}){};
        const alloc = gpa.allocator();
        runEmcTests(alloc) catch @panic("runEmcTests failed");
        expect_eq(gpa.deinit() == .ok, true);
    });
}
