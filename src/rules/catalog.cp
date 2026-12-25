// src/rules/catalog.cp
// CapEDA Industrial PCB Design Rules Catalog (36 Codified Golden Rules across 9 Hardware Domains)
// + Persistent Dynamic Human-Learned Rules Loader (`learned_rules.jsonl`).
// Every rule carries an ID, Domain, Severity, Maturity Stage, Machine Predicate Kind,
// Engineering Rationale & Actionable Auto-Fix Hint.
// 100% Strict-RAII compliant (zero raw manual heap allocations).

import std from "std";
import { OwnedBytes, ManagedVec } from "cap:col";
import { exists } from "cap:fs";
import { readFileOwned } from "../kicad/partStore.cp";

pub err RuleCatalogError {
    OutOfMemory,
    IoError,
}

pub enum RuleSeverity: u8 {
    CriticalSmoke = 0,  // Burns hardware / fails boot / 0V dead board -> hard production block
    HighFunctional = 1, // Breaks EMC, SI, RF, ESD, or reliability -> strong block
    MediumDfm = 2,      // Hurts SMT yield, cost, or reworkability -> warning
}

pub enum RuleMaturity: u8 {
    Candidate = 0,      // First extracted from a human review diff
    Verified = 1,       // Confirmed by >=2 reviews or senior hardware sign-off
    MandatoryGate = 2,  // Hardware-verified / built-in golden production gate
    AutoFixed = 3,      // Codified into deterministic auto-healer & synthesizer
}

pub fn severityName(s: RuleSeverity): []const u8 {
    return switch (s) {
        RuleSeverity.CriticalSmoke => "CRITICAL_SMOKE",
        RuleSeverity.HighFunctional => "HIGH_FUNCTIONAL",
        RuleSeverity.MediumDfm => "MEDIUM_DFM",
    };
}

pub fn maturityName(m: RuleMaturity): []const u8 {
    return switch (m) {
        RuleMaturity.Candidate => "CANDIDATE",
        RuleMaturity.Verified => "VERIFIED",
        RuleMaturity.MandatoryGate => "MANDATORY_GATE",
        RuleMaturity.AutoFixed => "AUTO_FIXED",
    };
}

pub struct BuiltinRule {
    pub id: []const u8,
    pub domain: []const u8,
    pub severity: RuleSeverity,
    pub maturity: RuleMaturity,
    pub title: []const u8,
    pub rationale: []const u8,
    pub fix_hint: []const u8,
    pub auto_fixable: bool,
}

pub const BUILTIN_RULE_COUNT: usize = 36;

