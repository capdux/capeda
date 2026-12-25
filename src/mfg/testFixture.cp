// src/mfg/testFixture.cp
// Production ICT (Bed-of-Nails Pogo-Pin) & FCT (Automated Factory Functional Test) Fixture Planner.
// Scans any `.ceda` circuit design to synthesize a Shenzhen SMT/Group-Buy factory test fixture spec:
//   - Assigns 1.0mm ENIG pogo-pin test points (`TP1..TPN`, >=2.54mm center pitch) for every power rail,
//     boot/flash strap, USB/UART console, I2C sensor bus, I2S audio bus, and high-speed clock/enable net.
//   - Computes Power-Rail / Programming / Peripheral test coverage percentages.
//   - Estimates automated FCT cycle time per unit (seconds) & CNC FR-4/Acrylic bed-of-nails jig NRE.
// 100% Strict-RAII compliant (zero raw manual heap allocations).

import std from "std";
import { OwnedBytes, ManagedVec } from "cap:col";
import { CircuitDesign, parseCircuitDsl } from "../dsl/circuit.cp";

pub err TestFixtureError {
    OutOfMemory,
    DslParseError,
}

pub enum ProbeDomain: u8 {
    PowerRail,
    GroundRef,
    FlashBoot,
    CommBus,
    AudioRf,
}

pub fn probeDomainLabel(d: ProbeDomain): []const u8 {
    return switch (d) {
        ProbeDomain.PowerRail => "POWER_RAIL",
        ProbeDomain.GroundRef => "GND_REF",
        ProbeDomain.FlashBoot => "FLASH_BOOT",
        ProbeDomain.CommBus => "COMM_BUS",
        ProbeDomain.AudioRf => "AUDIO_RF",
    };
}

pub struct TestPointSpec {
    pub tp_index: u32,
    pub net_off: u32,
    pub net_len: u32,
    pub domain: ProbeDomain,
    pub pogo_tip: []const u8,
    pub check_rule: []const u8,
}

pub struct FactoryTestFixturePlan {
    pub board_name: OwnedBytes,
    pub total_nets: u32,
    pub probe_count: u32,
    pub power_probes: u32,
    pub flash_probes: u32,
    pub bus_probes: u32,
    pub coverage_pct: u32,
    pub fct_cycle_sec: u32,
    pub jig_nre_cny: u32,
    pub min_pitch_mm: f64,
    pub pad_diam_mm: f64,
    pub points: ManagedVec<TestPointSpec>,
    pub pool: OwnedBytes,

    ~init() {
        _.board_name.~init();
        _.points.~init();
        _.pool.~init();
    }

    pub fn netAt(idx: usize): []const u8 {
        if (tp := _.points.get(idx)) return _.pool.asSlice()[tp.net_off .. tp.net_off + tp.net_len];
        return "";
    }

    pub fn toJson(alloc: std.mem.Allocator): OwnedBytes!TestFixtureError {
        let out = OwnedBytes.init(alloc);
        out.appendFmt(
            "{{\"board\":\"{s}\",\"total_nets\":{d},\"probe_count\":{d}," ++
            "\"power_probes\":{d},\"flash_probes\":{d},\"bus_probes\":{d}," ++
            "\"coverage_pct\":{d},\"fct_cycle_sec\":{d},\"jig_nre_cny\":{d}," ++
            "\"pogo_pad_mm\":{d:.2},\"min_pitch_mm\":{d:.2}}}",
            .{
                _.board_name.asSlice(),
                _.total_nets,
                _.probe_count,
                _.power_probes,
                _.flash_probes,
                _.bus_probes,
                _.coverage_pct,
                _.fct_cycle_sec,
                _.jig_nre_cny,
                _.pad_diam_mm,
                _.min_pitch_mm,
            },
        ) catch return TestFixtureError.OutOfMemory;
        return out;
    }

