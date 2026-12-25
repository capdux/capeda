// test/testSiAuditAndCli.cp
// Verifies High-Speed SI / Differential Pair Skew / IPC-2152 Power Rail Auditor
// on real KiCad 11 routed PCBs (Flagship #1 Voice Puck S31 & Flagship #2 CapHost S76)
// and verifies Turnkey JLCPCB Manufacturing Packager + SHA-256 Manifest with 0 bytes leaked.

import std from "std";
import { test, expect_eq } from "cap:test";
import { exists } from "cap:fs";
import { readFileOwned } from "../src/kicad/partStore.cp";
import { auditKicadPcbSi } from "../src/kicad/siAudit.cp";
import { packageCedaTurnkey } from "../src/mfg/packager.cp";

test("1. Real KiCad 11 SI/Diff-Pair/IPC-2152 Audit across Flagship #1 & #2 PCBs (0 leaks)", fn () {
    let gpa = std.heap.DebugAllocator(.{}){};
    {
        const alloc = gpa.allocator();

        // 1A. Audit real Flagship #2 CapHost S76 Pocket 76x76mm 4L Carrier PCB
        if (exists("temp/caphost-s76/carrier/board.kicad_pcb")) {
            let pcb = readFileOwned(alloc, "temp/caphost-s76/carrier/board.kicad_pcb")?;
            defer pcb.~init();

            let rep = auditKicadPcbSi(alloc, pcb.asSlice())?;
            defer rep.~init();

            expect_eq(rep.total_segments >= 1000, true);
            expect_eq(rep.total_vias >= 200, true);
            expect_eq(rep.filled_zone_polygons >= 1, true);
            // Must detect all high-speed diff pairs (HDMI 4 lanes + PCIe 3 pairs + USB3 HUB/CAM + USB2)
            expect_eq(rep.diff_pairs.length() >= 10, true);
            // Every IPC-2152 power rail must pass width check (0 fails)
            expect_eq(rep.power_rails_pass >= 6, true);
            expect_eq(rep.power_rails_fail, 0);

            let js = rep.toJson(alloc)?;
            defer js.~init();
            expect_eq(std.mem.indexOf(u8, js.asSlice(), "\"HDMI_TX0_P\"") != null, true);
            expect_eq(std.mem.indexOf(u8, js.asSlice(), "\"PCIE_TX_P\"") != null, true);
            expect_eq(std.mem.indexOf(u8, js.asSlice(), "\"USB_HUB_TX_P\"") != null, true);

            let md = rep.toMarkdown(alloc, "caphost_s76_carrier")?;
            defer md.~init();
            expect_eq(std.mem.indexOf(u8, md.asSlice(), "## Differential Pair Length & Skew") != null, true);
            expect_eq(std.mem.indexOf(u8, md.asSlice(), "## Power Rail Width Compliance") != null, true);
        }

        // 1B. Audit real Flagship #1 Voice Puck S31 Circular Mainboard PCB
        if (exists("temp/voice-puck-s31/mainboard/board.kicad_pcb")) {
            let pcb = readFileOwned(alloc, "temp/voice-puck-s31/mainboard/board.kicad_pcb")?;
            defer pcb.~init();

            let rep = auditKicadPcbSi(alloc, pcb.asSlice())?;
            defer rep.~init();

            expect_eq(rep.total_segments >= 600, true);
            expect_eq(rep.filled_zone_polygons >= 1, true);
            expect_eq(rep.diff_pairs.length() >= 2, true); // USB_DP/DM + SPK_P/N
            expect_eq(rep.power_rails_fail, 0);
        }
    }
    expect_eq(gpa.deinit() == .ok, true);
});

test("2. Turnkey JLCPCB Manufacturing Packager + SHA-256 Manifest E2E (0 leaks)", fn () {
    let gpa = std.heap.DebugAllocator(.{}){};
    {
        const alloc = gpa.allocator();

        const out_dir = "temp/turnkey-voice-puck-mic";
        const res = packageCedaTurnkey(alloc, "oss/examples/voice-puck-s31/voice_puck_mic.ceda", out_dir)?;
        expect_eq(res.component_count >= 25, true);
        expect_eq(res.erc_errors, 0);
        expect_eq(res.erc_functional_warnings, 0);
        expect_eq(res.drc_errors, 0);
        expect_eq(res.drc_unconnected, 0);
        expect_eq(res.power_rails_fail, 0);
        expect_eq(res.total_segments >= 200, true);

        expect_eq(exists("temp/turnkey-voice-puck-mic/MANUFACTURING_MANIFEST.json"), true);
        expect_eq(exists("temp/turnkey-voice-puck-mic/SI_AUDIT.md"), true);
        expect_eq(exists("temp/turnkey-voice-puck-mic/si_audit.json"), true);
        expect_eq(exists("temp/turnkey-voice-puck-mic/bom.csv"), true);
        expect_eq(exists("temp/turnkey-voice-puck-mic/cpl.csv"), true);
        expect_eq(exists("temp/turnkey-voice-puck-mic/board_pins.h"), true);

        let man = readFileOwned(alloc, "temp/turnkey-voice-puck-mic/MANUFACTURING_MANIFEST.json")?;
        defer man.~init();
        expect_eq(std.mem.indexOf(u8, man.asSlice(), "\"sha256\":") != null, true);
        expect_eq(std.mem.indexOf(u8, man.asSlice(), "\"erc_functional_warnings\":0") != null, true);
    }
    expect_eq(gpa.deinit() == .ok, true);
});
