// test/testSpiceAudit.cp
// Verifies Automated Analog Circuit Physics & SPICE 3f5 Netlist Verification across
// all 3 Flagship Hardware designs (CapHost S76, Voice Puck S31, CapSense P1).

import std from "std";
import { test, expect_eq } from "cap:test";
import { readFileOwned } from "../src/kicad/partStore.cp";
import { auditCedaSpice } from "../src/kicad/spiceAudit.cp";

fn has(h: []const u8, n: []const u8): bool {
    return std.mem.indexOf(u8, h, n) != null;
}

test("1. Automated Analog Physics (Reset RC, I2C Fast-Mode tr, Buck LC fc, RS-485 120R) & SPICE .cir Export (0 leaks)", fn () {
    let gpa = std.heap.DebugAllocator(.{}){};
    {
        const alloc = gpa.allocator();

        // 1. CapHost S76 (TPS565201 Buck LC + I2C + Reset RC)
        let host_dsl = readFileOwned(alloc, "oss/examples/caphost-s76/caphost_s76_carrier.ceda")?;
        defer host_dsl.~init();
        let h_rep = auditCedaSpice(alloc, host_dsl.asSlice())?;
        defer h_rep.~init();
        expect_eq(h_rep.all_pass, true);
        expect_eq(h_rep.reset_pass, true);
        expect_eq(h_rep.has_buck_lc, true);
        expect_eq(h_rep.buck_pass, true);
        expect_eq(has(h_rep.spice_cir.asSlice(), ".tran 10u 10m"), true);
        expect_eq(has(h_rep.spice_cir.asSlice(), "L_BUCK"), true);
        let h_js = h_rep.toJson(alloc)?;
        defer h_js.~init();
        expect_eq(has(h_js.asSlice(), "\"all_pass\":true"), true);
        let h_md = h_rep.toMarkdown(alloc)?;
        defer h_md.~init();
        expect_eq(has(h_md.asSlice(), "ANALOG_SPICE_PASS"), true);

        // 2. Voice Puck S31 (I2C audio codec/ADC bus + Reset RC)
        let puck_dsl = readFileOwned(alloc, "oss/examples/voice-puck-s31/voice_puck_main.ceda")?;
        defer puck_dsl.~init();
        let p_rep = auditCedaSpice(alloc, puck_dsl.asSlice())?;
        defer p_rep.~init();
        expect_eq(p_rep.all_pass, true);
        expect_eq(p_rep.has_i2c, true);
        expect_eq(p_rep.i2c_pass, true);
        expect_eq(p_rep.i2c_tr_ns <= 300.0, true);

        // 3. CapSense P1 (BME688 I2C 4.7k pull-ups + SP3485EN 120-ohm RS-485 termination!)
        let sense_dsl = readFileOwned(alloc, "oss/examples/capsense-p1/capsense_p1.ceda")?;
        defer sense_dsl.~init();
        let s_rep = auditCedaSpice(alloc, sense_dsl.asSlice())?;
        defer s_rep.~init();
        expect_eq(s_rep.all_pass, true);
        expect_eq(s_rep.has_i2c, true);
        expect_eq(s_rep.i2c_pass, true);
        expect_eq(s_rep.has_rs485, true);
        expect_eq(s_rep.rs485_pass, true);
        expect_eq(has(s_rep.spice_cir.asSlice(), "R_RS485_TERM"), true);
    }
    expect_eq(gpa.deinit() == .ok, true);
});
