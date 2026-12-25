// src/rules/pcbDiffLearner.cp
// Human-in-the-Loop Self-Evolution Diff Learner (`capeda learn-fix`).
// Absorbs real hardware engineering fixes uploaded by human reviewers in EITHER format:
//   1. DSL-level fix: `(before.ceda, after.ceda)` — detects added 4L stackup, antenna keepout,
//      5.1k CC1/CC2, ESD/TVS diodes, 120R bus termination, 10k pull-ups/downs, bulk caps, I2C pull-ups.
//   2. KiCad PCB-level fix: `(before.kicad_pcb, after.kicad_pcb)` — detects widened IPC-2152 power traces,
//      reduced differential skew, added GND/thermal stitching vias & added In1.Cu solid GND copper zones!
// Automatically distills quantitative engineering fixes into structured `LearnedRule` entries and
// persists/promotes them in `learned_rules.jsonl` (`CANDIDATE -> VERIFIED -> MANDATORY_GATE`).
// 100% Strict-RAII compliant (zero raw manual heap allocations).

import std from "std";
import { OwnedBytes } from "cap:col";
import { writeFileSync } from "cap:fs";
import { parseCircuitDsl } from "../dsl/circuit.cp";
import { ConstraintKind } from "../dsl/types.cp";
import { auditKicadPcbSi } from "../kicad/siAudit.cp";
import {
    RuleSeverity,
    RuleMaturity,
    LearnedRuleBank,
    loadLearnedRuleBank,
    severityName,
    maturityName,
} from "./catalog.cp";

pub err LearnerError {
    OutOfMemory,
    DslParseError,
    IoError,
}

pub struct LearnFixResult {
    pub mode: []const u8, // "ceda_dsl_diff" or "kicad_pcb_diff"
    pub rules_extracted: u32,
    pub total_bank_rules: u32,
    pub hw_verified: bool,
    pub extracted: LearnedRuleBank,
    pub summary_md: OwnedBytes,

    ~init() {
        _.extracted.~init();
        _.summary_md.~init();
    }

    pub fn toJson(alloc: std.mem.Allocator): OwnedBytes!LearnerError {
        let out = OwnedBytes.init(alloc);
        out.appendFmt(
            "{{\"ok\":true,\"mode\":\"{s}\",\"rules_extracted\":{d},\"total_bank_rules\":{d}," ++
            "\"hw_verified\":{s}}}",
            .{
                _.mode,
                _.rules_extracted,
                _.total_bank_rules,
                if (_.hw_verified) "true" else "false",
            },
        ) catch return LearnerError.OutOfMemory;
        return out;
    }
}

fn ciHas(hay: []const u8, needle: []const u8): bool {
    if (needle.len == 0 || needle.len > hay.len) return false;
    let i: usize = 0;
    while (i + needle.len <= hay.len) : (i += 1) {
        let ok = true;
        let j: usize = 0;
        while (j < needle.len) : (j += 1) {
            if (std.ascii.toLower(hay[i + j]) != std.ascii.toLower(needle[j])) { ok = false; break; }
        }
        if (ok) return true;
    }
    return false;
}

struct DslFeatureVec {
    layers: u8,
    has_ant_keepout: bool,
    has_decouple: bool,
    has_diff_pair: bool,
    has_regulator: bool,
    cc_5k1_cnt: u32,
    has_esd: bool,
    has_120r: bool,
    has_bulk_cap: bool,
    has_i2c_pu: bool,
    gpio_count: u32,
}