pub const BUILTIN_RULES: [36]BuiltinRule = .{
    // 1. Power Tree & Protection
    BuiltinRule{ id: "PWR-001", domain: "POWER_TREE", severity: RuleSeverity.CriticalSmoke, maturity: RuleMaturity.MandatoryGate, title: "3.3V Rail Requires Dedicated LDO/Buck Regulator", rationale: "Never tie 5V VBUS directly to 3.3V MCU rail; verify explicit regulator IC on board.", fix_hint: "Add @eda/typec-lipo-charger or @eda/caphost-pd-power regulator block.", auto_fixable: false },
    BuiltinRule{ id: "PWR-002", domain: "POWER_TREE", severity: RuleSeverity.CriticalSmoke, maturity: RuleMaturity.MandatoryGate, title: "Primary Input Rail Bulk Capacitance (>=10uF)", rationale: "USB-C hot-plug inductive ringing spikes VBUS >7V without >=10uF input bulk capacitor.", fix_hint: "Add 10uF-22uF X5R 0603/0805 bulk capacitor (C15849/C19702) at VBUS/VIN.", auto_fixable: true },
    BuiltinRule{ id: "PWR-003", domain: "POWER_TREE", severity: RuleSeverity.HighFunctional, maturity: RuleMaturity.AutoFixed, title: "IPC-2152 Power Rail Trace Width >=0.40mm (5V/12V)", rationale: "Narrow 0.15mm power traces cause >5% IR-drop and excessive copper heating.", fix_hint: "Route 5V/12V/VMOT at >=0.50mm and 3V3 at >=0.35mm on 1oz copper.", auto_fixable: true },
    BuiltinRule{ id: "PWR-004", domain: "POWER_TREE", severity: RuleSeverity.HighFunctional, maturity: RuleMaturity.MandatoryGate, title: "High-Current Buck Output LC Filtering (>=22uF)", rationale: "Switching bucks (TPS565201/SY8089) need low-ESR 22uF+ output caps to keep ripple <30mV.", fix_hint: "Place >=2x 22uF ceramic caps next to buck inductor output.", auto_fixable: false },

    // 2. Boot, Reset & Strapping
    BuiltinRule{ id: "BOOT-001", domain: "BOOT_STRAPPING", severity: RuleSeverity.CriticalSmoke, maturity: RuleMaturity.MandatoryGate, title: "MCU/SoC Reset/EN RC Delay Network (10k + 0.1uF-1uF)", rationale: "Missing RC reset delay causes random ESP32/SoC brownout lockups on cold power-up.", fix_hint: "Add 10k pull-up (C25744) + 100nF-1uF cap on EN/RESET net.", auto_fixable: true },
    BuiltinRule{ id: "BOOT-002", domain: "BOOT_STRAPPING", severity: RuleSeverity.HighFunctional, maturity: RuleMaturity.AutoFixed, title: "I2C Open-Drain Bus Mandatory Pull-Ups (2.2k-10k)", rationale: "I2C SDA/SCL are open-drain and hang permanently without external pull-up resistors.", fix_hint: "Add 4.7k (C25900) pull-ups to 3V3 on both SDA and SCL nets.", auto_fixable: true },
    BuiltinRule{ id: "BOOT-003", domain: "BOOT_STRAPPING", severity: RuleSeverity.HighFunctional, maturity: RuleMaturity.MandatoryGate, title: "Motor/Actuator Fail-Safe PWM/EN Pull-Downs (10k)", rationale: "Floating MCU GPIOs during reset cause unexpected motor movement on H-bridges.", fix_hint: "Add 10k pull-downs (C25744) on DRV8833/MOSFET IN/EN lines.", auto_fixable: true },
    BuiltinRule{ id: "BOOT-004", domain: "BOOT_STRAPPING", severity: RuleSeverity.MediumDfm, maturity: RuleMaturity.MandatoryGate, title: "Factory Flashing Interface (USB-D+/D- or UART)", rationale: "Every MCU board needs accessible USB or UART TX/RX + BOOT strapping for production flashing.", fix_hint: "Expose USB_DP/DM or UART_TX/RX test pads on board.", auto_fixable: false },

    // 3. USB-C & PD Negotiation
    BuiltinRule{ id: "USBC-001", domain: "USBC_PD", severity: RuleSeverity.CriticalSmoke, maturity: RuleMaturity.AutoFixed, title: "USB-C Dual Independent 5.1k CC1/CC2 Pull-Downs", rationale: "Sharing one 5.1k resistor across CC1+CC2 breaks e-marked 5A USB-C PD cables (0V dead!).", fix_hint: "Place two independent 5.1k (C25905) resistors on CC1 and CC2 (or CH224K PD Sink).", auto_fixable: true },
    BuiltinRule{ id: "USBC-002", domain: "USBC_PD", severity: RuleSeverity.HighFunctional, maturity: RuleMaturity.MandatoryGate, title: "USB Port Low-Cap ESD/TVS Protection (USBLC6-2SC6)", rationale: "Human finger HBM 8kV ESD on exposed USB-C ports destroys MCU USB PHY without TVS diodes.", fix_hint: "Add USBLC6-2SC6 (C7519) within 15mm of USB-C connector.", auto_fixable: true },
    BuiltinRule{ id: "USBC-003", domain: "USBC_PD", severity: RuleSeverity.HighFunctional, maturity: RuleMaturity.MandatoryGate, title: "USB-C Receptacle Board-Edge Perimeter Alignment", rationale: "Recessed USB-C ports prevent cable plug insertion through CNC/MJF enclosure walls.", fix_hint: "Place USB-C receptacle within 7mm of PCB edge outline.", auto_fixable: false },
    BuiltinRule{ id: "USBC-004", domain: "USBC_PD", severity: RuleSeverity.MediumDfm, maturity: RuleMaturity.MandatoryGate, title: "USB 3.2 SuperSpeed TX/RX AC Coupling & 90-Ohm Diff", rationale: "5Gbps USB3 requires 100nF series AC caps and matched 90-ohm differential pairs.", fix_hint: "Use JLC04161H-3313 4L stackup with 0.127mm/0.127mm diff geometry.", auto_fixable: false },

    // 4. High-Speed SI & Bus Termination
    BuiltinRule{ id: "SI-001", domain: "HIGH_SPEED_SI", severity: RuleSeverity.HighFunctional, maturity: RuleMaturity.AutoFixed, title: "RS-485 / CAN-FD 120-Ohm Differential Termination", rationale: "Unterminated RS-485 or 5Mbps CAN-FD buses suffer severe reflections and bit errors.", fix_hint: "Add 120-ohm (C25079) resistor across A/B or CANH/CANL near connector.", auto_fixable: true },
    BuiltinRule{ id: "SI-002", domain: "HIGH_SPEED_SI", severity: RuleSeverity.HighFunctional, maturity: RuleMaturity.AutoFixed, title: "4-Layer Stackup Mandatory for RF / High-Speed Diff", rationale: "2-layer PCBs lack continuous GND return planes for Wi-Fi 6, HDMI 2.1, PCIe or CAN-FD.", fix_hint: "Upgrade board declaration to 4 layers (F.Cu / In1.Cu GND / In2.Cu PWR / B.Cu).", auto_fixable: true },
    BuiltinRule{ id: "SI-003", domain: "HIGH_SPEED_SI", severity: RuleSeverity.HighFunctional, maturity: RuleMaturity.AutoFixed, title: "Differential Pair Length Skew Within Budget", rationale: "Excessive P/N skew converts differential signal into common-mode EMI radiation.", fix_hint: "Run 45-degree meander length tuning on HDMI/PCIe/USB diff pairs.", auto_fixable: true },
    BuiltinRule{ id: "SI-004", domain: "HIGH_SPEED_SI", severity: RuleSeverity.MediumDfm, maturity: RuleMaturity.Verified, title: "Controlled-Impedance Prepreg Selection (3313/7628)", rationale: "3313 0.099mm prepreg avoids ultra-wide microstrip traces for 50/85/90/100-ohm buses.", fix_hint: "Specify JLC04161H-3313 in JLCPCB fabrication notes for HDMI/PCIe boards.", auto_fixable: false },

    // 5. RF, Wi-Fi 6 & Antenna Clearance
    BuiltinRule{ id: "RF-001", domain: "RF_ANTENNA", severity: RuleSeverity.CriticalSmoke, maturity: RuleMaturity.AutoFixed, title: "RF Antenna Keepout Zone (>=12mm Zero Copper)", rationale: "Copper planes under ESP32/Wi-Fi PCB antenna detune 2.4GHz resonance by >12 dB.", fix_hint: "Declare `constraint antenna_keepout U1 15` and clear all 4 layers under antenna.", auto_fixable: true },
    BuiltinRule{ id: "RF-002", domain: "RF_ANTENNA", severity: RuleSeverity.HighFunctional, maturity: RuleMaturity.MandatoryGate, title: "RF Module Positioned Near PCB Perimeter", rationale: "Burying an RF module in board center blocks radiation pattern and causes self-interference.", fix_hint: "Place wireless module within 22mm of board edge with antenna facing outward.", auto_fixable: false },
    BuiltinRule{ id: "RF-003", domain: "RF_ANTENNA", severity: RuleSeverity.HighFunctional, maturity: RuleMaturity.MandatoryGate, title: "Metal Enclosure Mandatory PA12/PC RF Skylight", rationale: "Sealed CNC aluminum acts as a Faraday cage (-30 dB RF attenuation).", fix_hint: "Include non-conductive PA12 MJF top dome or RF window over antenna zone.", auto_fixable: false },
    BuiltinRule{ id: "RF-004", domain: "RF_ANTENNA", severity: RuleSeverity.MediumDfm, maturity: RuleMaturity.Verified, title: "GND Stitching Vias Adjacent to RF Shielding", rationale: "Low-inductance GND via fence suppresses 2.4/5GHz harmonics along PCB edges.", fix_hint: "Ensure >=12 GND stitching vias across In1.Cu reference plane.", auto_fixable: false },

    // 6. Decoupling & IC Placement
    BuiltinRule{ id: "DEC-001", domain: "DECOUPLING_LAYOUT", severity: RuleSeverity.HighFunctional, maturity: RuleMaturity.MandatoryGate, title: "Minimum 1x Decoupling Capacitor per Active IC", rationale: "Active ICs without local 100nF bypass caps suffer rail droop and spurious resets.", fix_hint: "Ensure total capacitor count >= active IC (U*) count.", auto_fixable: true },
    BuiltinRule{ id: "DEC-002", domain: "DECOUPLING_LAYOUT", severity: RuleSeverity.HighFunctional, maturity: RuleMaturity.AutoFixed, title: "Decoupling Proximity Constraint (<=5mm to IC VDD)", rationale: "Long inductive traces between bypass cap and IC pin defeat high-frequency filtering.", fix_hint: "Declare `constraint decouple_close <cap> 5.0` and place bypass caps <=5mm from IC.", auto_fixable: true },
    BuiltinRule{ id: "DEC-003", domain: "DECOUPLING_LAYOUT", severity: RuleSeverity.MediumDfm, maturity: RuleMaturity.Verified, title: "Audio/MEMS Mic Isolation from Buck Inductors", rationale: "Switching magnetics couple 500kHz-2MHz noise into high-gain microphone preamps.", fix_hint: "Keep MEMS mics & audio codecs >=10mm away from DC-DC switching inductors.", auto_fixable: false },
    BuiltinRule{ id: "DEC-004", domain: "DECOUPLING_LAYOUT", severity: RuleSeverity.MediumDfm, maturity: RuleMaturity.Verified, title: "High-Speed / Crystal Short Return Path", rationale: "Long clock stubs radiate strong narrowband spikes failing FCC Class B limits.", fix_hint: "Place crystal/RTC components directly adjacent to MCU oscillator pins.", auto_fixable: false },

    // 7. Multilayer 45° Routing Geometry
    BuiltinRule{ id: "GEO-001", domain: "ROUTING_GEOMETRY", severity: RuleSeverity.HighFunctional, maturity: RuleMaturity.AutoFixed, title: "Zero Free 90-Degree Right-Angle Copper Corners", rationale: "90-degree corners create etching acid traps and high-frequency impedance steps.", fix_hint: "Use 45-degree chamfered corner routing on 100% of copper segments.", auto_fixable: true },
    BuiltinRule{ id: "GEO-002", domain: "ROUTING_GEOMETRY", severity: RuleSeverity.CriticalSmoke, maturity: RuleMaturity.MandatoryGate, title: "Zero Unconnected Nets / Open Ratsnest", rationale: "Any unrouted ratsnest airwire produces a dead, non-functional manufactured PCB.", fix_hint: "Verify real KiCad 11 DRC reports `unconnected_items = 0` before fab.", auto_fixable: false },
    BuiltinRule{ id: "GEO-003", domain: "ROUTING_GEOMETRY", severity: RuleSeverity.HighFunctional, maturity: RuleMaturity.MandatoryGate, title: "Minimum Copper-to-Board-Edge Clearance (>=0.5mm)", rationale: "Copper closer than 0.5mm to Edge.Cuts gets exposed or torn during CNC/V-score depanel.", fix_hint: "Keep all component pads and traces >=0.5mm inside board outline.", auto_fixable: false },
    BuiltinRule{ id: "GEO-004", domain: "ROUTING_GEOMETRY", severity: RuleSeverity.MediumDfm, maturity: RuleMaturity.MandatoryGate, title: "JLCPCB Free-Tier Minimum Drill (>=0.20mm)", rationale: "Drills <0.20mm trigger expensive laser microvia / HDI surcharges at JLCPCB.", fix_hint: "Standardize signal/power vias at 0.30mm drill / 0.60mm pad.", auto_fixable: true },

    // 8. EMC, ESD & Safety Creepage
    BuiltinRule{ id: "EMC-001", domain: "EMC_ESD", severity: RuleSeverity.HighFunctional, maturity: RuleMaturity.MandatoryGate, title: "External Connector Mandatory ESD/TVS Guard", rationale: "IEC 61000-4-2 +/-8kV contact discharge kills unprotected USB/HDMI/CAN/RS-485 chips.", fix_hint: "Include USBLC6 / SM712 / PESD1CAN / ESD5Z TVS protection on all external ports.", auto_fixable: true },
    BuiltinRule{ id: "EMC-002", domain: "EMC_ESD", severity: RuleSeverity.HighFunctional, maturity: RuleMaturity.MandatoryGate, title: "ESD Diode Physical Distance <=18mm from Port", rationale: "Placing ESD diodes far behind the connector lets surge pulses couple into nearby traces.", fix_hint: "Place TVS array <=18mm directly along the trace from connector to IC.", auto_fixable: false },
    BuiltinRule{ id: "EMC-003", domain: "EMC_ESD", severity: RuleSeverity.CriticalSmoke, maturity: RuleMaturity.MandatoryGate, title: "IPC-2221B Voltage Creepage & Clearance Gate", rationale: "Insufficient high-voltage trace spacing causes dendritic growth and arcing.", fix_hint: "Maintain >=0.15mm clearance (<=24V) and >=0.60mm (>=48V).", auto_fixable: false },
    BuiltinRule{ id: "EMC-004", domain: "EMC_ESD", severity: RuleSeverity.MediumDfm, maturity: RuleMaturity.AutoFixed, title: "Solid Unbroken In1.Cu GND Reference Plane", rationale: "Split ground planes force huge return current loops and cause FCC radiated EMI failure.", fix_hint: "Fill In1.Cu as continuous solid GND copper pour across entire board.", auto_fixable: true },

    // 9. JLCPCB DFM, SMT Yield & Manufacturing
    BuiltinRule{ id: "DFM-001", domain: "DFM_SILK_SOLDER", severity: RuleSeverity.CriticalSmoke, maturity: RuleMaturity.MandatoryGate, title: "100% Real Verified LCSC Part Numbers (C<digits>)", rationale: "Hallucinated or blank LCSC SKUs immediately stall JLCPCB PCBA procurement.", fix_hint: "Assign verified in-stock LCSC `C*` part numbers to every single component.", auto_fixable: false },
    BuiltinRule{ id: "DFM-002", domain: "DFM_SILK_SOLDER", severity: RuleSeverity.HighFunctional, maturity: RuleMaturity.MandatoryGate, title: "MEMS Microphone NO-WASH Reflow Redline", rationale: "Aqueous or ultrasonic PCB washing floods MEMS acoustic ports and ruins sensitivity.", fix_hint: "Emit NO-WASH no-clean SAC305 process card whenever MEMS mic is present.", auto_fixable: true },
    BuiltinRule{ id: "DFM-003", domain: "DFM_SILK_SOLDER", severity: RuleSeverity.MediumDfm, maturity: RuleMaturity.MandatoryGate, title: "Silkscreen Anti-Collision & 3-Corner SMT Fiducials", rationale: "Overlapping silkscreen impairs manual inspection; missing fiducials hurt QFN pick accuracy.", fix_hint: "Ensure RefDes spacing >=1.5mm and 3 global optical fiducials on panel/board.", auto_fixable: false },
    BuiltinRule{ id: "DFM-004", domain: "DFM_SILK_SOLDER", severity: RuleSeverity.MediumDfm, maturity: RuleMaturity.Verified, title: "JLCPCB Basic Library Passive Consolidation", rationale: "Each Extended passives SKU adds ¥20 SMT feeder fee; Basic passives cost ¥0 feeder fee.", fix_hint: "Use JLCPCB Basic SKUs (C25744 10k, C1525 100nF, C15849 10uF) wherever possible.", auto_fixable: false },
};

