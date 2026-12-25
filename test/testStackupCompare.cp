// test/testStackupCompare.cp
// Verifies PCB Layer-Count & Copper-Weight Trade-Off Matrix across CapHost S76, Voice Puck & CapDrive M1.

import std from "std";
import { test, expect_eq } from "cap:test";
import { readFileOwned } from "../src/kicad/partStore.cp";
import { compareCedaStackups } from "../src/kicad/stackupCompare.cp";

test("PCB Layer-Count & Copper-Weight Trade-Off Matrix across Flagships (0 leaks)", fn () {
    let gpa = std.heap.DebugAllocator(.{}).init;
    const alloc = gpa.allocator();

    {
        let ch = readFileOwned(alloc, "oss/examples/caphost-s76/caphost_s76_carrier.ceda") catch { expect_eq(false, true); return; };
        defer ch.~init();
        let rep = compareCedaStackups(alloc, ch.asSlice()) catch { expect_eq(false, true); return; };
        defer rep.~init();

        expect_eq(rep.has_high_speed_diff, true);
        expect_eq(rep.has_rf_module, true);
        expect_eq(std.mem.eql(u8, rep.recommended_code, "JLC04161H-3313-1OZ"), true);
        expect_eq(rep.options[0].suitable, false);

        let js = rep.toJson(alloc) catch { expect_eq(false, true); return; };
        defer js.~init();
        expect_eq(std.mem.indexOf(u8, js.asSlice(), "JLC04161H-3313-1OZ") != null, true);

        let md = rep.toMarkdown(alloc) catch { expect_eq(false, true); return; };
        defer md.~init();
        expect_eq(std.mem.indexOf(u8, md.asSlice(), "**RECOMMENDED**") != null, true);
    }

    {
        let vp = readFileOwned(alloc, "oss/examples/voice-puck-s31/voice_puck_main.ceda") catch { expect_eq(false, true); return; };
        defer vp.~init();
        let rep = compareCedaStackups(alloc, vp.asSlice()) catch { expect_eq(false, true); return; };
        defer rep.~init();
        expect_eq(rep.has_rf_module, true);
        expect_eq(std.mem.eql(u8, rep.recommended_code, "JLC04161H-7628-1OZ"), true);
    }

    expect_eq(gpa.deinit() == .ok, true);
});
