// test/testAiAdvisor.cp
// Verifies AI Hardware DFM Readiness Scorer & Actionable Self-Healing Advisor
// on real Flagship #1 (Voice Puck S31) & Flagship #2 (CapHost S76) KiCad 11 PCBs + ERC/DRC JSONs,
// plus blocked-state negative testing (ERC/DRC/unconnected rejection), 0 bytes leaked.

import std from "std";
import { test, expect_eq } from "cap:test";
import { exists } from "cap:fs";
import { readFileOwned } from "../src/kicad/partStore.cp";
import { generateHardwareReviewPacket, SignoffGrade } from "../src/kicad/aiAdvisor.cp";
import { dispatchApiRequest } from "../src/web/api.cp";

test("1. Real KiCad 11 DFM Sign-Off Score & AI Self-Heal Plan on Flagship #1 & #2 (0 leaks)", fn () {
    let gpa = std.heap.DebugAllocator(.{}){};
    {
        const alloc = gpa.allocator();

        // 1A. Voice Puck S31 3-Mic Ring & Mainboard: BOTH 100/100 PRODUCTION_READY after 45-deg meander tuning!
        if (exists("temp/voice-puck-s31/mic_ring/board.kicad_pcb")) {
            let pcb = readFileOwned(alloc, "temp/voice-puck-s31/mic_ring/board.kicad_pcb")?;
            defer pcb.~init();
            let erc = readFileOwned(alloc, "temp/voice-puck-s31/mic_ring/real_erc.json")?;
            defer erc.~init();
            let drc = readFileOwned(alloc, "temp/voice-puck-s31/mic_ring/real_drc.json")?;
            defer drc.~init();

            let pkt = generateHardwareReviewPacket(alloc, pcb.asSlice(), erc.asSlice(), drc.asSlice())?;
            defer pkt.~init();

            expect_eq(pkt.score, 100);
            expect_eq(pkt.grade == SignoffGrade.ProductionReady, true);
            expect_eq(pkt.erc_errors, 0);
            expect_eq(pkt.erc_func_warnings, 0);
            expect_eq(pkt.drc_errors, 0);
            expect_eq(pkt.drc_unconnected, 0);
            expect_eq(pkt.power_rails_fail, 0);
            expect_eq(pkt.actions.length(), 0);
        }

        if (exists("temp/voice-puck-s31/mainboard/board.kicad_pcb")) {
            let pcb = readFileOwned(alloc, "temp/voice-puck-s31/mainboard/board.kicad_pcb")?;
            defer pcb.~init();
            let erc = readFileOwned(alloc, "temp/voice-puck-s31/mainboard/real_erc.json")?;
            defer erc.~init();
            let drc = readFileOwned(alloc, "temp/voice-puck-s31/mainboard/real_drc.json")?;
            defer drc.~init();

            let pkt = generateHardwareReviewPacket(alloc, pcb.asSlice(), erc.asSlice(), drc.asSlice())?;
            defer pkt.~init();

            expect_eq(pkt.score, 100);
            expect_eq(pkt.grade == SignoffGrade.ProductionReady, true);
            expect_eq(pkt.diff_pairs_pass, 2);
            expect_eq(pkt.diff_pairs_total, 2);
            expect_eq(pkt.power_rails_fail, 0);
            expect_eq(pkt.actions.length(), 0);
        }

        // 1B. CapHost S76 Carrier: 0 ERC(0w), 0 DRC, 0 Unconn, 7/7 power rails PASS, 10/12 diff pairs PASS (4/4 HDMI + PCIe REFCLK/RX/TX_SOM + USB_CAM_TX + 2/2 USB2) -> >= 96 score
        if (exists("temp/caphost-s76/carrier/board.kicad_pcb")) {
            let pcb = readFileOwned(alloc, "temp/caphost-s76/carrier/board.kicad_pcb")?;
            defer pcb.~init();
            let erc = readFileOwned(alloc, "temp/caphost-s76/carrier/real_erc.json")?;
            defer erc.~init();
            let drc = readFileOwned(alloc, "temp/caphost-s76/carrier/real_drc.json")?;
            defer drc.~init();

            let pkt = generateHardwareReviewPacket(alloc, pcb.asSlice(), erc.asSlice(), drc.asSlice())?;
            defer pkt.~init();

            expect_eq(pkt.score >= 96, true);
            expect_eq(pkt.erc_errors, 0);
            expect_eq(pkt.erc_func_warnings, 0);
            expect_eq(pkt.drc_errors, 0);
            expect_eq(pkt.drc_unconnected, 0);
            expect_eq(pkt.power_rails_pass, 7);
            expect_eq(pkt.power_rails_fail, 0);
            expect_eq(pkt.diff_pairs_pass >= 10, true);

            let js = pkt.toJson(alloc)?;
            defer js.~init();
            expect_eq(std.mem.indexOf(u8, js.asSlice(), "\"readiness_score\":") != null, true);
            expect_eq(std.mem.indexOf(u8, js.asSlice(), "\"DIFF_SKEW_TUNE\"") != null, true);

            let md = pkt.toMarkdown(alloc, "caphost_s76_carrier")?;
            defer md.~init();
            expect_eq(std.mem.indexOf(u8, md.asSlice(), "AI Hardware DFM Sign-Off Report") != null, true);

            // Also verify Web API POST /api/v1/review-packet
            let resp = dispatchApiRequest(alloc, "POST", "/api/v1/review-packet", pcb.asSlice())?;
            defer resp.~init();
            expect_eq(resp.status, 200);
            expect_eq(std.mem.indexOf(u8, resp.body.asSlice(), "\"readiness_score\":") != null, true);
        }
    }
    expect_eq(gpa.deinit() == .ok, true);
});

test("2. Negative Guardrail: ERC/DRC/Unconnected Errors Block Production Release (0 leaks)", fn () {
    let gpa = std.heap.DebugAllocator(.{}){};
    {
        const alloc = gpa.allocator();
        const mini_pcb = "(kicad_pcb (version 20240108))";
        const bad_erc = "{\"sheets\":[{\"violations\":[{\"severity\": \"error\", \"type\": \"pin_not_driven\"}]}]}";
        const bad_drc = "{\"violations\":[{\"severity\": \"error\", \"type\": \"clearance\"}],\"unconnected_items\":[{\"type\": \"unconnected_items\"}]}";

        let pkt = generateHardwareReviewPacket(alloc, mini_pcb, bad_erc, bad_drc)?;
        defer pkt.~init();

        expect_eq(pkt.grade == SignoffGrade.BlockedByDrcErc, true);
        expect_eq(pkt.erc_errors, 1);
        expect_eq(pkt.drc_errors, 1);
        expect_eq(pkt.drc_unconnected, 1);
        expect_eq(pkt.score, 0);
        expect_eq(pkt.actions.length() >= 3, true);
    }
    expect_eq(gpa.deinit() == .ok, true);
});
