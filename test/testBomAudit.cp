// test/testBomAudit.cp
// Verifies JLCPCB BOM / LCSC Part Validity, Basic-vs-Extended SMT Feeder Fee & Tiered Cost Auditor
// on Flagship #1 (Voice Puck S31) & Flagship #2 (CapHost S76) plus MCP 9th tool `eda_bom_audit` (0 leaks).

import std from "std";
import { test, expect_eq } from "cap:test";
import { readFileOwned } from "../src/kicad/partStore.cp";
import { auditCedaBom } from "../src/mfg/bomAudit.cp";
import { handleMcpJsonRpc } from "../src/mcp/server.cp";

fn has(hay: []const u8, needle: []const u8): bool {
    return std.mem.indexOf(u8, hay, needle) != null;
}

test("1. Flagship #1 & #2 JLCPCB BOM/LCSC Compliance, Feeder Fees & Volume Scaling + MCP 9th Tool (0 leaks)", fn () {
    let gpa = std.heap.DebugAllocator(.{}){};
    {
        const alloc = gpa.allocator();

        // CapHost S76 Carrier
        let host_dsl = readFileOwned(alloc, "oss/examples/caphost-s76/caphost_s76_carrier.ceda")?;
        defer host_dsl.~init();
        let h_aud = auditCedaBom(alloc, host_dsl.asSlice())?;
        defer h_aud.~init();

        expect_eq(h_aud.invalid_lcsc_count, 0);
        expect_eq(h_aud.total_placements >= 50, true);
        expect_eq(h_aud.unique_skus < h_aud.total_placements, true);
        expect_eq(h_aud.unit_total_qty100_cents < h_aud.unit_total_qty20_cents, true);
        expect_eq(h_aud.unit_total_qty20_cents < h_aud.unit_total_qty5_cents, true);

        let js = h_aud.toJson(alloc, "caphost_s76_carrier")?;
        defer js.~init();
        expect_eq(has(js.asSlice(), "\"all_lcsc_valid\":true"), true);

        let md = h_aud.toMarkdown(alloc, "caphost_s76_carrier")?;
        defer md.~init();
        expect_eq(has(md.asSlice(), "C160000"), true); // TPS565201 5A Buck

        // Voice Puck S31 Mainboard
        let puck_dsl = readFileOwned(alloc, "oss/examples/voice-puck-s31/voice_puck_main.ceda")?;
        defer puck_dsl.~init();
        let p_aud = auditCedaBom(alloc, puck_dsl.asSlice())?;
        defer p_aud.~init();
        expect_eq(p_aud.invalid_lcsc_count, 0);
        expect_eq(p_aud.total_placements >= 30, true);

        // MCP 9th tool `eda_bom_audit`
        let mcp = handleMcpJsonRpc(
            alloc,
            "{\"jsonrpc\":\"2.0\",\"id\":9,\"method\":\"tools/call\",\"params\":{\"name\":\"eda_bom_audit\",\"arguments\":{\"dsl\":\"board \\\"b\\\" 68 54 4\\nuse @eda/esp32-s3-core at 34 14\\n\"}}}",
        )?;
        defer mcp.~init();
        expect_eq(has(mcp.asSlice(), "\"isError\":false"), true);
        expect_eq(has(mcp.asSlice(), "all_lcsc_valid\\\":true"), true);
    }
    expect_eq(gpa.deinit() == .ok, true);
});
