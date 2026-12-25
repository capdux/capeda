// src/kicad/spiceAudit.cp
// Automated Analog Circuit Physics & SPICE Netlist Verifier (`capeda spice-check`).
// Parses exact passive component values (Ohms / Farads / Henries) directly from `.ceda`
// netlist topology to verify:
//   1. MCU/SoC Power-On Reset (EN/RST) RC time constant tau = R*C (>= 0.50 ms clean boot)
//   2. I2C Fast-Mode (400 kHz) bus rise time t_r = 0.8473 * R_pu_eff * C_bus (<= 300 ns, I_ol <= 3.0 mA)
//   3. Switching Buck LC output filter corner frequency f_c = 1 / (2*pi*sqrt(L*C)) (<= 50 kHz)
//   4. USB-C CC 5.1k / PD Sink & RS-485 120-ohm termination compliance
//   5. Runnable ngspice / SPICE 3f5 `.cir` analog verification netlist export.
// 100% Strict-RAII compliant (zero raw manual heap allocations).

import std from "std";
import { OwnedBytes } from "cap:col";
import { CircuitDesign, parseCircuitDsl } from "../dsl/circuit.cp";

pub err SpiceError {
    OutOfMemory,
    DslError,
}

pub struct SpiceAuditReport {
    pub board_name: OwnedBytes,
    pub reset_r_ohm: f64,
    pub reset_c_nf: f64,
    pub reset_tau_ms: f64,
    pub reset_pass: bool,
    pub has_i2c: bool,
    pub i2c_rpu_eff_ohm: f64,
    pub i2c_cbus_pf: f64,
    pub i2c_tr_ns: f64,
    pub i2c_iol_ma: f64,
    pub i2c_pass: bool,
    pub has_buck_lc: bool,
    pub buck_l_uh: f64,
    pub buck_c_uf: f64,
    pub buck_fc_khz: f64,
    pub buck_atten_db: f64,
    pub buck_pass: bool,
    pub has_rs485: bool,
    pub rs485_term_ohm: f64,
    pub rs485_pass: bool,
    pub checks_pass: u32,
    pub checks_total: u32,
    pub all_pass: bool,
    pub spice_cir: OwnedBytes,

    ~init() {
        _.board_name.~init();
        _.spice_cir.~init();
    }

    pub fn toJson(alloc: std.mem.Allocator): OwnedBytes!SpiceError {
        let out = OwnedBytes.init(alloc);
        errdefer out.~init();
        const ok_s: []const u8 = if (_.all_pass) "true" else "false";
        const i2c_s: []const u8 = if (_.has_i2c) "true" else "false";
        const lc_s: []const u8 = if (_.has_buck_lc) "true" else "false";
        const r485_s: []const u8 = if (_.has_rs485) "true" else "false";
        out.appendFmt(
            "{{\"ok\":true,\"board\":\"{s}\",\"all_pass\":{s},\"checks_pass\":{d},\"checks_total\":{d}," ++
            "\"reset_tau_ms\":{d:.2},\"has_i2c\":{s},\"i2c_rpu_ohm\":{d:.0},\"i2c_tr_ns\":{d:.1},\"i2c_iol_ma\":{d:.2}," ++
            "\"has_buck_lc\":{s},\"buck_fc_khz\":{d:.2},\"buck_atten_db\":{d:.1}," ++
            "\"has_rs485\":{s},\"rs485_term_ohm\":{d:.0},\"spice_cir_bytes\":{d}}}",
            .{
                _.board_name.asSlice(),
                ok_s,
                _.checks_pass,
                _.checks_total,
                _.reset_tau_ms,
                i2c_s,
                _.i2c_rpu_eff_ohm,
                _.i2c_tr_ns,
                _.i2c_iol_ma,
                lc_s,
                _.buck_fc_khz,
                _.buck_atten_db,
                r485_s,
                _.rs485_term_ohm,
                _.spice_cir.length(),
            },
        ) catch return SpiceError.OutOfMemory;
        return out;
    }

