// CapEDA Stage 0 Bootstrap — Core Metadata, License Policy, Review Tiers & Group Buy Estimator.
// Strict-RAII compliant (zero raw manual heap allocations).

import { println } from "cap:io";

pub const CAPEDA_VERSION: string = "0.1.0-stage0";
pub const CAPEDA_DOMAIN: string = "eda.capdux.app";

/// Open-source / private hardware licensing presets (OSHWA & CapEDA dual-track policy).
pub enum HardwareLicense {
    CernOhlP,     // CERN-OHL-P-2.0 (Permissive, ~MIT)
    CernOhlW,     // CERN-OHL-W-2.0 (Weakly Reciprocal, ~LGPL — recommended for @eda/* blocks)
    CernOhlS,     // CERN-OHL-S-2.0 (Strongly Reciprocal, ~GPL)
    CcByNcSa,     // CC-BY-NC-SA-4.0 (Non-Commercial Open Hardware + Paid Commercial License)
    PrivateCorp,  // Private commercial repo / registry package
}

pub enum ReviewTier {
    Standard2Layer, // 2-layer, <= 100 parts
    Advanced4Layer, // 4-layer, <= 300 parts
    HighSpeedRf,    // 6+ layers or complex RF / high-speed differential designs
}

pub struct BoardSpec {
    name: string,
    layers: u8,
    component_count: u32,
    has_rf_antenna: bool,
    unit_bom_cents: u32,       // Single-unit component BOM cost in CNY cents
    setup_nre_cents: u32,      // Fixed SMT stencil + setup + engineering NRE in CNY cents
    enclosure_unit_cents: u32, // Enclosure 3D print / molding amortized cost per unit
}

pub struct GroupBuyQuote {
    batch_size: u32,
    unit_total_cents: u32,
    creator_royalty_cents: u32,
    savings_pct: u32,
}

pub fn hardwareLicenseId(lic: HardwareLicense): string {
    return switch (lic) {
        HardwareLicense.CernOhlP => "CERN-OHL-P-2.0",
        HardwareLicense.CernOhlW => "CERN-OHL-W-2.0",
        HardwareLicense.CernOhlS => "CERN-OHL-S-2.0",
        HardwareLicense.CcByNcSa => "CC-BY-NC-SA-4.0",
        HardwareLicense.PrivateCorp => "PROPRIETARY-PRIVATE",
    };
}

pub fn isOpenHardware(lic: HardwareLicense): bool {
    return lic != HardwareLicense.PrivateCorp;
}

pub fn classifyReviewTier(spec: BoardSpec): ReviewTier {
    if (spec.layers >= 6 || (spec.layers >= 4 && spec.component_count > 300)) {
        return ReviewTier.HighSpeedRf;
    }
    if (spec.layers >= 4 || spec.component_count > 100 || spec.has_rf_antenna) {
        return ReviewTier.Advanced4Layer;
    }
    return ReviewTier.Standard2Layer;
}

/// Returns recommended expert design review price in CNY cents.
pub fn reviewPriceCnyCents(tier: ReviewTier): u32 {
    return switch (tier) {
        ReviewTier.Standard2Layer => 19900, // ¥199
        ReviewTier.Advanced4Layer => 49900, // ¥499
        ReviewTier.HighSpeedRf => 99900,    // ¥999
    };
}

/// Estimates tiered Group Buy unit cost (CNY cents) with volume BOM/enclosure discount & amortized NRE.
pub fn estimateGroupBuy(spec: BoardSpec, batch_size: u32, creator_royalty_cents: u32): GroupBuyQuote {
    const qty: u32 = if (batch_size == 0) 1 else batch_size;

    // Single-unit baseline (100% NRE + 100% BOM + 100% enclosure)
    const single_unit = spec.unit_bom_cents + spec.setup_nre_cents + spec.enclosure_unit_cents;

    // Volume discount factors (percent of baseline)
    let bom_pct: u32 = 100;
    let enc_pct: u32 = 100;
    if (qty >= 500) {
        bom_pct = 55;
        enc_pct = 25;
    } else if (qty >= 100) {
        bom_pct = 70;
        enc_pct = 45;
    } else if (qty >= 20) {
        bom_pct = 85;
        enc_pct = 70;
    }

    const discounted_bom = (spec.unit_bom_cents * bom_pct) / 100;
    const discounted_enc = (spec.enclosure_unit_cents * enc_pct) / 100;
    const amortized_nre = (spec.setup_nre_cents + qty - 1) / qty;
    const unit_total = discounted_bom + discounted_enc + amortized_nre + creator_royalty_cents;

    let savings_pct: u32 = 0;
    if (single_unit > unit_total && single_unit > 0) {
        savings_pct = ((single_unit - unit_total) * 100) / single_unit;
    }

    return GroupBuyQuote{
        batch_size: qty,
        unit_total_cents: unit_total,
        creator_royalty_cents: creator_royalty_cents,
        savings_pct: savings_pct,
    };
}

pub fn defaultEsp32VoiceBoxSpec(): BoardSpec {
    return BoardSpec{
        name: "esp32-s3-voice-box",
        layers: 4,
        component_count: 86,
        has_rf_antenna: true,
        unit_bom_cents: 4200,       // ¥42 BOM at qty=1
        setup_nre_cents: 26000,     // ¥260 SMT engineering + stencil + setup
        enclosure_unit_cents: 4500, // ¥45 single 3D-printed shell
    };
}

fn main() {
    const spec = defaultEsp32VoiceBoxSpec();
    const tier = classifyReviewTier(spec);
    const review_fee = reviewPriceCnyCents(tier);
    const q100 = estimateGroupBuy(spec, 100, 1500);

    println("CapEDA v" + CAPEDA_VERSION + " (" + CAPEDA_DOMAIN + ")");
    println("Target #1: " + spec.name);
    println("Recommended Block License: " + hardwareLicenseId(HardwareLicense.CernOhlW));
    * = review_fee;
    * = q100;
}
