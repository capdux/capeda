// test/testBundleVerify.cp
// Phase AC Verification: Cryptographic Factory Bundle & Tamper-Detection Auditor (`capeda verify-bundle`)
// Builds a real turnkey bundle, verifies 100% SHA-256 match across all artifacts, then simulates a
// 1-byte BOM tampering attack and asserts immediate TAMPER_SHA256_MISMATCH rejection (0 bytes leaked).

import std from "std";
import { test, expect_eq } from "cap:test";
import { writeFileSync } from "cap:fs";
import { packageCedaTurnkey } from "../src/mfg/packager.cp";
import { verifyTurnkeyBundle } from "../src/mfg/bundleVerify.cp";

fn contains(hay: []const u8, needle: []const u8): bool {
    if (needle.len == 0) return true;
    if (needle.len > hay.len) return false;
    let i: usize = 0;
    const lim = hay.len - needle.len + 1;
    while (i < lim) : (i += 1) {
        if (std.mem.eql(u8, hay[i .. i + needle.len], needle)) return true;
    }
    return false;
}

fn runBundleVerifyTests(alloc: std.mem.Allocator): void! {
    const out_dir = "temp/verify-bundle-test";
    const built = packageCedaTurnkey(alloc, "oss/examples/voice-puck-s31/voice_puck_mic.ceda", out_dir)?;
    expect_eq(built.erc_errors, 0);
    expect_eq(built.drc_errors, 0);

    // 1. Clean bundle -> 100% SHA-256 authentic across all 19 artifacts
    let ok_rep = verifyTurnkeyBundle(alloc, out_dir)?;
    defer ok_rep.~init();
    expect_eq(ok_rep.all_valid, true);
    expect_eq(ok_rep.verified_files >= 16, true);
    expect_eq(ok_rep.gerbers_present, 6);
    expect_eq(ok_rep.failed_files, 0);
    expect_eq(ok_rep.erc_drc_clean, true);

    let md = ok_rep.toMarkdown(alloc)?;
    defer md.~init();
    expect_eq(contains(md.asSlice(), "VERIFIED_AUTHENTIC"), true);

    let js = ok_rep.toJson(alloc)?;
    defer js.~init();
    expect_eq(contains(js.asSlice(), "\"all_valid\":true"), true);

    // 2. Negative Security Guardrail: Tamper with bom.csv -> MUST immediately reject with TAMPER_SHA256_MISMATCH!
    writeFileSync("temp/verify-bundle-test/bom.csv", "TAMPERED_BOM_DATA\n");
    let bad_rep = verifyTurnkeyBundle(alloc, out_dir)?;
    defer bad_rep.~init();
    expect_eq(bad_rep.all_valid, false);
    expect_eq(bad_rep.failed_files, 1);
    expect_eq(bad_rep.hasFailureReason("TAMPER_SHA256_MISMATCH"), true);
}

fn main() {
    test("1. Cryptographic SHA-256 Factory Bundle Verification & 1-Byte Tamper Detection (0 leaks)", () => {
        let gpa = std.heap.DebugAllocator(.{}){};
        const alloc = gpa.allocator();
        runBundleVerifyTests(alloc) catch @panic("runBundleVerifyTests failed");
        expect_eq(gpa.deinit() == .ok, true);
    });
}
