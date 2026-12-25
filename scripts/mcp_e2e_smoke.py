#!/usr/bin/env python3
"""CapEDA Live Stdio MCP (JSON-RPC 2.0) 21-Tool End-to-End Integration Smoke Test.

Spawns the real compiled `./bin/capeda mcp` binary over stdin/stdout pipes and exercises
the full MCP lifecycle + all hardware engineering tools against real flagship designs.
"""

import json
import subprocess
import sys
import time
from pathlib import Path

ROOT = Path("/data/dev/capeda")
BIN = ROOT / "bin" / "capeda"


def rpc(proc, req_id, method, params=None):
    payload = {"jsonrpc": "2.0", "method": method}
    if req_id is not None:
        payload["id"] = req_id
    if params is not None:
        payload["params"] = params
    line = json.dumps(payload, separators=(",", ":")) + "\n"
    t0 = time.perf_counter()
    proc.stdin.write(line)
    proc.stdin.flush()
    if req_id is None:
        return None, 0.0
    raw = proc.stdout.readline()
    ms = (time.perf_counter() - t0) * 1000.0
    if not raw:
        raise RuntimeError(f"EOF from capeda mcp on method={method}")
    return json.loads(raw), ms


def main() -> int:
    if not BIN.exists():
        print(f"[FAIL] Binary missing: {BIN}", file=sys.stderr)
        return 1

    s31_dsl = (ROOT / "oss/examples/voice-puck-s31/voice_puck_main.ceda").read_text(encoding="utf-8")
    mic_dsl = (ROOT / "oss/examples/voice-puck-s31/voice_puck_mic.ceda").read_text(encoding="utf-8")
    host_dsl = (ROOT / "oss/examples/caphost-s76/caphost_s76_carrier.ceda").read_text(encoding="utf-8")

    proc = subprocess.Popen(
        [str(BIN), "mcp"],
        cwd=str(ROOT),
        stdin=subprocess.PIPE,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        text=True,
        bufsize=1,
    )

    try:
        r_init, ms = rpc(proc, 1, "initialize", {})
        assert r_init["result"]["protocolVersion"] == "2024-11-05"
        assert r_init["result"]["serverInfo"]["name"] == "capeda-mcp"
        print(f"  [OK] initialize ({ms:.1f} ms) -> {r_init['result']['serverInfo']}")

        rpc(proc, None, "notifications/initialized", {})
        r_ping, ms = rpc(proc, "p1", "ping", {})
        assert r_ping["id"] == "p1"
        print(f"  [OK] ping ({ms:.1f} ms)")

        r_list, ms = rpc(proc, 2, "tools/list", {})
        tools = [t["name"] for t in r_list["result"]["tools"]]
        assert len(tools) == 60, f"Expected 60 MCP tools, got {len(tools)}: {tools}"
        print(f"  [OK] tools/list ({ms:.1f} ms) -> {len(tools)} live tools verified")

        calls = [
            ("eda_list_blocks", {}),
            ("eda_check_block_deps", {"dsl": host_dsl}),
            ("eda_validate_dsl", {"dsl": s31_dsl}),
            ("eda_synthesize_ceda", {"prompt": "做一个 RK3576 无风扇迷你 AI 主机带 HDMI 和 NVMe"}),
            ("eda_thermal_budget", {"dsl": host_dsl}),
            ("eda_impedance_stackup", {"stackup": "JLC04161H-3313"}),
            ("eda_bom_audit", {"dsl": host_dsl}),
            ("eda_enclosure_fit", {"dsl": host_dsl}),
            ("eda_bringup_plan", {"dsl": host_dsl}),
            ("eda_export_firmware", {"dsl": host_dsl}),
            ("eda_emc_precheck", {"dsl": host_dsl}),
            ("eda_bom_alternates", {"dsl": host_dsl}),
            ("eda_panelize_smt", {"dsl": host_dsl}),
            ("eda_generate_rfq", {"dsl": host_dsl}),
            ("eda_test_fixture", {"dsl": host_dsl}),
            ("eda_audit_harness", {"dsl_a": s31_dsl, "dsl_b": mic_dsl}),
            ("eda_reliability_mtbf", {"dsl": host_dsl}),
            ("eda_compliance_pack", {"dsl": host_dsl}),
            ("eda_audit_pdn", {"dsl": host_dsl}),
            ("eda_reflow_profile", {"dsl": mic_dsl}),
            ("eda_weight_logistics", {"dsl": host_dsl}),
            ("eda_battery_life", {"dsl": host_dsl}),
            ("eda_executive_dossier", {"dsl": host_dsl}),
            ("eda_diag_script", {"dsl": host_dsl}),
            ("eda_export_ibom", {"dsl": host_dsl}),
            ("eda_spice_check", {"dsl": host_dsl}),
            ("eda_silk_audit", {"dsl": host_dsl}),
            ("eda_datasheet_md", {"dsl": host_dsl}),
            ("eda_thermal_map", {"dsl": host_dsl}),
            ("eda_cable_bom", {"dsl": host_dsl}),
            ("eda_init_ci", {"dsl": host_dsl}),
            ("eda_cost_optimizer", {"dsl": host_dsl}),
            ("eda_rf_link", {"dsl": host_dsl}),
            ("eda_factory_labels", {"dsl": host_dsl}),
            ("eda_mech_bom", {"dsl": host_dsl}),
            ("eda_esd_clearance", {"dsl": host_dsl}),
            ("eda_release_notes", {"dsl": host_dsl}),
            ("eda_power_modes", {"dsl": host_dsl}),
            ("eda_kit_finance", {"dsl": host_dsl}),
            ("eda_firmware_scaffold", {"dsl": host_dsl}),
            ("eda_repair_guide", {"dsl": host_dsl}),
            ("eda_full_audit_scorecard", {"dsl": host_dsl}),
            ("eda_system_bom", {"dsl_a": s31_dsl, "dsl_b": mic_dsl}),
            ("eda_stackup_compare", {"dsl": host_dsl}),
            ("eda_smt_coverage", {"dsl": host_dsl}),
            ("eda_rule_check", {"dsl": host_dsl}),
            ("eda_learn_human_fix", {"before_dsl": "board \"d\" 68 54 2\nuse @eda/esp32-s3-core at 34 14\n", "after_dsl": "board \"d\" 68 54 4\nuse @eda/esp32-s3-core at 34 14\nuse @eda/typec-lipo-charger at 34 49\ngpio PIN_LED 2 STATUS_LED\n", "note": "e2e smoke"}),
            ("eda_auto_fix_ceda", {"dsl": "board \"d\" 68 54 2\nuse @eda/esp32-s3-core at 34 14\n"}),
            ("eda_pitfall_guide", {"domain": ""}),
            ("eda_diff_eco", {"base_dsl": s31_dsl, "head_dsl": host_dsl}),
        ]

        if (ROOT / "temp/caphost-s76/carrier/board.kicad_pcb").exists():
            calls.extend([
                ("eda_audit_si", {"pcb_path": "temp/caphost-s76/carrier/board.kicad_pcb"}),
                (
                    "eda_review_dfm",
                    {
                        "pcb_path": "temp/caphost-s76/carrier/board.kicad_pcb",
                        "erc_path": "temp/caphost-s76/carrier/real_erc.json",
                        "drc_path": "temp/caphost-s76/carrier/real_drc.json",
                    },
                ),
                (
                    "eda_export_svg",
                    {
                        "pcb_path": "temp/caphost-s76/carrier/board.kicad_pcb",
                        "out_svg": "temp/mcp_e2e_caphost.svg",
                    },
                ),
                ("eda_pcb_rule_audit", {"pcb_path": "temp/caphost-s76/carrier/board.kicad_pcb"}),
                ("eda_geom_audit", {"pcb_path": "temp/caphost-s76/carrier/board.kicad_pcb"}),
            ])

        if (ROOT / "temp/verify-bundle-cli/MANUFACTURING_MANIFEST.json").exists():
            calls.append(("eda_verify_bundle", {"bundle_dir": "temp/verify-bundle-cli"}))
        if (ROOT / "temp/test-jlc-preflight-m1/MANUFACTURING_MANIFEST.json").exists():
            calls.append(("eda_jlc_preflight", {"bundle_dir": "temp/test-jlc-preflight-m1"}))
        if (ROOT / "temp/capsense-p1-e2e/gerbers/board-F_Cu.gtl").exists():
            calls.append(("eda_gerber_audit", {"gerber_dir": "temp/capsense-p1-e2e/gerbers"}))

        rid = 10
        for name, args in calls:
            res, cms = rpc(proc, rid, "tools/call", {"name": name, "arguments": args})
            rid += 1
            assert "result" in res, f"Tool {name} failed: {res}"
            assert res["result"]["isError"] is False, f"Tool {name} returned isError=true: {res}"
            txt = res["result"]["content"][0]["text"]
            assert len(txt) > 10, f"Tool {name} returned empty payload"
            print(f"  [OK] {name:<24} ({cms:5.1f} ms) -> {len(txt)} bytes")

        print(f"\n[MCP E2E PASS] {len(calls)} live JSON-RPC 2.0 tool calls succeeded over stdio (catalog=60 tools).")
        return 0
    finally:
        proc.stdin.close()
        proc.wait(timeout=5)


if __name__ == "__main__":
    sys.exit(main())