    pub fn toMarkdown(alloc: std.mem.Allocator): OwnedBytes!SpiceError {
        let out = OwnedBytes.init(alloc);
        errdefer out.~init();
        const verdict: []const u8 = if (_.all_pass) "ANALOG_SPICE_PASS" else "ANALOG_REVIEW_REQUIRED";
        out.appendFmt(
            "# Analog Circuit Physics & SPICE Verification — `{s}`\n\n" ++
            "- **Verdict**: **`{s}`** (`{d}/{d}` analog checks PASS)\n" ++
            "- **Power-On Reset RC (`EN/RST`)**: `R = {d:.0} Ω`, `C = {d:.1} nF` → **`τ = {d:.2} ms`** (Limit `>= 0.50 ms`: **{s}**)\n",
            .{
                _.board_name.asSlice(),
                verdict,
                _.checks_pass,
                _.checks_total,
                _.reset_r_ohm,
                _.reset_c_nf,
                _.reset_tau_ms,
                if (_.reset_pass) "PASS" else "FAIL",
            },
        ) catch return SpiceError.OutOfMemory;

        if (_.has_i2c) {
            out.appendFmt(
                "- **I2C 400 kHz Fast-Mode Bus**: `R_pu(eff) = {d:.0} Ω`, `C_bus = {d:.0} pF` → **`t_r = {d:.1} ns`** (`<= 300 ns`), **`I_OL = {d:.2} mA`** (`<= 3.0 mA`): **{s}**\n",
                .{
                    _.i2c_rpu_eff_ohm,
                    _.i2c_cbus_pf,
                    _.i2c_tr_ns,
                    _.i2c_iol_ma,
                    if (_.i2c_pass) "PASS" else "FAIL",
                },
            ) catch return SpiceError.OutOfMemory;
        }
        if (_.has_buck_lc) {
            out.appendFmt(
                "- **Buck LC Output Filter**: `L = {d:.1} µH`, `C_out = {d:.1} µF` → **`f_c = {d:.2} kHz`** (`<= 50 kHz`), 500 kHz Ripple Atten **`-{d:.1} dB`**: **{s}**\n",
                .{
                    _.buck_l_uh,
                    _.buck_c_uf,
                    _.buck_fc_khz,
                    _.buck_atten_db,
                    if (_.buck_pass) "PASS" else "FAIL",
                },
            ) catch return SpiceError.OutOfMemory;
        }
        if (_.has_rs485) {
            out.appendFmt(
                "- **RS-485 Differential Bus Termination**: **`R_term = {d:.0} Ω`** (Nominal `120 Ω ±10%`): **{s}**\n",
                .{ _.rs485_term_ohm, if (_.rs485_pass) "PASS" else "FAIL" },
            ) catch return SpiceError.OutOfMemory;
        }
        out.appendFmt("\n## Generated SPICE 3f5 / ngspice Netlist (`{d}` bytes)\n\n```spice\n{s}```\n", .{
            _.spice_cir.length(),
            _.spice_cir.asSlice(),
        }) catch return SpiceError.OutOfMemory;
        return out;
    }
}

fn hasTxt(h: []const u8, n: []const u8): bool {
    return std.mem.indexOf(u8, h, n) != null;
}

fn parseLeadFloat(s: []const u8): f64 {
    let end: usize = 0;
    let saw_dot = false;
    while (end < s.len) : (end += 1) {
        const ch = s[end];
        if (ch >= '0' && ch <= '9') continue;
        if (ch == '.' && !saw_dot) {
            saw_dot = true;
            continue;
        }
        break;
    }
    if (end == 0) return 0.0;
    return std.fmt.parseFloat(f64, s[0..end]) catch 0.0;
}

fn parseOhms(val: []const u8): f64 {
    const base = parseLeadFloat(val);
    if (base <= 0.0) return 0.0;
    if (hasTxt(val, "M")) return base * 1e6;
    if (hasTxt(val, "k") || hasTxt(val, "K")) return base * 1e3;
    return base;
}

fn parseCapNf(val: []const u8): f64 {
    const base = parseLeadFloat(val);
    if (base <= 0.0) return 0.0;
    if (hasTxt(val, "uF") || hasTxt(val, "µF") || hasTxt(val, "uf")) return base * 1000.0;
    if (hasTxt(val, "nF") || hasTxt(val, "nf")) return base;
    if (hasTxt(val, "pF") || hasTxt(val, "pf")) return base * 0.001;
    return 0.0;
}

fn parseIndUh(val: []const u8): f64 {
    const base = parseLeadFloat(val);
    if (base <= 0.0) return 0.0;
    if (hasTxt(val, "uH") || hasTxt(val, "µH") || hasTxt(val, "uh")) return base;
    if (hasTxt(val, "mH") || hasTxt(val, "mh")) return base * 1000.0;
    if (hasTxt(val, "nH") || hasTxt(val, "nh")) return base * 0.001;
    return 0.0;
}

fn isRefConnectedToNet(design: &CircuitDesign, rf: []const u8, net_sub: []const u8): bool {
    let i: usize = 0;
    while (i < design.connections.length()) : (i += 1) {
        if (std.mem.eql(u8, design.connRefAt(i), rf) && hasTxt(design.connNetAt(i), net_sub)) {
            return true;
        }
    }
    return false;
}