fn scanFeatures(alloc: std.mem.Allocator, dsl_src: []const u8): DslFeatureVec!LearnerError {
    let d = parseCircuitDsl(alloc, dsl_src) catch return LearnerError.DslParseError;
    defer d.~init();
    let f = DslFeatureVec{
        layers: d.layers,
        has_ant_keepout: false,
        has_decouple: false,
        has_diff_pair: false,
        has_regulator: false,
        cc_5k1_cnt: 0,
        has_esd: false,
        has_120r: false,
        has_bulk_cap: false,
        has_i2c_pu: false,
        gpio_count: @intCast(d.gpios.length()),
    };
    const pool = d.text.asSlice();
    let i: usize = 0;
    while (i < d.components.length()) : (i += 1) {
        const c = d.components.get(i) ?? continue;
        const val = pool[c.val_off .. c.val_off + c.val_len];
        if (ciHas(val, "5.1k") || ciHas(val, "5k1")) f.cc_5k1_cnt += 1;
        if (ciHas(val, "USBLC6") || ciHas(val, "SM712") || ciHas(val, "PESD") || ciHas(val, "TVS") || ciHas(val, "ESD")) f.has_esd = true;
        if (ciHas(val, "120R") || std.mem.eql(u8, val, "120")) f.has_120r = true;
        if (ciHas(val, "10u") || ciHas(val, "22u") || ciHas(val, "47u")) f.has_bulk_cap = true;
        if (ciHas(val, "4.7k") || ciHas(val, "2.2k")) f.has_i2c_pu = true;
        if (ciHas(val, "AMS1117") || ciHas(val, "SY8089") || ciHas(val, "TPS565201") || ciHas(val, "TP4056") || ciHas(val, "BQ25601") || ciHas(val, "ME6211")) f.has_regulator = true;
    }
    let k: usize = 0;
    while (k < d.constraints.length()) : (k += 1) {
        const ct = d.constraints.get(k) ?? continue;
        if (ct.kind == ConstraintKind.AntennaKeepout) f.has_ant_keepout = true;
        if (ct.kind == ConstraintKind.DecoupleClose) f.has_decouple = true;
        if (ct.kind == ConstraintKind.DiffPair) f.has_diff_pair = true;
    }
    return f;
}

