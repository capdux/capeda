// test/testBoardDiff.cp
// Verifies Semantic Hardware ECO Diff Engine (`boardDiff.cp`) & MCP `eda_diff_eco` tool:
// detects BOM additions/removals/cost delta, netlist topology changes, firmware GPIO pinout
// breaking changes, board outline/chamfer changes, and zero-diff identity with 0 bytes leaked.

import std from "std";
import { test, expect_eq } from "cap:test";
import { diffCedaSources } from "../src/kicad/boardDiff.cp";
import { handleMcpJsonRpc } from "../src/mcp/server.cp";

fn has(hay: []const u8, needle: []const u8): bool {
    return std.mem.indexOf(u8, hay, needle) != null;
}

test("1. Semantic Hardware ECO Diff (BOM/Cost, Netlist, Firmware GPIO & Outline) + Zero-Diff Identity (0 leaks)", fn () {
    let gpa = std.heap.DebugAllocator(.{}){};
    {
        const alloc = gpa.allocator();

        const base_dsl =
            "board \"rev1\" 68 54 4\n" ++
            "use @eda/esp32-s3-core at 34 14\n" ++
            "use @eda/typec-lipo-charger at 34 50\n" ++
            "gpio PIN_LED_STATUS 4 LED_DATA \"Status LED\"\n";

        // Identity diff must produce 0 changes
        let same = diffCedaSources(alloc, base_dsl, base_dsl)?;
        defer same.~init();
        expect_eq(same.totalChanges(), 0);
        expect_eq(same.board_geometry_changed, false);
        expect_eq(same.firmware_pins_changed, false);
        expect_eq(same.bom_delta_cents, 0);

        // PR upgrade: add chamfer 8.0, add audio codec block, remap GPIO 4 -> 5, add new GPIO 6
        const head_dsl =
            "board \"rev2\" 68 54 4\n" ++
            "chamfer 8.0\n" ++
            "use @eda/esp32-s3-core at 34 14\n" ++
            "use @eda/typec-lipo-charger at 34 50\n" ++
            "use @eda/es8311-audio at 20 30\n" ++
            "gpio PIN_LED_STATUS 5 LED_DATA \"Status LED moved\"\n" ++
            "gpio PIN_AUDIO_EN 6 AUDIO_EN \"Codec Enable\"\n";

        let eco = diffCedaSources(alloc, base_dsl, head_dsl)?;
        defer eco.~init();

        expect_eq(eco.board_geometry_changed, true);
        expect_eq(eco.firmware_pins_changed, true);
        expect_eq(eco.comps_added >= 2, true);
        expect_eq(eco.comps_removed, 0);
        expect_eq(eco.nets_added >= 1, true);
        expect_eq(eco.gpios_changed, 2);
        expect_eq(eco.bom_delta_cents > 0, true);

        let js = eco.toJson(alloc)?;
        defer js.~init();
        expect_eq(has(js.asSlice(), "\"board_geometry_changed\":true"), true);
        expect_eq(has(js.asSlice(), "\"firmware_pins_changed\":true"), true);

        let md = eco.toMarkdown(alloc, "rev1.ceda", "rev2.ceda")?;
        defer md.~init();
        expect_eq(has(md.asSlice(), "YES (rebuild firmware!)"), true);
        expect_eq(has(md.asSlice(), "YES (re-check 3D enclosure!)"), true);

        // Also verify MCP 6th tool `eda_diff_eco`
        let mcp_resp = handleMcpJsonRpc(
            alloc,
            "{\"jsonrpc\":\"2.0\",\"id\":7,\"method\":\"tools/call\",\"params\":{\"name\":\"eda_diff_eco\",\"arguments\":{\"base_dsl\":\"board \\\"a\\\" 68 54 4\\nuse @eda/esp32-s3-core at 34 14\\n\",\"head_dsl\":\"board \\\"b\\\" 76 76 4\\nuse @eda/esp32-s3-core at 34 14\\ngpio PIN_BTN 9 BTN \\\"Wake\\\"\\n\"}}}",
        )?;
        defer mcp_resp.~init();
        expect_eq(has(mcp_resp.asSlice(), "\"isError\":false"), true);
        expect_eq(has(mcp_resp.asSlice(), "board_geometry_changed\\\":true"), true);
        expect_eq(has(mcp_resp.asSlice(), "firmware_pins_changed\\\":true"), true);
    }
    expect_eq(gpa.deinit() == .ok, true);
});