/// A dynamic pitfall rule absorbed from real human expert hardware reviews (persisted in JSONL).
pub struct LearnedRule {
    pub id_off: u32,
    pub id_len: u32,
    pub domain_off: u32,
    pub domain_len: u32,
    pub severity: RuleSeverity,
    pub maturity: RuleMaturity,
    pub predicate_off: u32,
    pub predicate_len: u32,
    pub symptom_off: u32,
    pub symptom_len: u32,
    pub fix_off: u32,
    pub fix_len: u32,
    pub hit_count: u32,
    pub hardware_verified: bool,
}

pub struct LearnedRuleBank {
    pub rules: ManagedVec<LearnedRule>,
    pub pool: OwnedBytes,

    pub static fn init(alloc: std.mem.Allocator): LearnedRuleBank {
        return LearnedRuleBank{
            rules: ManagedVec<LearnedRule>.init(alloc),
            pool: OwnedBytes.init(alloc),
        };
    }

    ~init() {
        _.rules.~init();
        _.pool.~init();
    }

    pub fn sliceOf(off: u32, len: u32): []const u8 {
        const p = _.pool.asSlice();
        if (@as(usize, off) + @as(usize, len) > p.len) return "";
        return p[off .. off + len];
    }

    pub fn addRule(
        *_,
        id: []const u8,
        domain: []const u8,
        severity: RuleSeverity,
        maturity: RuleMaturity,
        predicate: []const u8,
        symptom: []const u8,
        fix_action: []const u8,
        hit_count: u32,
        hw_verified: bool,
    ): void!RuleCatalogError {
        // Deduplicate & increment hit_count if rule ID already exists (self-evolution promotion!)
        let i: usize = 0;
        while (i < _.rules.length()) : (i += 1) {
            const r = _.rules.get(i) ?? continue;
            if (std.mem.eql(u8, _.sliceOf(r.id_off, r.id_len), id)) {
                if (ptr := _.rules.atMut(i)) {
                    ptr.hit_count += hit_count;
                    if (hw_verified) ptr.hardware_verified = true;
                    if (ptr.hardware_verified || ptr.severity == RuleSeverity.CriticalSmoke) {
                        ptr.maturity = RuleMaturity.MandatoryGate;
                    } else if (ptr.hit_count >= 2 && ptr.maturity == RuleMaturity.Candidate) {
                        ptr.maturity = RuleMaturity.Verified;
                    }
                }
                return;
            }
        }

        const ioff: u32 = @intCast(_.pool.length());
        _.pool.appendSlice(id) catch return RuleCatalogError.OutOfMemory;
        const doff: u32 = @intCast(_.pool.length());
        _.pool.appendSlice(domain) catch return RuleCatalogError.OutOfMemory;
        const poff: u32 = @intCast(_.pool.length());
        _.pool.appendSlice(predicate) catch return RuleCatalogError.OutOfMemory;
        const soff: u32 = @intCast(_.pool.length());
        _.pool.appendSlice(symptom) catch return RuleCatalogError.OutOfMemory;
        const foff: u32 = @intCast(_.pool.length());
        _.pool.appendSlice(fix_action) catch return RuleCatalogError.OutOfMemory;

        let eff_mat = maturity;
        if (hw_verified) {
            eff_mat = RuleMaturity.MandatoryGate;
        } else if (hit_count >= 2 && eff_mat == RuleMaturity.Candidate) {
            eff_mat = RuleMaturity.Verified;
        }

        _.rules.push(LearnedRule{
            id_off: ioff,
            id_len: @intCast(id.len),
            domain_off: doff,
            domain_len: @intCast(domain.len),
            severity: severity,
            maturity: eff_mat,
            predicate_off: poff,
            predicate_len: @intCast(predicate.len),
            symptom_off: soff,
            symptom_len: @intCast(symptom.len),
            fix_off: foff,
            fix_len: @intCast(fix_action.len),
            hit_count: if (hit_count == 0) 1 else hit_count,
            hardware_verified: hw_verified,
        }) catch return RuleCatalogError.OutOfMemory;
    }

