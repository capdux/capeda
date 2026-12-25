// test/testStackup.cp
// Verifies JLCPCB 4-Layer Controlled-Impedance Stackup Solver (`stackup.cp`):
// checks 50-ohm RF, 85-ohm PCIe, 90-ohm USB, and 100-ohm HDMI width convergence,
// DFM feasibility on JLC04161H-7628 & JLC04161H-3313, and MCP 8th tool `eda_impedance_stackup` (0 leaks).

import std from "std";
import { test, expect_eq } from "cap:test";
import { solveJlcpcbStackup } from "../src/kicad/stackup.cp";
import { handleMcpJsonRpc } from "../src/mcp/server.cp";

fn has(hay: []const u8, needle: []const u8): bool {
    return std.mem.indexOf(u8, hay, needle) != null;
}

test("1. JLCPCB 4-Layer Impedance Synthesis (7628 & 3313: 50/85/90/100 ohm) + MCP 8th Tool (0 leaks)", fn () {
    let gpa = std.heap.DebugAllocator(.{}){};
    {
        const alloc = gpa.allocator();

        // Standard JLC04161H-7628
        const s7628 = solveJlcpcbStackup("JLC04161H-7628")?;
        expect_eq(@abs(s7628.rf_50_ohm.z0_single_ohm - 50.0) < 0.2, true);
        expect_eq(@abs(s7628.pcie_85_ohm.zdiff_ohm - 85.0) < 0.2, true);
        expect_eq(@abs(s7628.usb_90_ohm.zdiff_ohm - 90.0) < 0.2, true);
        expect_eq(@abs(s7628.hdmi_100_ohm.zdiff_ohm - 100.0) < 0.2, true);
        expect_eq(s7628.rf_50_ohm.fab_feasible, true);
        expect_eq(s7628.usb_90_ohm.fab_feasible, true);
        expect_eq(s7628.hdmi_100_ohm.fab_feasible, true);
        // Physical sanity: 50-ohm trace on 0.21mm prepreg is ~0.35-0.42mm; narrower for higher Z
        expect_eq(s7628.rf_50_ohm.width_mm > 0.28 && s7628.rf_50_ohm.width_mm < 0.48, true);
        expect_eq(s7628.pcie_85_ohm.width_mm > s7628.usb_90_ohm.width_mm, true);
        expect_eq(s7628.usb_90_ohm.width_mm > s7628.hdmi_100_ohm.width_mm, true);

        let js = s7628.toJson(alloc)?;
        defer js.~init();
        expect_eq(has(js.asSlice(), "\"JLC04161H-7628\""), true);
        let md = s7628.toMarkdown(alloc)?;
        defer md.~init();
        expect_eq(has(md.asSlice(), "JLCPCB 4-Layer Controlled-Impedance Stackup"), true);

        // Fine-pitch JLC04161H-3313 (0.0994mm prepreg -> narrower 50-ohm trace ~0.16-0.21mm)
        const s3313 = solveJlcpcbStackup("JLC04161H-3313")?;
        expect_eq(s3313.rf_50_ohm.width_mm < s7628.rf_50_ohm.width_mm, true);
        expect_eq(s3313.usb_90_ohm.fab_feasible, true);

        // Verify MCP 8th tool `eda_impedance_stackup`
        let mcp = handleMcpJsonRpc(
            alloc,
            "{\"jsonrpc\":\"2.0\",\"id\":8,\"method\":\"tools/call\",\"params\":{\"name\":\"eda_impedance_stackup\",\"arguments\":{\"stackup\":\"JLC04161H-3313\"}}}",
        )?;
        defer mcp.~init();
        expect_eq(has(mcp.asSlice(), "\"isError\":false"), true);
        expect_eq(has(mcp.asSlice(), "JLC04161H-3313"), true);
        expect_eq(has(mcp.asSlice(), "hdmi_100"), true);
    }
    expect_eq(gpa.deinit() == .ok, true);
});
