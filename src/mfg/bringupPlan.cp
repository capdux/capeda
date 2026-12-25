// src/mfg/bringupPlan.cp
// Automated Hardware Power-On Bring-Up, Test-Point & 5-Unit Factory QA Checklist Generator.
// Parses any `.ceda` design (nets, components, regulators, I2C/PCIe/HDMI/USB/RF/Audio ICs)
// plus live thermal budget to emit a zero-smoke, lab-ready `BRINGUP_CHECKLIST.md` & JSON:
//   - Stage 0: Unpowered Cold Resistance Short-Circuit Check (per power rail)
//   - Stage 1: Current-Limited Lab Supply Sequence & ±3% Voltage Window Table
//   - Stage 2: Bus Enumeration & Subsystem QA (I2C hex addresses, USB/UART, HDMI, NVMe, Wi-Fi 6, Audio/Mute)
//   - Stage 3: 5-Prototype Burn-In Thermal Soak Gate (IEC 62368-1 <= 48°C -> CapEDA Group Buy Unlock)
// 100% Strict-RAII compliant (zero raw manual heap allocations).

import std from "std";
import { OwnedBytes, ManagedVec } from "cap:col";
import { CircuitDesign } from "../dsl/circuit.cp";
import { parseCircuitDsl } from "../dsl/circuit.cp";
import { analyzeThermalBudget } from "../kicad/thermalBudget.cp";

pub err BringupError {
    OutOfMemory,
    DslParseError,
}

pub struct RailTestSpec {
    pub rail_off: usize,
    pub rail_len: usize,
    pub nominal_mv: u32,
    pub min_mv: u32,
    pub max_mv: u32,
    pub min_cold_ohm: u32,
}

pub struct QaCheckItem {
    pub stage: u8,
    pub code: []const u8,
    pub title_off: usize,
    pub title_len: usize,
    pub cmd_off: usize,
    pub cmd_len: usize,
}

pub struct BringupPlan {
    pub board_name: OwnedBytes,
    pub supply_voltage_mv: u32,
    pub bench_ilim_ma: u32,
    pub max_case_temp_c: f64,
    pub est_case_temp_c: f64,
    pub rails: ManagedVec<RailTestSpec>,
    pub checks: ManagedVec<QaCheckItem>,
    pub pool: OwnedBytes,

    ~init() {
        _.board_name.~init();
        _.rails.~init();
        _.checks.~init();
        _.pool.~init();
    }

    pub fn addRail(*_, name: []const u8, nominal_mv: u32): void!BringupError {
        // Deduplicate by rail name
        let i: usize = 0;
        while (i < _.rails.length()) : (i += 1) {
            if (std.mem.eql(u8, _.railNameAt(i), name)) return;
        }
        const off = _.pool.length();
        _.pool.appendSlice(name) catch return BringupError.OutOfMemory;
        const min_mv = (nominal_mv * 97) / 100;
        const max_mv = (nominal_mv * 103) / 100;
        const cold_ohm: u32 = if (nominal_mv >= 10000) 200 else if (nominal_mv >= 4500) 100 else 50;
        _.rails.push(RailTestSpec{
            rail_off: off,
            rail_len: name.len,
            nominal_mv: nominal_mv,
            min_mv: min_mv,
            max_mv: max_mv,
            min_cold_ohm: cold_ohm,
        }) catch return BringupError.OutOfMemory;
    }

    pub fn addCheck(*_, stage: u8, code: []const u8, title: []const u8, cmd: []const u8): void!BringupError {
        const t_off = _.pool.length();
        _.pool.appendSlice(title) catch return BringupError.OutOfMemory;
        const c_off = _.pool.length();
        _.pool.appendSlice(cmd) catch return BringupError.OutOfMemory;
        _.checks.push(QaCheckItem{
            stage: stage,
            code: code,
            title_off: t_off,
            title_len: title.len,
            cmd_off: c_off,
            cmd_len: cmd.len,
        }) catch return BringupError.OutOfMemory;
    }

    pub fn railNameAt(idx: usize): []const u8 {
        const r = _.rails.get(idx) ?? return "";
        return _.pool.asSlice()[r.rail_off .. r.rail_off + r.rail_len];
    }

    pub fn titleAt(idx: usize): []const u8 {
        const c = _.checks.get(idx) ?? return "";
        return _.pool.asSlice()[c.title_off .. c.title_off + c.title_len];
    }