    pub fn toJsonl(alloc: std.mem.Allocator): OwnedBytes!RuleCatalogError {
        let out = OwnedBytes.init(alloc);
        let i: usize = 0;
        while (i < _.rules.length()) : (i += 1) {
            const r = _.rules.get(i) ?? continue;
            out.appendFmt(
                "{{\"id\":\"{s}\",\"domain\":\"{s}\",\"severity\":\"{s}\",\"maturity\":\"{s}\"," ++
                "\"predicate\":\"{s}\",\"symptom\":\"{s}\",\"fix\":\"{s}\",\"hits\":{d},\"hw_verified\":{s}}}\n",
                .{
                    _.sliceOf(r.id_off, r.id_len),
                    _.sliceOf(r.domain_off, r.domain_len),
                    severityName(r.severity),
                    maturityName(r.maturity),
                    _.sliceOf(r.predicate_off, r.predicate_len),
                    _.sliceOf(r.symptom_off, r.symptom_len),
                    _.sliceOf(r.fix_off, r.fix_len),
                    r.hit_count,
                    if (r.hardware_verified) "true" else "false",
                },
            ) catch return RuleCatalogError.OutOfMemory;
        }
        return out;
    }
}

fn parseFieldSlice(line: []const u8, key: []const u8): []const u8 {
    let idx: usize = 0;
    while (idx + key.len + 4 < line.len) : (idx += 1) {
        if (line[idx] == '"' && std.mem.startsWith(u8, line[idx + 1 ..], key)) {
            const after = idx + 1 + key.len;
            if (after + 3 < line.len && line[after] == '"' && line[after + 1] == ':' && line[after + 2] == '"') {
                const start = after + 3;
                let end = start;
                while (end < line.len && line[end] != '"') : (end += 1) {}
                return line[start..end];
            }
        }
    }
    return "";
}

