// test/testMcpServer.cp
// Verifies CapEDA's Native MCP (JSON-RPC 2.0) Headless Hardware Design Server
// (initialize, notifications/initialized, ping, tools/list, eda_list_blocks,
// eda_validate_dsl, eda_audit_si, eda_review_dfm, unknown method error) with 0 bytes leaked.

import std from "std";
import { test, expect_eq } from "cap:test";
import { exists } from "cap:fs";
import { handleMcpJsonRpc } from "../src/mcp/server.cp";

fn has(hay: []const u8, needle: []const u8): bool {
    return std.mem.indexOf(u8, hay, needle) != null;
}

test("1. MCP JSON-RPC 2.0 Lifecycle, Tool Catalog & Real Hardware Tool Execution (0 leaks)", fn () {
    let gpa = std.heap.DebugAllocator(.{}){};
    {
        const alloc = gpa.allocator();

        // 1. initialize
        let r_init = handleMcpJsonRpc(alloc, "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"initialize\",\"params\":{}}")?;
        defer r_init.~init();
        expect_eq(has(r_init.asSlice(), "\"protocolVersion\":\"2024-11-05\""), true);
        expect_eq(has(r_init.asSlice(), "\"name\":\"capeda-mcp\""), true);

        // 2. notification -> empty response
        let r_notif = handleMcpJsonRpc(alloc, "{\"jsonrpc\":\"2.0\",\"method\":\"notifications/initialized\"}")?;
        defer r_notif.~init();
        expect_eq(r_notif.length(), 0);

        // 3. ping
        let r_ping = handleMcpJsonRpc(alloc, "{\"jsonrpc\":\"2.0\",\"id\":\"p1\",\"method\":\"ping\"}")?;
        defer r_ping.~init();
        expect_eq(has(r_ping.asSlice(), "\"id\":\"p1\""), true);

        // 4. tools/list -> exposes all 20 live hardware tools
        let r_list = handleMcpJsonRpc(alloc, "{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"tools/list\"}")?;
        defer r_list.~init();
        expect_eq(has(r_list.asSlice(), "eda_list_blocks"), true);
        expect_eq(has(r_list.asSlice(), "eda_validate_dsl"), true);
        expect_eq(has(r_list.asSlice(), "eda_build_turnkey"), true);
        expect_eq(has(r_list.asSlice(), "eda_audit_si"), true);
        expect_eq(has(r_list.asSlice(), "eda_review_dfm"), true);
        expect_eq(has(r_list.asSlice(), "eda_certify_production"), true);
        expect_eq(has(r_list.asSlice(), "eda_check_block_deps"), true);
        expect_eq(has(r_list.asSlice(), "eda_synthesize_ceda"), true);
        expect_eq(has(r_list.asSlice(), "eda_bringup_plan"), true);
        expect_eq(has(r_list.asSlice(), "eda_export_firmware"), true);
        expect_eq(has(r_list.asSlice(), "eda_emc_precheck"), true);
        expect_eq(has(r_list.asSlice(), "eda_bom_alternates"), true);
        expect_eq(has(r_list.asSlice(), "eda_panelize_smt"), true);
        expect_eq(has(r_list.asSlice(), "eda_export_svg"), true);
        expect_eq(has(r_list.asSlice(), "eda_verify_bundle"), true);
        expect_eq(has(r_list.asSlice(), "eda_generate_rfq"), true);
        expect_eq(has(r_list.asSlice(), "eda_test_fixture"), true);
        expect_eq(has(r_list.asSlice(), "eda_audit_harness"), true);
        expect_eq(has(r_list.asSlice(), "eda_reliability_mtbf"), true);
        expect_eq(has(r_list.asSlice(), "eda_compliance_pack"), true);
        expect_eq(has(r_list.asSlice(), "eda_audit_pdn"), true);
        expect_eq(has(r_list.asSlice(), "eda_reflow_profile"), true);
        expect_eq(has(r_list.asSlice(), "eda_weight_logistics"), true);
        expect_eq(has(r_list.asSlice(), "eda_battery_life"), true);
        expect_eq(has(r_list.asSlice(), "eda_executive_dossier"), true);
        expect_eq(has(r_list.asSlice(), "eda_diag_script"), true);
        expect_eq(has(r_list.asSlice(), "eda_export_ibom"), true);
        expect_eq(has(r_list.asSlice(), "eda_spice_check"), true);
        expect_eq(has(r_list.asSlice(), "eda_silk_audit"), true);
        expect_eq(has(r_list.asSlice(), "eda_gerber_audit"), true);
        expect_eq(has(r_list.asSlice(), "eda_datasheet_md"), true);
        expect_eq(has(r_list.asSlice(), "eda_thermal_map"), true);
        expect_eq(has(r_list.asSlice(), "eda_cable_bom"), true);
        expect_eq(has(r_list.asSlice(), "eda_init_ci"), true);
        expect_eq(has(r_list.asSlice(), "eda_cost_optimizer"), true);
        expect_eq(has(r_list.asSlice(), "eda_rf_link"), true);
        expect_eq(has(r_list.asSlice(), "eda_factory_labels"), true);
        expect_eq(has(r_list.asSlice(), "eda_mech_bom"), true);
        expect_eq(has(r_list.asSlice(), "eda_esd_clearance"), true);
        expect_eq(has(r_list.asSlice(), "eda_release_notes"), true);
        expect_eq(has(r_list.asSlice(), "eda_power_modes"), true);
        expect_eq(has(r_list.asSlice(), "eda_kit_finance"), true);
        expect_eq(has(r_list.asSlice(), "eda_firmware_scaffold"), true);
        expect_eq(has(r_list.asSlice(), "eda_repair_guide"), true);
        expect_eq(has(r_list.asSlice(), "eda_full_audit_scorecard"), true);
        expect_eq(has(r_list.asSlice(), "eda_system_bom"), true);
        expect_eq(has(r_list.asSlice(), "eda_jlc_preflight"), true);
        expect_eq(has(r_list.asSlice(), "eda_stackup_compare"), true);
        expect_eq(has(r_list.asSlice(), "eda_smt_coverage"), true);
        expect_eq(has(r_list.asSlice(), "eda_rule_check"), true);
        expect_eq(has(r_list.asSlice(), "eda_learn_human_fix"), true);
        expect_eq(has(r_list.asSlice(), "eda_auto_fix_ceda"), true);
        expect_eq(has(r_list.asSlice(), "eda_pitfall_guide"), true);
        expect_eq(has(r_list.asSlice(), "eda_pcb_rule_audit"), true);
        expect_eq(has(r_list.asSlice(), "eda_geom_audit"), true);

        // 5. tools/call -> eda_list_blocks
        let r_blocks = handleMcpJsonRpc(alloc, "{\"jsonrpc\":\"2.0\",\"id\":3,\"method\":\"tools/call\",\"params\":{\"name\":\"eda_list_blocks\",\"arguments\":{}}}")?;
        defer r_blocks.~init();
        expect_eq(has(r_blocks.asSlice(), "\"isError\":false"), true);
        expect_eq(has(r_blocks.asSlice(), "@eda/rk3576-som-core"), true);
        expect_eq(has(r_blocks.asSlice(), "voice-puck-s31"), true);

        // 6. tools/call -> eda_validate_dsl (real compile + ERC/DRC + 45-deg router!)
        let r_val = handleMcpJsonRpc(
            alloc,
            "{\"jsonrpc\":\"2.0\",\"id\":4,\"method\":\"tools/call\",\"params\":{\"name\":\"eda_validate_dsl\",\"arguments\":{\"dsl\":\"board \\\"mcp-demo\\\" 68 54 4\\nuse @eda/esp32-s3-core at 34 14\\nuse @eda/typec-lipo-charger at 34 50\\n\"}}}",
        )?;
        defer r_val.~init();
        expect_eq(has(r_val.asSlice(), "\"isError\":false"), true);
        expect_eq(has(r_val.asSlice(), "erc_errors\\\":0"), true);
        expect_eq(has(r_val.asSlice(), "drc_errors\\\":0"), true);

        // 7. tools/call -> eda_audit_si & eda_review_dfm on real CapHost S76 & Voice Puck S31 PCBs
        if (exists("temp/caphost-s76/carrier/board.kicad_pcb")) {
            let r_si = handleMcpJsonRpc(
                alloc,
                "{\"jsonrpc\":\"2.0\",\"id\":5,\"method\":\"tools/call\",\"params\":{\"name\":\"eda_audit_si\",\"arguments\":{\"pcb_path\":\"temp/caphost-s76/carrier/board.kicad_pcb\"}}}",
            )?;
            defer r_si.~init();
            expect_eq(has(r_si.asSlice(), "\"isError\":false"), true);
            expect_eq(has(r_si.asSlice(), "HDMI_TX0_P"), true);
            expect_eq(has(r_si.asSlice(), "power_rails_fail\\\":0"), true);

            let r_rev = handleMcpJsonRpc(
                alloc,
                "{\"jsonrpc\":\"2.0\",\"id\":6,\"method\":\"tools/call\",\"params\":{\"name\":\"eda_review_dfm\",\"arguments\":{\"pcb_path\":\"temp/caphost-s76/carrier/board.kicad_pcb\",\"erc_path\":\"temp/caphost-s76/carrier/real_erc.json\",\"drc_path\":\"temp/caphost-s76/carrier/real_drc.json\"}}}",
            )?;
            defer r_rev.~init();
            expect_eq(has(r_rev.asSlice(), "\"isError\":false"), true);
            expect_eq(has(r_rev.asSlice(), "readiness_score\\\":96"), true);
        }

        // 8. Unknown method -> JSON-RPC -32601
        let r_unk = handleMcpJsonRpc(alloc, "{\"jsonrpc\":\"2.0\",\"id\":99,\"method\":\"unknown/op\"}")?;
        defer r_unk.~init();
        expect_eq(has(r_unk.asSlice(), "-32601"), true);
    }
    expect_eq(gpa.deinit() == .ok, true);
});