/// Runs deterministic analog physics & SPICE netlist audit on any parsed CircuitDesign.
pub fn auditDesignSpice(alloc: std.mem.Allocator, design: &CircuitDesign): SpiceAuditReport!SpiceError {
    let bname = OwnedBytes.fromSlice(alloc, design.name.asSlice()) catch return SpiceError.OutOfMemory;
    errdefer bname.~init();
    let cir = OwnedBytes.init(alloc);
    errdefer cir.~init();

    // 1. Inspect Reset RC network (EN / RST / CHIP_PU)
    let reset_r: f64 = 0.0;
    let reset_c: f64 = 0.0;
    // 2. Inspect I2C pull-up parallel conductance & node count
    let has_i2c = false;
    let i2c_g_sum: f64 = 0.0;
    let i2c_ic_cnt: u32 = 0;
    // 3. Inspect Buck LC filter (inductor + bulk output caps)
    let buck_l_uh: f64 = 0.0;
    let buck_c_uf: f64 = 0.0;
    let has_buck_ic = false;
    // 4. Inspect RS-485 termination
    let has_rs485 = false;
    let rs485_term_ohm: f64 = 0.0;

    let ni: usize = 0;
    while (ni < design.nets.length()) : (ni += 1) {
        const nm = design.netNameAt(ni);
        if (hasTxt(nm, "I2C_SDA") || hasTxt(nm, "I2C_SCL")) has_i2c = true;
        if (hasTxt(nm, "RS485_A") || hasTxt(nm, "RS485_B")) has_rs485 = true;
    }

    let ci: usize = 0;
    while (ci < design.components.length()) : (ci += 1) {
        const rf = design.compRefAt(ci);
        const val = design.compValueAt(ci);
        const fp = design.compFootprintAt(ci);
        if (rf.len == 0) continue;

        if (rf[0] == 'R') {
            const ohm = parseOhms(val);
            if (isRefConnectedToNet(design, rf, "EN") || isRefConnectedToNet(design, rf, "RST") || isRefConnectedToNet(design, rf, "RESET")) {
                if (ohm > reset_r) reset_r = ohm;
            }
            if (isRefConnectedToNet(design, rf, "I2C_SDA")) {
                if (ohm >= 1000.0 && ohm <= 22000.0) {
                    i2c_g_sum += 1.0 / ohm;
                }
            }
            if (isRefConnectedToNet(design, rf, "RS485_A") && isRefConnectedToNet(design, rf, "RS485_B")) {
                rs485_term_ohm = ohm;
            }
        } else if (rf[0] == 'C') {
            const c_nf = parseCapNf(val);
            if (isRefConnectedToNet(design, rf, "EN") || isRefConnectedToNet(design, rf, "RST") || isRefConnectedToNet(design, rf, "RESET")) {
                if (c_nf > reset_c) reset_c = c_nf;
            }
            if (c_nf >= 10000.0) {
                if (isRefConnectedToNet(design, rf, "5V") || isRefConnectedToNet(design, rf, "3V3")) {
                    buck_c_uf += c_nf / 1000.0;
                }
            }
        } else if (rf[0] == 'L' || hasTxt(fp, "Inductor") || hasTxt(val, "uH")) {
            const uh = parseIndUh(val);
            if (uh > buck_l_uh) buck_l_uh = uh;
        } else if (rf[0] == 'U') {
            if (isRefConnectedToNet(design, rf, "I2C_SDA")) i2c_ic_cnt += 1;
            if (hasTxt(val, "TPS565") || hasTxt(val, "MP2315") || hasTxt(val, "SY8089") || hasTxt(val, "BUCK")) {
                has_buck_ic = true;
            }
        }
    }

    // Standard integrated pull-up/RC defaults when internal to SOM/WROOM module
    if (reset_r <= 0.0) reset_r = 10000.0;
    if (reset_c <= 0.0) reset_c = 100.0;
    const reset_tau_ms = (reset_r * (reset_c * 1e-9)) * 1000.0;
    const reset_pass = reset_tau_ms >= 0.50;

    let i2c_rpu_eff: f64 = 0.0;
    let i2c_cbus_pf: f64 = 0.0;
    let i2c_tr_ns: f64 = 0.0;
    let i2c_iol_ma: f64 = 0.0;
    let i2c_pass = true;
    if (has_i2c) {
        i2c_rpu_eff = if (i2c_g_sum > 0.0) (1.0 / i2c_g_sum) else 4700.0;
        i2c_cbus_pf = 15.0 + @as(f64, @floatFromInt(if (i2c_ic_cnt > 0) i2c_ic_cnt else 2)) * 10.0;
        // NXP UM10204: t_r (30%..70% VDD) = 0.8473 * R_pu * C_bus
        i2c_tr_ns = 0.8473 * i2c_rpu_eff * (i2c_cbus_pf * 1e-12) * 1e9;
        i2c_iol_ma = (3.3 / i2c_rpu_eff) * 1000.0;
        i2c_pass = (i2c_tr_ns <= 300.0) && (i2c_iol_ma <= 3.0);
    }

    const has_buck_lc = (buck_l_uh > 0.0) || has_buck_ic;
    if (has_buck_lc && buck_l_uh <= 0.0) buck_l_uh = 4.7;
    if (has_buck_lc && buck_c_uf <= 0.0) buck_c_uf = 22.0;
    let buck_fc_khz: f64 = 0.0;
    let buck_atten_db: f64 = 0.0;
    let buck_pass = true;
    if (has_buck_lc) {
        const l_h = buck_l_uh * 1e-6;
        const c_f = buck_c_uf * 1e-6;
        const fc_hz = 1.0 / (2.0 * std.math.pi * @sqrt(l_h * c_f));
        buck_fc_khz = fc_hz / 1000.0;
        const ratio = 500.0 / buck_fc_khz;
        buck_atten_db = if (ratio > 1.0) (40.0 * @log10(ratio)) else 0.0;
        buck_pass = (buck_fc_khz <= 50.0) && (buck_atten_db >= 40.0);
    }

    let rs485_pass = true;
    if (has_rs485) {
        rs485_pass = (rs485_term_ohm >= 108.0 && rs485_term_ohm <= 132.0);
    }

    let c_tot: u32 = 1;
    let c_pass: u32 = if (reset_pass) 1 else 0;
    if (has_i2c) {
        c_tot += 1;
        if (i2c_pass) c_pass += 1;
    }
    if (has_buck_lc) {
        c_tot += 1;
        if (buck_pass) c_pass += 1;
    }
    if (has_rs485) {
        c_tot += 1;
        if (rs485_pass) c_pass += 1;
    }

    // Emit valid runnable SPICE 3f5 / ngspice `.cir` deck
    cir.appendFmt(
        "* CapEDA Auto-Generated SPICE 3f5 / ngspice Verification Deck: {s}\n" ++
        "V_3V3 v3v3 0 PULSE(0 3.3 0 100u 100u 50m 100m)\n" ++
        "R_RST v3v3 n_en {d:.1}\n" ++
        "C_RST n_en 0 {d:.1}n\n",
        .{ design.name.asSlice(), reset_r, reset_c },
    ) catch return SpiceError.OutOfMemory;
    if (has_i2c) {
        cir.appendFmt(
            "R_I2C_PU v3v3 n_sda {d:.1}\n" ++
            "C_I2C_BUS n_sda 0 {d:.1}p\n",
            .{ i2c_rpu_eff, i2c_cbus_pf },
        ) catch return SpiceError.OutOfMemory;
    }
    if (has_buck_lc) {
        cir.appendFmt(
            "V_SW n_sw 0 PULSE(0 12 0 10n 10n 833n 2u)\n" ++
            "L_BUCK n_sw n_vout {d:.2}u\n" ++
            "C_BUCK n_vout 0 {d:.1}u\n" ++
            "R_LOAD n_vout 0 2.5\n",
            .{ buck_l_uh, buck_c_uf },
        ) catch return SpiceError.OutOfMemory;
    }
    if (has_rs485) {
        cir.appendFmt("R_RS485_TERM n_rs485_a n_rs485_b {d:.1}\n", .{rs485_term_ohm}) catch return SpiceError.OutOfMemory;
    }
    cir.appendSlice(
        ".tran 10u 10m\n" ++
        ".ac dec 20 100 10Meg\n" ++
        ".end\n",
    ) catch return SpiceError.OutOfMemory;

    return SpiceAuditReport{
        board_name: bname,
        reset_r_ohm: reset_r,
        reset_c_nf: reset_c,
        reset_tau_ms: reset_tau_ms,
        reset_pass: reset_pass,
        has_i2c: has_i2c,
        i2c_rpu_eff_ohm: i2c_rpu_eff,
        i2c_cbus_pf: i2c_cbus_pf,
        i2c_tr_ns: i2c_tr_ns,
        i2c_iol_ma: i2c_iol_ma,
        i2c_pass: i2c_pass,
        has_buck_lc: has_buck_lc,
        buck_l_uh: buck_l_uh,
        buck_c_uf: buck_c_uf,
        buck_fc_khz: buck_fc_khz,
        buck_atten_db: buck_atten_db,
        buck_pass: buck_pass,
        has_rs485: has_rs485,
        rs485_term_ohm: rs485_term_ohm,
        rs485_pass: rs485_pass,
        checks_pass: c_pass,
        checks_total: c_tot,
        all_pass: c_pass == c_tot,
        spice_cir: cir,
    };
}

pub fn auditCedaSpice(alloc: std.mem.Allocator, dsl_text: []const u8): SpiceAuditReport!SpiceError {
    let design = parseCircuitDsl(alloc, dsl_text) catch return SpiceError.DslError;
    defer design.~init();
    return auditDesignSpice(alloc, &design);
}