fn parseHitsInt(line: []const u8): u32 {
    const pos = std.mem.indexOf(u8, line, "\"hits\":") ?? return 1;
    let i = pos + 7;
    let acc: u32 = 0;
    while (i < line.len && line[i] >= '0' && line[i] <= '9') : (i += 1) {
        acc = acc * 10 + @as(u32, line[i] - '0');
    }
    return if (acc == 0) 1 else acc;
}

pub fn loadLearnedRuleBank(alloc: std.mem.Allocator, jsonl_path: []const u8): LearnedRuleBank!RuleCatalogError {
    let bank = LearnedRuleBank.init(alloc);
    if (jsonl_path.len == 0 || !exists(jsonl_path)) return bank;

    let raw = readFileOwned(alloc, jsonl_path) catch return bank;
    defer raw.~init();

    let it = std.mem.splitScalar(u8, raw.asSlice(), '\n');
    while (line_raw := it.next()) {
        const line = std.mem.trim(u8, line_raw, " \t\r");
        if (line.len < 10) continue;
        const id = parseFieldSlice(line, "id");
        if (id.len == 0) continue;
        const dom = parseFieldSlice(line, "domain");
        const sev_s = parseFieldSlice(line, "severity");
        const mat_s = parseFieldSlice(line, "maturity");
        const pred = parseFieldSlice(line, "predicate");
        const sym = parseFieldSlice(line, "symptom");
        const fix = parseFieldSlice(line, "fix");
        const hits = parseHitsInt(line);
        const hwv = std.mem.indexOf(u8, line, "\"hw_verified\":true") != null;

        const sev: RuleSeverity = if (std.mem.eql(u8, sev_s, "CRITICAL_SMOKE"))
            RuleSeverity.CriticalSmoke
        else if (std.mem.eql(u8, sev_s, "MEDIUM_DFM"))
            RuleSeverity.MediumDfm
        else
            RuleSeverity.HighFunctional;

        const mat: RuleMaturity = if (std.mem.eql(u8, mat_s, "MANDATORY_GATE"))
            RuleMaturity.MandatoryGate
        else if (std.mem.eql(u8, mat_s, "VERIFIED"))
            RuleMaturity.Verified
        else if (std.mem.eql(u8, mat_s, "AUTO_FIXED"))
            RuleMaturity.AutoFixed
        else
            RuleMaturity.Candidate;

        bank.addRule(id, dom, sev, mat, pred, sym, fix, hits, hwv)?;
    }

    return bank;
}

