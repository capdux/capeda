// src/rules/feedbackIntake.cp
// Human-Expert Review Fix Ingestion & Self-Evolution Pipeline (`capeda ingest-review`).
// Implements CapEDA's standardized 4-Part HumanFixPackage upload protocol:
//   1. Corrected design file (`before` vs `after` `.ceda` OR desktop KiCad `.kicad_pcb`)
//   2. Structured review attribution (`reviewer_id`, `domain`, `severity`, `symptom`, `fix_action`)
//   3. Automatic diff extraction (both circuit-level DSL diff AND physical copper geometry diff!)
//   4. Prototype verification flag (`hw_verified: true` -> instant promotion to `MANDATORY_GATE`)
// Emits a structured Self-Evolution Receipt showing exact rules absorbed & promoted.
// 100% Strict-RAII compliant (zero raw manual heap allocations).

import std from "std";
import { OwnedBytes } from "cap:col";
import { writeFileSync } from "cap:fs";
import {
    RuleSeverity,
    RuleMaturity,
    LearnedRuleBank,
    loadLearnedRuleBank,
} from "./catalog.cp";
import { learnFromCedaFix, learnFromKicadPcbFix } from "./pcbDiffLearner.cp";
import { auditKicadPcbGeometry } from "./pcbGeometryAudit.cp";

pub err FeedbackIntakeError {
    OutOfMemory,
    InvalidPackage,
}

pub struct HumanFixPackage {
    pub reviewer_id: []const u8,
    pub project_name: []const u8,
    pub domain: []const u8,
    pub severity: RuleSeverity,
    pub custom_rule_id: []const u8,
    pub custom_predicate: []const u8,
    pub symptom: []const u8,
    pub fix_action: []const u8,
    pub before_content: []const u8,
    pub after_content: []const u8,
    pub is_kicad_pcb: bool,
    pub hw_verified: bool,
}

pub struct EvolutionReceipt {
    pub reviewer_id: OwnedBytes,
    pub project_name: OwnedBytes,
    pub auto_diff_rules_added: u32,
    pub explicit_rule_added: bool,
    pub geom_90deg_eliminated: u32,
    pub total_bank_rules: u32,
    pub promoted_to_mandatory: bool,
    pub receipt_md: OwnedBytes,

    ~init() {
        _.reviewer_id.~init();
        _.project_name.~init();
        _.receipt_md.~init();
    }

    pub fn toJson(alloc: std.mem.Allocator): OwnedBytes!FeedbackIntakeError {
        let out = OwnedBytes.init(alloc);
        out.appendFmt(
            "{{\"ok\":true,\"reviewer_id\":\"{s}\",\"project\":\"{s}\"," ++
            "\"auto_diff_rules_added\":{d},\"explicit_rule_added\":{s}," ++
            "\"geom_90deg_eliminated\":{d},\"total_bank_rules\":{d}," ++
            "\"promoted_to_mandatory\":{s}}}",
            .{
                _.reviewer_id.asSlice(),
                _.project_name.asSlice(),
                _.auto_diff_rules_added,
                if (_.explicit_rule_added) "true" else "false",
                _.geom_90deg_eliminated,
                _.total_bank_rules,
                if (_.promoted_to_mandatory) "true" else "false",
            },
        ) catch return FeedbackIntakeError.OutOfMemory;
        return out;
    }
}