    pub fn cmdAt(idx: usize): []const u8 {
        const c = _.checks.get(idx) ?? return "";
        return _.pool.asSlice()[c.cmd_off .. c.cmd_off + c.cmd_len];
    }

    pub fn hasCheckCode(code: []const u8): bool {
        let i: usize = 0;
        while (i < _.checks.length()) : (i += 1) {
            const c = _.checks.get(i) ?? continue;
            if (std.mem.eql(u8, c.code, code)) return true;
        }
        return false;
    }

    pub fn toJson(alloc: std.mem.Allocator): OwnedBytes!BringupError {
        let out = OwnedBytes.init(alloc);
        out.appendFmt(
            "{{\"board\":\"{s}\",\"supply_mv\":{d},\"bench_ilim_ma\":{d},\"est_case_temp_c\":{d:.1},\"max_case_temp_c\":{d:.1},\"power_rails_count\":{d},\"qa_checks_count\":{d},\"rails\":[",
            .{
                _.board_name.asSlice(),
                _.supply_voltage_mv,
                _.bench_ilim_ma,
                _.est_case_temp_c,
                _.max_case_temp_c,
                _.rails.length(),
                _.checks.length(),
            },
        ) catch return BringupError.OutOfMemory;

        let i: usize = 0;
        while (i < _.rails.length()) : (i += 1) {
            const r = _.rails.get(i) ?? continue;
            if (i > 0) out.appendSlice(",") catch return BringupError.OutOfMemory;
            out.appendFmt(
                "{{\"rail\":\"{s}\",\"nominal_mv\":{d},\"min_mv\":{d},\"max_mv\":{d},\"min_cold_ohm\":{d}}}",
                .{ _.railNameAt(i), r.nominal_mv, r.min_mv, r.max_mv, r.min_cold_ohm },
            ) catch return BringupError.OutOfMemory;
        }
        out.appendSlice("],\"checks\":[") catch return BringupError.OutOfMemory;

        let j: usize = 0;
        while (j < _.checks.length()) : (j += 1) {
            const c = _.checks.get(j) ?? continue;
            if (j > 0) out.appendSlice(",") catch return BringupError.OutOfMemory;
            out.appendFmt(
                "{{\"stage\":{d},\"code\":\"{s}\",\"title\":\"{s}\",\"verify\":\"{s}\"}}",
                .{ c.stage, c.code, _.titleAt(j), _.cmdAt(j) },
            ) catch return BringupError.OutOfMemory;
        }
        out.appendSlice("]}") catch return BringupError.OutOfMemory;
        return out;
    }

    pub fn toMarkdown(alloc: std.mem.Allocator): OwnedBytes!BringupError {
        let out = OwnedBytes.init(alloc);
        out.appendFmt(
            "# Hardware Power-On Bring-Up & Factory QA Checklist — `{s}`\n\n" ++
            "- **Lab Bench Supply Setup**: **{d:.1} V**, Current Limit **`I_LIM = {d} mA`** (auto-derived 1.15x typ draw)\n" ++
            "- **Thermal Soak Pass Gate**: Steady-state enclosure **`<= {d:.1} °C`** (predicted `{d:.1} °C`, IEC 62368-1)\n" ++
            "- **Coverage**: **{d}** power rail checks + **{d}** subsystem bring-up & factory QA gates\n\n" ++
            "## Stage 0 & 1 — Unpowered Short Check & Live Power Rail Windows\n\n" ++
            "| Power Rail | Unpowered R-to-GND | Nominal | Live Pass Window (±3%) |\n" ++
            "|---|---:|---:|---|\n",
            .{
                _.board_name.asSlice(),
                @as(f64, @floatFromInt(_.supply_voltage_mv)) / 1000.0,
                _.bench_ilim_ma,
                _.max_case_temp_c,
                _.est_case_temp_c,
                _.rails.length(),
                _.checks.length(),
            },
        ) catch return BringupError.OutOfMemory;

        let i: usize = 0;
        while (i < _.rails.length()) : (i += 1) {
            const r = _.rails.get(i) ?? continue;
            out.appendFmt(
                "| `{s}` | `>= {d} ohm` | {d:.2} V | {d:.2} V .. {d:.2} V |\n",
                .{
                    _.railNameAt(i),
                    r.min_cold_ohm,
                    @as(f64, @floatFromInt(r.nominal_mv)) / 1000.0,
                    @as(f64, @floatFromInt(r.min_mv)) / 1000.0,
                    @as(f64, @floatFromInt(r.max_mv)) / 1000.0,
                },
            ) catch return BringupError.OutOfMemory;
        }

        out.appendSlice("\n## Stage 2 & 3 — Subsystem Smoke Tests & 5-Unit Factory QA Gate\n\n| Stage | Code | Verification Item | Command / Pass Criterion |\n|---:|---|---|---|\n") catch return BringupError.OutOfMemory;

        let j: usize = 0;
        while (j < _.checks.length()) : (j += 1) {
            const c = _.checks.get(j) ?? continue;
            out.appendFmt("| S{d} | `{s}` | {s} | `{s}` |\n", .{ c.stage, c.code, _.titleAt(j), _.cmdAt(j) }) catch return BringupError.OutOfMemory;
        }
        return out;
    }
}