pub fn formatCatalogMarkdown(alloc: std.mem.Allocator, learned: &LearnedRuleBank): OwnedBytes!RuleCatalogError {
    let out = OwnedBytes.init(alloc);
    out.appendFmt(
        "# CapEDA Codified Industrial PCB Design Rules ({d} Built-in + {d} Human-Learned)\n\n" ++
        "| Rule ID | Domain | Severity | Maturity | Auto-Fix | Rule Title |\n" ++
        "|---|---|---|---|---|---|\n",
        .{ BUILTIN_RULE_COUNT, learned.rules.length() },
    ) catch return RuleCatalogError.OutOfMemory;

    let i: usize = 0;
    while (i < BUILTIN_RULE_COUNT) : (i += 1) {
        const r = BUILTIN_RULES[i];
        out.appendFmt(
            "| `{s}` | {s} | `{s}` | `{s}` | {s} | {s} |\n",
            .{ r.id, r.domain, severityName(r.severity), maturityName(r.maturity), if (r.auto_fixable) "YES" else "Guide", r.title },
        ) catch return RuleCatalogError.OutOfMemory;
    }

    let j: usize = 0;
    while (j < learned.rules.length()) : (j += 1) {
        const lr = learned.rules.get(j) ?? continue;
        out.appendFmt(
            "| `{s}` (x{d}) | {s} | `{s}` | `{s}` | Learned | {s} |\n",
            .{
                learned.sliceOf(lr.id_off, lr.id_len),
                lr.hit_count,
                learned.sliceOf(lr.domain_off, lr.domain_len),
                severityName(lr.severity),
                maturityName(lr.maturity),
                learned.sliceOf(lr.symptom_off, lr.symptom_len),
            },
        ) catch return RuleCatalogError.OutOfMemory;
    }

    return out;
}