pub fn ingestHumanFixPackage(alloc: std.mem.Allocator, pkg: HumanFixPackage, bank_jsonl_path: []const u8): EvolutionReceipt!FeedbackIntakeError {
    if (pkg.before_content.len == 0 || pkg.after_content.len == 0) return FeedbackIntakeError.InvalidPackage;

    let rec = EvolutionReceipt{
        reviewer_id: OwnedBytes.init(alloc),
        project_name: OwnedBytes.init(alloc),
        auto_diff_rules_added: 0,
        explicit_rule_added: false,
        geom_90deg_eliminated: 0,
        total_bank_rules: 0,
        promoted_to_mandatory: pkg.hw_verified || pkg.severity == RuleSeverity.CriticalSmoke,
        receipt_md: OwnedBytes.init(alloc),
    };
    rec.reviewer_id.appendSlice(pkg.reviewer_id) catch return FeedbackIntakeError.OutOfMemory;
    rec.project_name.appendSlice(pkg.project_name) catch return FeedbackIntakeError.OutOfMemory;

    // 1. Run automatic diff learner (either KiCad PCB physical diff or .ceda DSL diff)
    if (pkg.is_kicad_pcb) {
        let lr = learnFromKicadPcbFix(alloc, pkg.before_content, pkg.after_content, pkg.hw_verified, bank_jsonl_path) catch return FeedbackIntakeError.InvalidPackage;
        defer lr.~init();
        rec.auto_diff_rules_added = lr.rules_extracted;

        // Also run deep copper geometry diff to catch 90-degree right-angle corner elimination!
        let gb = auditKicadPcbGeometry(alloc, pkg.before_content, "before") catch return FeedbackIntakeError.OutOfMemory;
        defer gb.~init();
        let ga = auditKicadPcbGeometry(alloc, pkg.after_content, "after") catch return FeedbackIntakeError.OutOfMemory;
        defer ga.~init();
        if (gb.free_90deg_corners > ga.free_90deg_corners) {
            rec.geom_90deg_eliminated = gb.free_90deg_corners - ga.free_90deg_corners;
            rec.auto_diff_rules_added += 1;
        }
    } else {
        let lr = learnFromCedaFix(alloc, pkg.before_content, pkg.after_content, pkg.symptom, pkg.hw_verified, bank_jsonl_path) catch return FeedbackIntakeError.InvalidPackage;
        defer lr.~init();
        rec.auto_diff_rules_added = lr.rules_extracted;
    }

    // 2. Absorb explicit expert attribution rule & geometry rule into persistent bank
    let bank = loadLearnedRuleBank(alloc, bank_jsonl_path) catch LearnedRuleBank.init(alloc);
    defer bank.~init();

    const mat = if (pkg.hw_verified || pkg.severity == RuleSeverity.CriticalSmoke) RuleMaturity.MandatoryGate else RuleMaturity.Candidate;
    if (rec.geom_90deg_eliminated > 0) {
        bank.addRule(
            "HLR-PCB-90DEG-FIXED",
            "ROUTING_GEOMETRY",
            RuleSeverity.HighFunctional,
            mat,
            "forbid_90deg_corners",
            "Human engineer replaced 90-degree copper corners with 45-degree chamfers in KiCad",
            "Enforce 45-degree chamfered corner geometry in router (free_90deg_corners = 0)",
            1,
            pkg.hw_verified,
        ) catch return FeedbackIntakeError.OutOfMemory;
    }
    if (pkg.custom_rule_id.len > 0 && pkg.symptom.len > 0) {
        bank.addRule(
            pkg.custom_rule_id,
            if (pkg.domain.len > 0) pkg.domain else "POWER_TREE",
            pkg.severity,
            mat,
            if (pkg.custom_predicate.len > 0) pkg.custom_predicate else "custom_expert_guideline",
            pkg.symptom,
            if (pkg.fix_action.len > 0) pkg.fix_action else "Follow expert review remediation",
            1,
            pkg.hw_verified,
        ) catch return FeedbackIntakeError.OutOfMemory;
        rec.explicit_rule_added = true;
    }

    rec.total_bank_rules = @intCast(bank.rules.length());
    if (bank_jsonl_path.len > 0) {
        let jsonl = bank.toJsonl(alloc) catch return FeedbackIntakeError.OutOfMemory;
        defer jsonl.~init();
        writeFileSync(bank_jsonl_path, jsonl.asSlice());
    }

    rec.receipt_md.appendFmt(
        "# CapEDA Human-Expert Fix Self-Evolution Receipt\n\n" ++
        "- **Reviewer**: `{s}` · **Project**: `{s}` · **Format**: `{s}`\n" ++
        "- **Auto-Diff Rules Absorbed**: **`{d}`** · **Explicit Expert Rule**: `{s}` · **90° Corners Eliminated**: `{d}`\n" ++
        "- **Persistent Rule Bank Size**: **`{d}` learned rules** · **Maturity**: **`{s}`**\n",
        .{
            pkg.reviewer_id,
            pkg.project_name,
            if (pkg.is_kicad_pcb) "Desktop KiCad .kicad_pcb" else "Declarative .ceda DSL",
            rec.auto_diff_rules_added,
            if (rec.explicit_rule_added) pkg.custom_rule_id else "none",
            rec.geom_90deg_eliminated,
            rec.total_bank_rules,
            if (rec.promoted_to_mandatory) "MANDATORY_GATE (Blocks Future Fab)" else "CANDIDATE (Promotes on 2nd Hit)",
        },
    ) catch return FeedbackIntakeError.OutOfMemory;

    return rec;
}
