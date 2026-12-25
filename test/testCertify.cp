// test/testCertify.cp
// Verifies the Unified 6-Dimension Production Hardware Certification Engine (`capeda certify`)
// end-to-end on real Flagship #1 (Voice Puck S31 3-Mic Ring -> 6/6 gates, 100/100 CERTIFIED_FOR_PRODUCTION)
// with real headless KiCad 11 ERC/DRC/Gerber, Thermal, BOM/LCSC & Mechanical Fit (0 bytes leaked).

import std from "std";
import { test, expect_eq } from "cap:test";
import { exists } from "cap:fs";
import { readFileOwned } from "../src/kicad/partStore.cp";
import { certifyCedaProduction, CertStatus } from "../src/mfg/certify.cp";

test("1. Unified 6-Dimension Production Certification on Voice Puck S31 -> 6/6 Gates & 100/100 (0 leaks)", fn () {
    let gpa = std.heap.DebugAllocator(.{}){};
    {
        const alloc = gpa.allocator();
        const cert = certifyCedaProduction(alloc, "oss/examples/voice-puck-s31/voice_puck_mic.ceda", "temp/cert-voice-puck-mic")?;

        expect_eq(cert.status == CertStatus.CertifiedForProduction, true);
        expect_eq(cert.gates_passed, 6);
        expect_eq(cert.gates_total, 6);
        expect_eq(cert.dfm_score, 100);
        expect_eq(cert.erc_errors, 0);
        expect_eq(cert.erc_func_warnings, 0);
        expect_eq(cert.drc_errors, 0);
        expect_eq(cert.drc_unconnected, 0);
        expect_eq(cert.thermal_pass, true);
        expect_eq(cert.power_margin_pass, true);
        expect_eq(cert.lcsc_bom_pass, true);
        expect_eq(cert.mechanical_fit_pass, true);

        expect_eq(exists("temp/cert-voice-puck-mic/certification.json"), true);
        expect_eq(exists("temp/cert-voice-puck-mic/CERTIFICATION_REPORT.md"), true);

        let md = readFileOwned(alloc, "temp/cert-voice-puck-mic/CERTIFICATION_REPORT.md")?;
        defer md.~init();
        expect_eq(std.mem.indexOf(u8, md.asSlice(), "CERTIFIED_FOR_PRODUCTION") != null, true);
        expect_eq(std.mem.indexOf(u8, md.asSlice(), "6 / 6 Industrial Gates PASSED") != null, true);
    }
    expect_eq(gpa.deinit() == .ok, true);
});