/// Learns reusable hardware pitfall rules from a human engineer's `.ceda` fix (`before -> after`)
/// and optionally persists & promotes them in `bank_jsonl_path`.
pub fn learnFromCedaFix(
    alloc: std.mem.Allocator,
    before_dsl: []const u8,
    after_dsl: []const u8,
    reviewer_note: []const u8,
    hw_verified: bool,
    bank_jsonl_path: []const u8,
): LearnFixResult!LearnerError {
    const fb = scanFeatures(alloc, before_dsl)?;
    const fa = scanFeatures(alloc, after_dsl)?;

    let res = LearnFixResult{
        mode: "ceda_dsl_diff",
        rules_extracted: 0,
        total_bank_rules: 0,
        hw_verified: hw_verified,
        extracted: LearnedRuleBank.init(alloc),
        summary_md: OwnedBytes.init(alloc),
    };

    const base_mat = if (hw_verified) RuleMaturity.MandatoryGate else RuleMaturity.Candidate;

    if (fb.layers < 4 && fa.layers >= 4) {
        res.extracted.addRule("HLR-AUTO-4L", "HIGH_SPEED_SI", RuleSeverity.HighFunctional, base_mat, "require_4_layer_for_rf_hs", "Human reviewer upgraded 2-layer board to 4-layer stackup for continuous GND return", "Default RF/High-Speed boards to 4 layers (F.Cu/In1.Cu GND/In2.Cu PWR/B.Cu)", 1, hw_verified) catch return LearnerError.OutOfMemory;
    }
    if (!fb.has_regulator && fa.has_regulator) {
        res.extracted.addRule("HLR-AUTO-PWR", "POWER_TREE", RuleSeverity.CriticalSmoke, base_mat, "require_power_regulator", "Human reviewer added dedicated LDO/Buck power regulator block (@eda/typec-lipo-charger)", "Always pair MCU core with verified power/charger block", 1, hw_verified) catch return LearnerError.OutOfMemory;
    }
    if (!fb.has_ant_keepout && fa.has_ant_keepout) {
        res.extracted.addRule("HLR-AUTO-ANT", "RF_ANTENNA", RuleSeverity.CriticalSmoke, base_mat, "require_antenna_keepout", "Human reviewer added missing RF antenna keepout clearance zone", "Always inject `constraint antenna_keepout U1 ANT 15.0` on wireless boards", 1, hw_verified) catch return LearnerError.OutOfMemory;
    }
    if (!fb.has_decouple && fa.has_decouple) {
        res.extracted.addRule("HLR-AUTO-DEC", "DECOUPLING_LAYOUT", RuleSeverity.HighFunctional, base_mat, "require_decouple_constraint", "Human reviewer added local decoupling capacitor proximity constraint", "Always enforce `constraint decouple_close C1 VDD 5.0` beside active ICs", 1, hw_verified) catch return LearnerError.OutOfMemory;
    }
    if (!fb.has_diff_pair && fa.has_diff_pair) {
        res.extracted.addRule("HLR-AUTO-DIFF", "HIGH_SPEED_SI", RuleSeverity.HighFunctional, base_mat, "require_diff_pair_constraint", "Human reviewer added explicit 90/100-ohm differential pair constraint", "Declare `constraint diff_pair USB_DP USB_DM 90.0` on USB/HDMI/PCIe boards", 1, hw_verified) catch return LearnerError.OutOfMemory;
    }
    if (fb.cc_5k1_cnt < 2 && fa.cc_5k1_cnt >= 2) {
        res.extracted.addRule("HLR-AUTO-CC5K1", "USBC_PD", RuleSeverity.CriticalSmoke, base_mat, "require_usbc_dual_5k1", "Human reviewer added dual independent 5.1k CC1/CC2 pull-down resistors for USB-C PD", "Always place 2x independent 5.1k (C25905) on CC1 & CC2", 1, hw_verified) catch return LearnerError.OutOfMemory;
    }
    if (!fb.has_esd && fa.has_esd) {
        res.extracted.addRule("HLR-AUTO-ESD", "EMC_ESD", RuleSeverity.HighFunctional, base_mat, "require_esd_on_external_port", "Human reviewer added TVS/ESD protection array beside exposed external connector", "Guard USB/CAN/RS-485 ports with USBLC6-2SC6 / PESD1CAN / SM712 within 18mm", 1, hw_verified) catch return LearnerError.OutOfMemory;
    }
    if (!fb.has_120r && fa.has_120r) {
        res.extracted.addRule("HLR-AUTO-120R", "HIGH_SPEED_SI", RuleSeverity.HighFunctional, base_mat, "require_120r_bus_term", "Human reviewer added missing 120-ohm differential termination resistor on RS-485/CAN bus", "Place 120R (C25079) across differential bus lines near connector", 1, hw_verified) catch return LearnerError.OutOfMemory;
    }
    if (!fb.has_bulk_cap && fa.has_bulk_cap) {
        res.extracted.addRule("HLR-AUTO-BULK", "POWER_TREE", RuleSeverity.CriticalSmoke, base_mat, "require_bulk_input_cap", "Human reviewer added >=10uF bulk decoupling capacitor on primary power rail", "Place >=10uF X5R capacitor (C15849) at VBUS/5V input", 1, hw_verified) catch return LearnerError.OutOfMemory;
    }
    if (!fb.has_i2c_pu && fa.has_i2c_pu) {
        res.extracted.addRule("HLR-AUTO-I2CPU", "BOOT_STRAPPING", RuleSeverity.HighFunctional, base_mat, "require_i2c_pullups", "Human reviewer added 4.7k I2C pull-up resistors to prevent open-drain bus hang", "Place 2x 4.7k (C25900) pull-ups on I2C SDA & SCL nets", 1, hw_verified) catch return LearnerError.OutOfMemory;
    }
    if (fb.gpio_count == 0 && fa.gpio_count > 0) {
        res.extracted.addRule("HLR-AUTO-GPIO", "BOOT_STRAPPING", RuleSeverity.MediumDfm, base_mat, "require_gpio_bindings", "Human reviewer added firmware GPIO pin bindings for synchronized board_pins.h", "Always bind MCU pins via `gpio <MACRO> <pin> <net>`", 1, hw_verified) catch return LearnerError.OutOfMemory;
    }

    res.rules_extracted = @intCast(res.extracted.rules.length());

    // Merge into persistent bank if path provided
    let bank = loadLearnedRuleBank(alloc, bank_jsonl_path) catch LearnedRuleBank.init(alloc);
    defer bank.~init();

    let i: usize = 0;
    while (i < res.extracted.rules.length()) : (i += 1) {
        const r = res.extracted.rules.get(i) ?? continue;
        bank.addRule(
            res.extracted.sliceOf(r.id_off, r.id_len),
            res.extracted.sliceOf(r.domain_off, r.domain_len),
            r.severity,
            r.maturity,
            res.extracted.sliceOf(r.predicate_off, r.predicate_len),
            res.extracted.sliceOf(r.symptom_off, r.symptom_len),
            res.extracted.sliceOf(r.fix_off, r.fix_len),
            r.hit_count,
            r.hardware_verified,
        ) catch return LearnerError.OutOfMemory;
    }
    res.total_bank_rules = @intCast(bank.rules.length());

    if (bank_jsonl_path.len > 0 && res.rules_extracted > 0) {
        let jsonl = bank.toJsonl(alloc) catch return LearnerError.OutOfMemory;
        defer jsonl.~init();
        writeFileSync(bank_jsonl_path, jsonl.asSlice());
    }

    res.summary_md.appendFmt(
        "# CapEDA Human-Fix Knowledge Absorption Report (`ceda_dsl_diff`)\n\n" ++
        "- **Rules Distilled**: **`{d}`** · **Persistent Knowledge Bank**: **`{d}` rules** · **Hardware Verified**: `{s}`\n" ++
        "- **Expert Attribution Note**: {s}\n\n" ++
        "| Rule ID | Domain | Severity | Maturity | Machine Predicate | Distilled Pitfall |\n" ++
        "|---|---|---|---|---|---|\n",
        .{
            res.rules_extracted,
            res.total_bank_rules,
            if (hw_verified) "YES (Promoted to MANDATORY_GATE)" else "NO (CANDIDATE -> VERIFIED on 2nd hit)",
            if (reviewer_note.len > 0) reviewer_note else "(auto-extracted from structural diff)",
        },
    ) catch return LearnerError.OutOfMemory;

    let j: usize = 0;
    while (j < res.extracted.rules.length()) : (j += 1) {
        const r = res.extracted.rules.get(j) ?? continue;
        res.summary_md.appendFmt(
            "| `{s}` | {s} | `{s}` | `{s}` | `{s}` | {s} |\n",
            .{
                res.extracted.sliceOf(r.id_off, r.id_len),
                res.extracted.sliceOf(r.domain_off, r.domain_len),
                severityName(r.severity),
                maturityName(r.maturity),
                res.extracted.sliceOf(r.predicate_off, r.predicate_len),
                res.extracted.sliceOf(r.symptom_off, r.symptom_len),
            },
        ) catch return LearnerError.OutOfMemory;
    }

    return res;
}