    pub fn toMarkdown(alloc: std.mem.Allocator): OwnedBytes!TestFixtureError {
        let out = OwnedBytes.init(alloc);
        const unit_jig_100 = (@as(f64, @floatFromInt(_.jig_nre_cny))) / 100.0;
        const unit_jig_500 = (@as(f64, @floatFromInt(_.jig_nre_cny))) / 500.0;

        out.appendFmt(
            "# Production ICT Bed-of-Nails & FCT Factory Test Fixture Plan — `{s}`\n\n" ++
            "- **Spring Pogo-Pin Probes**: **{d} Test Points** (Power `{d}` | Flash/Boot `{d}` | Bus/Audio `{d}`)\n" ++
            "- **Key-Net ICT Coverage**: **{d}%** (Pad Ø`{d:.2} mm` ENIG, Unmasked Bottom-Side, Pitch ≥ `{d:.2} mm`)\n" ++
            "- **Automated FCT Cycle Time**: **~{d} sec / PCBA** (~{d} boards/hour per test station)\n" ++
            "- **CNC FR-4/Acrylic Clam-Shell Jig NRE**: **¥{d}** (Amortized: ¥{d:.2}/pc @100 pcs, ¥{d:.2}/pc @500 pcs)\n\n" ++
            "## 1. Bed-of-Nails Pogo-Pin Assignment Table\n\n" ++
            "| Test Point | Target Net | Domain | Pogo Tip | Automated ICT / FCT Verification |\n" ++
            "|---|---|---|---|---|\n",
            .{
                _.board_name.asSlice(),
                _.probe_count,
                _.power_probes,
                _.flash_probes,
                _.bus_probes,
                _.coverage_pct,
                _.pad_diam_mm,
                _.min_pitch_mm,
                _.fct_cycle_sec,
                if (_.fct_cycle_sec > 0) (3600 / _.fct_cycle_sec) else 60,
                _.jig_nre_cny,
                unit_jig_100,
                unit_jig_500,
            },
        ) catch return TestFixtureError.OutOfMemory;

        let i: usize = 0;
        while (i < _.points.length()) : (i += 1) {
            const tp = _.points.get(i) ?? continue;
            out.appendFmt(
                "| `TP{d}` | `{s}` | `{s}` | `{s}` | {s} |\n",
                .{ tp.tp_index, _.netAt(i), probeDomainLabel(tp.domain), tp.pogo_tip, tp.check_rule },
            ) catch return TestFixtureError.OutOfMemory;
        }

        out.appendSlice(
            "\n## 2. Automated Factory FCT Sequence (Pass/Fail Barcode Label Gate)\n\n" ++
            "1. **Unpowered ICT Short/Open Scan (1.5s)**: Verify all power rails > 100 Ω to GND before engaging 5V/PD relay.\n" ++
            "2. **Current-Limited Power-On & Rail Window (2.0s)**: Ramp bench relay with 1.5A ILIM; log every rail within ±3%.\n" ++
            "3. **Firmware Flash & Serial MAC Burn (6–12s)**: Auto-flash factory test image over USB/UART pogo pins; bind QR barcode.\n" ++
            "4. **Peripheral Loopback & RF RSSI Check (5–10s)**: Verify I2C ACK table, audio/mic loopback or HDMI/PCIe link-up, Wi-Fi RSSI > -55 dBm.\n",
        ) catch return TestFixtureError.OutOfMemory;
        return out;
    }
}

fn hasAny(name: []const u8, sub: []const u8): bool {
    return std.mem.indexOf(u8, name, sub) != null;
}

fn classifyTestNet(net_name: []const u8, is_power: bool): ProbeDomain? {
    if (std.mem.eql(u8, net_name, "GND") || std.mem.eql(u8, net_name, "AGND") || std.mem.eql(u8, net_name, "DGND")) {
        return ProbeDomain.GroundRef;
    }
    if (is_power || hasAny(net_name, "VDD") || hasAny(net_name, "VBUS") || hasAny(net_name, "VSYS") ||
        hasAny(net_name, "VCC") || hasAny(net_name, "3V3") || hasAny(net_name, "5V") || hasAny(net_name, "1V8")) {
        return ProbeDomain.PowerRail;
    }
    if (hasAny(net_name, "USB_D") || hasAny(net_name, "UART") || hasAny(net_name, "BOOT") ||
        hasAny(net_name, "RESET") || hasAny(net_name, "PWR_KEY") || hasAny(net_name, "EN") ||
        hasAny(net_name, "SWD")) {
        return ProbeDomain.FlashBoot;
    }
    if (hasAny(net_name, "I2C") || hasAny(net_name, "SPI") || hasAny(net_name, "HDMI") ||
        hasAny(net_name, "PCIE") || hasAny(net_name, "CC1") || hasAny(net_name, "CC2")) {
        return ProbeDomain.CommBus;
    }
    if (hasAny(net_name, "I2S") || hasAny(net_name, "MIC") || hasAny(net_name, "SPK") ||
        hasAny(net_name, "MUTE") || hasAny(net_name, "LED")) {
        return ProbeDomain.AudioRf;
    }
    return null;
}

