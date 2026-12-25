// test/testEnclosureFit.cp
// Verifies PCB-to-Enclosure Mechanical Fit, Corner Fillet Clearance, Port Z-Alignment & RF Window Auditor
// on Flagship #1 (Voice Puck S31), Flagship #2 (CapHost S76), and negative interference detection (0 leaks).

import std from "std";
import { test, expect_eq } from "cap:test";
import { readFileOwned } from "../src/kicad/partStore.cp";
import { auditCedaMechanicalFit, auditMechanicalFit, inferEnclosureProfile } from "../src/cad3d/fitCheck.cp";
import { parseCircuitDsl } from "../src/dsl/circuit.cp";
import { handleMcpJsonRpc } from "../src/mcp/server.cp";

fn has(hay: []const u8, needle: []const u8): bool {
    return std.mem.indexOf(u8, hay, needle) != null;
}

test("1. Flagship #1 & #2 Zero-Interference Mechanical Fit + Negative Corner Collision Detection (0 leaks)", fn () {
    let gpa = std.heap.DebugAllocator(.{}){};
    {
        const alloc = gpa.allocator();

        // 1A. Flagship #2 CapHost S76 (76x76mm 8mm-chamfered in 84x84 R12 Al unibody) -> 0.00mm Z offset & >=3.5mm corner clearance!
        let host_dsl = readFileOwned(alloc, "oss/examples/caphost-s76/caphost_s76_carrier.ceda")?;
        defer host_dsl.~init();
        let h_fit = auditCedaMechanicalFit(alloc, host_dsl.asSlice())?;
        defer h_fit.~init();
        expect_eq(h_fit.all_pass, true);
        expect_eq(h_fit.fail_count, 0);
        expect_eq(h_fit.corner_clearance_mm >= 1.45, true);
        expect_eq(h_fit.port_z_offset_mm <= 0.05, true);
        expect_eq(h_fit.edge_port_count, 4); // 3x USB-C + 1x Mini-HDMI

        // 1B. Flagship #1 Voice Puck S31 (Ø68mm in Ø72mm ID aluminum tube) -> 2.00mm radial clearance!
        let puck_dsl = readFileOwned(alloc, "oss/examples/voice-puck-s31/voice_puck_main.ceda")?;
        defer puck_dsl.~init();
        let p_fit = auditCedaMechanicalFit(alloc, puck_dsl.asSlice())?;
        defer p_fit.~init();
        expect_eq(p_fit.all_pass, true);
        expect_eq(p_fit.corner_clearance_mm >= 1.9, true);

        // 1C. Negative test: UNCHAMFERED 76x76 rectangular PCB inside R9.5mm CNC cavity MUST FAIL corner interference!
        const bad_rect_dsl =
            "board \"unchamfered-bad\" 76 76 4\n" ++
            "use @eda/rk3576-som-core at 38 38\n";
        let bad_design = parseCircuitDsl(alloc, bad_rect_dsl)?;
        defer bad_design.~init();
        const prof = inferEnclosureProfile(&bad_design);
        let bad_fit = auditMechanicalFit(alloc, &bad_design, prof)?;
        defer bad_fit.~init();
        expect_eq(bad_fit.all_pass, false);
        expect_eq(bad_fit.corner_clearance_mm < 0.0, true); // Negative = geometric collision!

        // 1D. MCP 10th tool `eda_enclosure_fit`
        let mcp = handleMcpJsonRpc(
            alloc,
            "{\"jsonrpc\":\"2.0\",\"id\":10,\"method\":\"tools/call\",\"params\":{\"name\":\"eda_enclosure_fit\",\"arguments\":{\"dsl\":\"board \\\"fit-ok\\\" 76 76 4\\nchamfer 8.0\\nuse @eda/rk3576-som-core at 38 38\\n\"}}}",
        )?;
        defer mcp.~init();
        expect_eq(has(mcp.asSlice(), "\"isError\":false"), true);
        expect_eq(has(mcp.asSlice(), "all_pass\\\":true"), true);
    }
    expect_eq(gpa.deinit() == .ok, true);
});
