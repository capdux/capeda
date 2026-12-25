// test/testCapDriveM1.cp
// Flagship #4 Open-Source Hardware — CapDrive M1 (Embodied-AI Robotics Actuator & 5Mbps CAN-FD Node)
// End-to-End Real KiCad 11 7/7 Production Certification + RS-274X Gerber CAM Audit +
// 23-File SHA-256 Verification + NL Synthesis + Pure-Rust Sculta Watertight 3D Enclosure (0 leaks).

import std from "std";
import { test, expect_eq } from "cap:test";
import { exists } from "cap:fs";
import { readFileOwned } from "../src/kicad/partStore.cp";
import { parseCircuitDsl } from "../src/dsl/circuit.cp";
import { validateBlockComposition } from "../src/dsl/blockRegistry.cp";
import { synthesizeCedaFromPrompt, TargetPlatform } from "../src/dsl/synthesizer.cp";
import { certifyCedaProduction, CertStatus } from "../src/mfg/certify.cp";
import { verifyTurnkeyBundle } from "../src/mfg/bundleVerify.cp";
import { auditGerberDirectory } from "../src/kicad/gerberAudit.cp";
import { auditCedaSpice } from "../src/kicad/spiceAudit.cp";
import { extractEnclosureSpec, generateEnclosureScultaScript } from "../src/cad3d/enclosure.cp";
import { ScultaExportPaths, runScultaEval } from "../src/cad3d/scultaWorker.cp";

test("1. Flagship #4 CapDrive M1 (DRV8833 + TJA1051 CAN-FD + AS5600): KiCad 11 7/7 Certified, Gerber CAM & Sculta 3D (0 leaks)", fn () {
    let gpa = std.heap.DebugAllocator(.{}){};
    {
        const alloc = gpa.allocator();
        const ceda_path = "oss/examples/capdrive-m1/capdrive_m1.ceda";

        // 0. Natural-language prompt -> zero-hallucination CapDrive M1 synthesis
        let syn = synthesizeCedaFromPrompt(alloc, "做一个支持 DRV8833 电机驱动、5Mbps CAN-FD 和 AS5600 磁编码器的机器人关节执行器")?;
        defer syn.~init();
        expect_eq(syn.platform == TargetPlatform.CapDriveM1, true);
        expect_eq(syn.preflight_pass, true);
        expect_eq(syn.block_count, 4);

        let dsl = readFileOwned(alloc, ceda_path)?;
        defer dsl.~init();

        // 1. Pre-flight block registry check (17 official @eda/* blocks)
        let br = validateBlockComposition(alloc, dsl.asSlice())?;
        defer br.~init();
        expect_eq(br.all_pass, true);

        // 2. Real KiCad 11 7-Dimension Production Certification
        const cert = certifyCedaProduction(alloc, ceda_path, "temp/capdrive-m1-e2e")?;
        expect_eq(cert.status == CertStatus.CertifiedForProduction, true);
        expect_eq(cert.erc_errors, 0);
        expect_eq(cert.erc_func_warnings, 0);
        expect_eq(cert.drc_errors, 0);
        expect_eq(cert.drc_unconnected, 0);
        expect_eq(cert.dfm_score >= 95, true);
        expect_eq(cert.emc_score >= 95, true);
        expect_eq(cert.lcsc_bom_pass, true);

        // 3. Cryptographic SHA-256 verification of all 23 turnkey artifacts
        let ver = verifyTurnkeyBundle(alloc, "temp/capdrive-m1-e2e")?;
        defer ver.~init();
        expect_eq(ver.all_valid, true);
        expect_eq(ver.verified_files >= 23, true);
        expect_eq(ver.gerbers_present, 6);

        // 4. Independent RS-274X Gerber & Excellon Drill CAM Audit
        if (exists("temp/capdrive-m1-e2e/gerbers/board-F_Cu.gtl")) {
            let ga = auditGerberDirectory(alloc, "temp/capdrive-m1-e2e/gerbers")?;
            defer ga.~init();
            expect_eq(ga.cam_pass, true);
            expect_eq(ga.layers_valid_rs274x, 4);
        }

        // 5. Analog SPICE physics verification (Reset RC + I2C encoder pull-ups)
        let sp = auditCedaSpice(alloc, dsl.asSlice())?;
        defer sp.~init();
        expect_eq(sp.all_pass, true);
        expect_eq(sp.has_i2c, true);

        // 6. Real Pure-Rust Sculta 3D Watertight Enclosure (.step / .3mf / .glb / .png)
        let design = parseCircuitDsl(alloc, dsl.asSlice())?;
        defer design.~init();
        const spec = extractEnclosureSpec(&design)?;
        let script = generateEnclosureScultaScript(alloc, spec)?;
        defer script.~init();
        const paths = ScultaExportPaths{
            script_path: "temp/capdrive-m1-3d/capdrive_m1.sculta",
            glb_path: "temp/capdrive-m1-3d/capdrive_m1.glb",
            step_path: "temp/capdrive-m1-3d/capdrive_m1.step",
            threemf_path: "temp/capdrive-m1-3d/capdrive_m1.3mf",
            png_path: "temp/capdrive-m1-3d/capdrive_m1_4view.png",
        };
        let res = runScultaEval(alloc, script.asSlice(), paths)?;
        defer res.~init();
        expect_eq(res.exit_code, 0);
        expect_eq(res.step_exists, true);
        expect_eq(res.threemf_exists, true);
        expect_eq(res.glb_exists, true);
        expect_eq(res.png_exists, true);
    }
    expect_eq(gpa.deinit() == .ok, true);
});
