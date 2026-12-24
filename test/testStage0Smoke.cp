// Stage 0 Smoke Test for CapEDA bootstrap models (Strict-RAII, zero manual heap).

import { test, expect_eq } from "cap:test";
import {
    CAPEDA_VERSION,
    CAPEDA_DOMAIN,
    HardwareLicense,
    ReviewTier,
    BoardSpec,
    hardwareLicenseId,
    isOpenHardware,
    classifyReviewTier,
    reviewPriceCnyCents,
    estimateGroupBuy,
    defaultEsp32VoiceBoxSpec,
} from "../src/main.cp";

fn eqStr(a: string, b: string): bool {
    if (a.len != b.len) return false;
    let i: usize = 0;
    while (i < a.len) : (i += 1) {
        if (a[i] != b[i]) return false;
    }
    return true;
}

fn main() {
    test("1. CapEDA metadata & OSHWA hardware license presets", () => {
        expect_eq(eqStr(CAPEDA_VERSION, "0.1.0-stage0"), true);
        expect_eq(eqStr(CAPEDA_DOMAIN, "eda.capdux.app"), true);
        expect_eq(eqStr(hardwareLicenseId(HardwareLicense.CernOhlP), "CERN-OHL-P-2.0"), true);
        expect_eq(eqStr(hardwareLicenseId(HardwareLicense.CernOhlW), "CERN-OHL-W-2.0"), true);
        expect_eq(eqStr(hardwareLicenseId(HardwareLicense.CernOhlS), "CERN-OHL-S-2.0"), true);
        expect_eq(eqStr(hardwareLicenseId(HardwareLicense.CcByNcSa), "CC-BY-NC-SA-4.0"), true);
        expect_eq(isOpenHardware(HardwareLicense.CernOhlW), true);
        expect_eq(isOpenHardware(HardwareLicense.PrivateCorp), false);
    });

    test("2. Expert design review tier classification & pricing", () => {
        const simple = BoardSpec{
            name: "led-blinker",
            layers: 2,
            component_count: 18,
            has_rf_antenna: false,
            unit_bom_cents: 800,
            setup_nre_cents: 12000,
            enclosure_unit_cents: 1000,
        };
        expect_eq(classifyReviewTier(simple) == ReviewTier.Standard2Layer, true);
        expect_eq(reviewPriceCnyCents(ReviewTier.Standard2Layer), 19900);

        const voice_box = defaultEsp32VoiceBoxSpec();
        expect_eq(classifyReviewTier(voice_box) == ReviewTier.Advanced4Layer, true);
        expect_eq(reviewPriceCnyCents(ReviewTier.Advanced4Layer), 49900);

        const rf6 = BoardSpec{
            name: "fpga-sdr",
            layers: 6,
            component_count: 420,
            has_rf_antenna: true,
            unit_bom_cents: 35000,
            setup_nre_cents: 80000,
            enclosure_unit_cents: 12000,
        };
        expect_eq(classifyReviewTier(rf6) == ReviewTier.HighSpeedRf, true);
        expect_eq(reviewPriceCnyCents(ReviewTier.HighSpeedRf), 99900);
    });

    test("3. ESP32-S3 Voice Box Group Buy tiered cost savings", () => {
        const spec = defaultEsp32VoiceBoxSpec();
        const q1 = estimateGroupBuy(spec, 1, 0);
        const q20 = estimateGroupBuy(spec, 20, 1500);
        const q100 = estimateGroupBuy(spec, 100, 1500);
        const q500 = estimateGroupBuy(spec, 500, 1500);

        // Qty 1 baseline = 4200 + 26000 + 4500 = 34700 cents (¥347)
        expect_eq(q1.unit_total_cents, 34700);
        expect_eq(q1.savings_pct, 0);

        // Higher batch volumes yield strictly lower unit cost & >70% savings at 100+ units
        expect_eq(q20.unit_total_cents < q1.unit_total_cents, true);
        expect_eq(q100.unit_total_cents < q20.unit_total_cents, true);
        expect_eq(q500.unit_total_cents < q100.unit_total_cents, true);
        expect_eq(q100.savings_pct >= 70, true);
    });
}