fn hasSub(hay: []const u8, needle: []const u8): bool {
    return std.mem.indexOf(u8, hay, needle) != null;
}

/// Generates a deterministic power-on bring-up and factory QA test plan directly from `design`.
pub fn generateBringupPlan(alloc: std.mem.Allocator, design: &CircuitDesign): BringupPlan!BringupError {
    let plan = BringupPlan{
        board_name: OwnedBytes.init(alloc),
        supply_voltage_mv: 5000,
        bench_ilim_ma: 400,
        max_case_temp_c: 48.0,
        est_case_temp_c: 32.0,
        rails: ManagedVec<RailTestSpec>.init(alloc),
        checks: ManagedVec<QaCheckItem>.init(alloc),
        pool: OwnedBytes.init(alloc),
    };
    errdefer plan.~init();

    plan.board_name.appendSlice(design.name.asSlice()) catch return BringupError.OutOfMemory;

    // Derive thermal & supply current limits from ThermalBudget engine
    let th_owned = analyzeThermalBudget(alloc, design, 25.0) catch return BringupError.OutOfMemory;
    plan.est_case_temp_c = th_owned.est_case_temp_typ_c;
    const typ_mw = th_owned.typ_total_mw;
    th_owned.~init();
    if (typ_mw > 0) {
        plan.bench_ilim_ma = (typ_mw * 115) / 500000;
        if (plan.bench_ilim_ma < 250) plan.bench_ilim_ma = 250;
    }

    // Enumerate every non-GND power rail directly from compiled netlist (supports explicit & named rails)
    let has_12v = false;
    let ni: usize = 0;
    while (ni < design.nets.length()) : (ni += 1) {
        const ne = design.nets.get(ni) ?? continue;
        const nname = design.netNameAt(ni);
        if (std.mem.eql(u8, nname, "GND") || std.mem.eql(u8, nname, "AGND") || hasSub(nname, "GND")) continue;
        let mv: u32 = ne.voltage_mv;
        if (mv == 0) {
            if (hasSub(nname, "12V")) {
                mv = 12000;
            } else if (hasSub(nname, "5V") || hasSub(nname, "VBUS") || hasSub(nname, "VSYS")) {
                mv = 5000;
            } else if (hasSub(nname, "3V3") || hasSub(nname, "VDD_DIG") || hasSub(nname, "VDD_ANA") || hasSub(nname, "VDD_MIC")) {
                mv = 3300;
            } else if (hasSub(nname, "VBAT")) {
                mv = 3700;
            }
        }
        if (mv == 0) continue;
        if (mv >= 10000) has_12v = true;
        plan.addRail(nname, mv)?;
    }

    if (has_12v) {
        plan.supply_voltage_mv = 12000;
        plan.bench_ilim_ma = if (plan.bench_ilim_ma > 600) plan.bench_ilim_ma else 850;
    }

    // Scan real BOM components to derive exact silicon & bus bring-up checks
    let has_rk3576 = false;
    let has_esp32 = false;
    let has_es7210 = false;
    let has_es8311 = false;
    let has_hym8563 = false;
    let has_ch224k = false;
    let has_hdmi = false;
    let has_nvme = false;
    let has_wifi6 = false;
    let has_mute = false;
    let has_ws2812 = false;

    let ci: usize = 0;
    while (ci < design.components.length()) : (ci += 1) {
        const pid = design.compPartIdAt(ci);
        const val = design.compValueAt(ci);
        if (hasSub(pid, "RK3576")) has_rk3576 = true;
        if (hasSub(pid, "ESP32")) has_esp32 = true;
        if (hasSub(pid, "ES7210")) has_es7210 = true;
        if (hasSub(pid, "ES8311")) has_es8311 = true;
        if (hasSub(pid, "HYM8563")) has_hym8563 = true;
        if (hasSub(pid, "CH224K")) has_ch224k = true;
        if (hasSub(pid, "HDMI")) has_hdmi = true;
        if (hasSub(pid, "M2_KeyM") || hasSub(val, "NVME")) has_nvme = true;
        if (hasSub(pid, "RTL8852BS")) has_wifi6 = true;
        if (hasSub(pid, "DPDT_Mute")) has_mute = true;
        if (hasSub(pid, "WS2812B")) has_ws2812 = true;
    }

    if (has_ch224k) {
        plan.addCheck(1, "QA_PD_12V", "USB-C PD 12V Sink Negotiation (CH224K)", "Measure VBUS_PD_12V = 12.0V +/-3% with 45W PD charger")?;
    }
    if (has_rk3576) {
        plan.addCheck(2, "QA_RK_BOOT", "RK3576 SOM Boot & MaskROM USB Enumeration", "rkdeveloptool ld -> Debian kernel boot via UART0 1.5Mbps")?;
    }
    if (has_esp32) {
        plan.addCheck(2, "QA_ESP_BOOT", "ESP32 USB-JTAG / UART0 Chip ID & Flash Verify", "esptool.py chip_id && idf.py flash monitor")?;
    }
    if (has_hym8563) {
        plan.addCheck(2, "QA_I2C_RTC", "HYM8563 RTC I2C Probe & 32.768kHz Drift Check", "i2cdetect -y 1 -> expect 0x51; hwclock -r persists off-power")?;
    }
    if (has_es7210) {
        plan.addCheck(2, "QA_I2C_ADC", "ES7210 4-Ch TDM Mic ADC & AEC Loopback Probe", "i2c_probe 0x40 ACK; capture 3x MEMS + Ch4 AEC ref")?;
    }
    if (has_es8311) {
        plan.addCheck(2, "QA_I2C_DAC", "ES8311 Audio DAC I2C Probe & 1kHz Sine Test", "i2c_probe 0x18 ACK; verify clean 1kHz speaker playback")?;
    }
    if (has_mute) {
        plan.addCheck(2, "QA_HW_MUTE", "Physical DPDT Hardware Mic-Mute Cutoff Test", "Slide switch -> VDD_MIC drops to 0.00V via 2.2k bleed")?;
    }
    if (has_hdmi) {
        plan.addCheck(2, "QA_HDMI_4K", "Mini-HDMI 2.1 4K60 Display + CEC + HPD Check", "modetest / xrandr -> 3840x2160@60Hz lock, 0 TMDS errors")?;
    }
    if (has_nvme) {
        plan.addCheck(2, "QA_NVME_PCIE", "M.2 2242 NVMe PCIe Gen2x1 Link & R/W Check", "lspci -vv | grep LnkSta (5GT/s x1) && fio 1GB verify")?;
    }
    if (has_wifi6) {
        plan.addCheck(2, "QA_WIFI6_BT", "RTL8852BS Wi-Fi 6 + BT 5.4 RF Throughput Check", "iperf3 >= 400Mbps over PA12 skylight; bluetoothctl scan")?;
    }
    if (has_ws2812) {
        plan.addCheck(2, "QA_LED_RING", "WS2812B Addressable Status / DOA LED Chain", "Cycle R/G/B/Cyan pattern; confirm all LEDs respond")?;
    }

    // Mandatory Stage 3 Group Buy Burn-In Gate
    plan.addCheck(3, "QA_THERMAL_SOAK", "30-Min Full-Load Passive Thermal Soak (IEC 62368-1)", "IR thermometer steady-state enclosure <= 48.0 C")?;
    plan.addCheck(3, "QA_GROUPBUY_5X", "CapEDA 5-Prototype Power-On Video Verification", "5/5 pilot units pass S0-S3 -> unlock Verified Group Buy")?;

    return plan;
}

pub fn generateCedaBringupPlan(alloc: std.mem.Allocator, dsl_source: []const u8): BringupPlan!BringupError {
    let design = parseCircuitDsl(alloc, dsl_source) catch return BringupError.DslParseError;
    defer design.~init();
    return generateBringupPlan(alloc, &design);
}