/// Learns physical copper rules when a human engineer fixes a real `.kicad_pcb` in desktop KiCad!
pub fn learnFromKicadPcbFix(
    alloc: std.mem.Allocator,
    before_pcb: []const u8,
    after_pcb: []const u8,
    hw_verified: bool,
    bank_jsonl_path: []const u8,
): LearnFixResult!LearnerError {
    let sb = auditKicadPcbSi(alloc, before_pcb) catch return LearnerError.OutOfMemory;
    defer sb.~init();
    let sa = auditKicadPcbSi(alloc, after_pcb) catch return LearnerError.OutOfMemory;
    defer sa.~init();

    let res = LearnFixResult{
        mode: "kicad_pcb_diff",
        rules_extracted: 0,
        total_bank_rules: 0,
        hw_verified: hw_verified,
        extracted: LearnedRuleBank.init(alloc),
        summary_md: OwnedBytes.init(alloc),
    };
    const base_mat = if (hw_verified) RuleMaturity.MandatoryGate else RuleMaturity.Candidate;

    if (sa.power_rails_fail < sb.power_rails_fail) {
        res.extracted.addRule("HLR-PCB-PWR-WIDTH", "POWER_TREE", RuleSeverity.HighFunctional, base_mat, "min_power_trace_width_040mm", "Human engineer widened thin power rail copper traces in KiCad to pass IPC-2152", "Route 5V/12V power rails at >=0.50mm and 3V3 at >=0.35mm in router", 1, hw_verified) catch return LearnerError.OutOfMemory;
    }
    if (sa.diff_pairs_warn < sb.diff_pairs_warn) {
        res.extracted.addRule("HLR-PCB-DIFF-SKEW", "HIGH_SPEED_SI", RuleSeverity.HighFunctional, base_mat, "max_diff_skew_within_budget", "Human engineer meander-tuned differential pair traces in KiCad to reduce P/N skew", "Run 45-degree meander tuner on HDMI/PCIe/USB diff pairs before DRC", 1, hw_verified) catch return LearnerError.OutOfMemory;
    }
    if (sa.total_vias >= sb.total_vias + 4) {
        res.extracted.addRule("HLR-PCB-STITCH-VIAS", "RF_ANTENNA", RuleSeverity.MediumDfm, base_mat, "require_gnd_stitching_vias", "Human engineer added GND/thermal stitching vias in KiCad for shielding & cooling", "Auto-insert perimeter GND stitching vias and QFN thermal via array", 1, hw_verified) catch return LearnerError.OutOfMemory;
    }
    const z_before = std.mem.indexOf(u8, before_pcb, "(zone") != null;
    const z_after = std.mem.indexOf(u8, after_pcb, "(zone") != null;
    if (!z_before && z_after) {
        res.extracted.addRule("HLR-PCB-GND-ZONE", "EMC_ESD", RuleSeverity.HighFunctional, base_mat, "require_solid_in1_gnd_zone", "Human engineer added solid In1.Cu GND copper zone pour in KiCad", "Always generate continuous In1.Cu GND zone fill on 4-layer PCBs", 1, hw_verified) catch return LearnerError.OutOfMemory;
    }

    res.rules_extracted = @intCast(res.extracted.rules.length());

    let bank = loadLearnedRuleBank(alloc, bank_jsonl_path) catch LearnedRuleBank.init(alloc);
    defer bank.~init();
    let i: usize = 0;
    while (i < res.extracted.rules.length()) : (i += 1) {
        const r = res.extracted.rules.get(i) ?? continue;
        bank.addRule(
            res.extracted.sliceOf(r.id_off, r.id_len),
            res.extracted.sliceOf(r.domain_off, r.domain_len),
            r.severity,
            r.maturity,
            res.extracted.sliceOf(r.predicate_off, r.predicate_len),
            res.extracted.sliceOf(r.symptom_off, r.symptom_len),
            res.extracted.sliceOf(r.fix_off, r.fix_len),
            r.hit_count,
            r.hardware_verified,
        ) catch return LearnerError.OutOfMemory;
    }
    res.total_bank_rules = @intCast(bank.rules.length());

    if (bank_jsonl_path.len > 0 && res.rules_extracted > 0) {
        let jsonl = bank.toJsonl(alloc) catch return LearnerError.OutOfMemory;
        defer jsonl.~init();
        writeFileSync(bank_jsonl_path, jsonl.asSlice());
    }

    res.summary_md.appendFmt(
        "# CapEDA Human-Fix Knowledge Absorption Report (`kicad_pcb_diff`)\n\n" ++
        "- **Physical Deltas**: Power Fails `{d}->{d}` · Diff Fails `{d}->{d}` · Vias `{d}->{d}` · Rules Distilled **`{d}`**\n",
        .{ sb.power_rails_fail, sa.power_rails_fail, sb.diff_pairs_warn, sa.diff_pairs_warn, sb.total_vias, sa.total_vias, res.rules_extracted },
    ) catch return LearnerError.OutOfMemory;

    return res;
}