fn tipForDomain(d: ProbeDomain): []const u8 {
    return switch (d) {
        ProbeDomain.PowerRail => "P75-B1 Crown (2A)",
        ProbeDomain.GroundRef => "P75-E2 Cone (3A)",
        ProbeDomain.FlashBoot => "P75-J1 Round (1A)",
        ProbeDomain.CommBus => "P50-B1 Spear (Fine)",
        ProbeDomain.AudioRf => "P75-J1 Round (1A)",
    };
}

fn ruleForDomain(d: ProbeDomain): []const u8 {
    return switch (d) {
        ProbeDomain.PowerRail => "Unpowered R>100Ω to GND; Powered ±3% voltage window",
        ProbeDomain.GroundRef => "Kelvin 4-wire ground reference (<20mΩ contact)",
        ProbeDomain.FlashBoot => "Auto-boot strap / USB DFU enumeration & firmware flash",
        ProbeDomain.CommBus => "Pull-up / I2C ACK / High-speed link-up verify",
        ProbeDomain.AudioRf => "1kHz tone loopback / Mute switch & LED visual verify",
    };
}

pub fn generateDesignTestFixture(alloc: std.mem.Allocator, design: &CircuitDesign): FactoryTestFixturePlan!TestFixtureError {
    let bname = OwnedBytes.init(alloc);
    bname.appendSlice(design.name.asSlice()) catch return TestFixtureError.OutOfMemory;

    let points = ManagedVec<TestPointSpec>.init(alloc);
    let pool = OwnedBytes.init(alloc);
    let tp_idx: u32 = 1;
    let pwr_cnt: u32 = 0;
    let fl_cnt: u32 = 0;
    let bus_cnt: u32 = 0;

    let i: usize = 0;
    while (i < design.nets.length()) : (i += 1) {
        const net = design.nets.get(i) ?? continue;
        const nname = design.netNameAt(i);
        const dom_opt = classifyTestNet(nname, net.is_power);
        if (dom_opt == null) continue;
        const dom = dom_opt ?? ProbeDomain.CommBus;
        const off: u32 = @intCast(pool.length());
        pool.appendSlice(nname) catch {
            bname.~init();
            points.~init();
            pool.~init();
            return TestFixtureError.OutOfMemory;
        };
        points.push(TestPointSpec{
            tp_index: tp_idx,
            net_off: off,
            net_len: @intCast(nname.len),
            domain: dom,
            pogo_tip: tipForDomain(dom),
            check_rule: ruleForDomain(dom),
        }) catch {
            bname.~init();
            points.~init();
            pool.~init();
            return TestFixtureError.OutOfMemory;
        };
        tp_idx += 1;
        switch (dom) {
            ProbeDomain.PowerRail, ProbeDomain.GroundRef => pwr_cnt += 1,
            ProbeDomain.FlashBoot => fl_cnt += 1,
            ProbeDomain.CommBus, ProbeDomain.AudioRf => bus_cnt += 1,
        }
    }

    const total_nets: u32 = @intCast(design.nets.length());
    const pcount: u32 = @intCast(points.length());
    const cov: u32 = if (total_nets > 0) @min(100, (pcount * 100) / total_nets) else 0;
    const cycle_s: u32 = 12 + (pcount / 2);
    const jig_cny: u32 = 680 + (pcount * 18);

    return FactoryTestFixturePlan{
        board_name: bname,
        total_nets: total_nets,
        probe_count: pcount,
        power_probes: pwr_cnt,
        flash_probes: fl_cnt,
        bus_probes: bus_cnt,
        coverage_pct: cov,
        fct_cycle_sec: cycle_s,
        jig_nre_cny: jig_cny,
        min_pitch_mm: 2.54,
        pad_diam_mm: 1.00,
        points: points,
        pool: pool,
    };
}

pub fn generateCedaTestFixture(alloc: std.mem.Allocator, ceda_src: []const u8): FactoryTestFixturePlan!TestFixtureError {
    let design = parseCircuitDsl(alloc, ceda_src) catch return TestFixtureError.DslParseError;
    defer design.~init();
    return generateDesignTestFixture(alloc, &design);
}
