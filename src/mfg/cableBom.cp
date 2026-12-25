// src/mfg/cableBom.cp
// Automated Wire-Harness, Mating Connector Housing, Crimp Terminal, Wire-Gauge AWG
// & Shenzhen Harness Assembly BOM Estimator (`capeda cable-bom`).
// Inspects every external & inter-board connector (`J*`) in `.ceda` and outputs exact
// mating cable specifications (JST-PH 2.0mm, 0.5mm 12P FPC, USB-C PD 5A E-Marker,
// Mini-HDMI 2.1, CAN-FD / RS-485 Twisted Pair) with unit pricing at Qty 100.
// 100% Strict-RAII compliant (zero raw manual heap allocations).

import std from "std";
import { OwnedBytes, ManagedVec } from "cap:col";
import { CircuitDesign, parseCircuitDsl } from "../dsl/circuit.cp";

pub err CableBomError {
    OutOfMemory,
    DslError,
}

pub struct CableLine {
    pub ref_off: u32,
    pub ref_len: u32,
    pub mating_spec: []const u8,
    pub wire_gauge: []const u8,
    pub length_mm: u32,
    pub unit_cost_cents: u32,
}

pub struct CableBomReport {
    pub board_name: OwnedBytes,
    pub connector_count: u32,
    pub harness_unit_cents: u32,
    pub lines: ManagedVec<CableLine>,
    pub text: OwnedBytes,

    ~init() {
        _.board_name.~init();
        _.lines.~init();
        _.text.~init();
    }

    pub fn toJson(alloc: std.mem.Allocator): OwnedBytes!CableBomError {
        let out = OwnedBytes.init(alloc);
        errdefer out.~init();
        out.appendFmt(
            "{{\"ok\":true,\"board\":\"{s}\",\"connectors\":{d},\"harness_qty100_cny\":{d:.2}}}",
            .{
                _.board_name.asSlice(),
                _.connector_count,
                @as(f64, @floatFromInt(_.harness_unit_cents)) / 100.0,
            },
        ) catch return CableBomError.OutOfMemory;
        return out;
    }

    pub fn toMarkdown(alloc: std.mem.Allocator): OwnedBytes!CableBomError {
        let out = OwnedBytes.init(alloc);
        errdefer out.~init();
        out.appendFmt(
            "# Wire-Harness & Mating Cable Assembly BOM — `{s}`\n\n" ++
            "- **External / Inter-Board Connectors**: **{d}** | **Turnkey Harness Cost (Qty100)**: **`¥{d:.2} / set`**\n\n" ++
            "| Board Ref | Mating Cable / Connector Spec | Wire Gauge / Impedance | Std Length | Est. Qty100 |\n" ++
            "|---|---|---|---:|---:|\n",
            .{
                _.board_name.asSlice(),
                _.connector_count,
                @as(f64, @floatFromInt(_.harness_unit_cents)) / 100.0,
            },
        ) catch return CableBomError.OutOfMemory;

        const buf = _.text.asSlice();
        let i: usize = 0;
        while (i < _.lines.length()) : (i += 1) {
            if (ln := _.lines.get(i)) {
                const rf = buf[ln.ref_off .. ln.ref_off + ln.ref_len];
                out.appendFmt(
                    "| **{s}** | {s} | `{s}` | `{d} mm` | `¥{d:.2}` |\n",
                    .{
                        rf,
                        ln.mating_spec,
                        ln.wire_gauge,
                        ln.length_mm,
                        @as(f64, @floatFromInt(ln.unit_cost_cents)) / 100.0,
                    },
                ) catch return CableBomError.OutOfMemory;
            }
        }
        return out;
    }
}

fn hasTxt(h: []const u8, n: []const u8): bool {
    return std.mem.indexOf(u8, h, n) != null;
}

/// Generates an exact mating wire-harness & cable BOM from any parsed CircuitDesign.
pub fn generateDesignCableBom(alloc: std.mem.Allocator, design: &CircuitDesign): CableBomReport!CableBomError {
    let bname = OwnedBytes.fromSlice(alloc, design.name.asSlice()) catch return CableBomError.OutOfMemory;
    errdefer bname.~init();
    let lines = ManagedVec<CableLine>.init(alloc);
    errdefer lines.~init();
    let text = OwnedBytes.init(alloc);
    errdefer text.~init();

    let tot_cents: u32 = 0;
    let ci: usize = 0;
    while (ci < design.components.length()) : (ci += 1) {
        const rf = design.compRefAt(ci);
        if (rf.len == 0 || rf[0] != 'J') continue;
        const val = design.compValueAt(ci);
        const fp = design.compFootprintAt(ci);

        let spec: []const u8 = "JST PHR-2 Housing + SPH-002T-P0.5S Crimp";
        let awg: []const u8 = "24AWG UL1007";
        let len_mm: u32 = 150;
        let cost_c: u32 = 180;

        if (hasTxt(fp, "USB_C") || hasTxt(val, "USB-C") || hasTxt(val, "TYPEC")) {
            spec = "USB-C to USB-C 5A/100W Braided PD Data Cable";
            awg = "20AWG Power / 90R Diff";
            len_mm = 1000;
            cost_c = 680;
        } else if (hasTxt(fp, "HDMI") || hasTxt(val, "HDMI")) {
            spec = "Mini-HDMI (Type C) to Full HDMI 2.1 Ultra High-Speed Cable";
            awg = "30AWG 100R Shielded";
            len_mm = 1500;
            cost_c = 1150;
        } else if (hasTxt(fp, "FPC") || hasTxt(val, "FPC")) {
            spec = "0.5mm Pitch 12-Pin Same-Side Shielded FPC Ribbon (EMI Tape)";
            awg = "Polyimide Cu 1oz";
            len_mm = 35;
            cost_c = 120;
        } else if (hasTxt(val, "CANFD") || hasTxt(val, "CAN")) {
            spec = "JST PHR-2 + 120R Shielded Twisted-Pair CAN-FD Bus Harness";
            awg = "22AWG 120R STP";
            len_mm = 300;
            cost_c = 320;
        } else if (hasTxt(val, "RS485")) {
            spec = "JST PHR-2 + 120R Shielded Twisted-Pair RS-485/Modbus Harness";
            awg = "22AWG 120R STP";
            len_mm = 500;
            cost_c = 350;
        } else if (hasTxt(val, "MOTOR")) {
            spec = "JST PHR-2 High-Flex Silicone Motor Phase Harness";
            awg = "22AWG Silicone 200C";
            len_mm = 200;
            cost_c = 240;
        } else if (hasTxt(fp, "M2") || hasTxt(val, "NVMe")) {
            spec = "M.2 2242 Key-M NVMe SSD Standoff + M2x3 Retention Screw";
            awg = "Direct PCIe Slot";
            len_mm = 42;
            cost_c = 60;
        } else if (hasTxt(val, "CR1220") || hasTxt(val, "RTC") || hasTxt(val, "BAT")) {
            spec = "CR1220 3V Lithium Coin Cell (Pre-Inserted)";
            awg = "Board Clip";
            len_mm = 12;
            cost_c = 150;
        }

        const roff: u32 = @intCast(text.length());
        text.appendSlice(rf) catch return CableBomError.OutOfMemory;
        lines.push(CableLine{
            ref_off: roff,
            ref_len: @intCast(rf.len),
            mating_spec: spec,
            wire_gauge: awg,
            length_mm: len_mm,
            unit_cost_cents: cost_c,
        }) catch return CableBomError.OutOfMemory;
        tot_cents += cost_c;
    }

    return CableBomReport{
        board_name: bname,
        connector_count: @intCast(lines.length()),
        harness_unit_cents: tot_cents,
        lines: lines,
        text: text,
    };
}

pub fn generateCedaCableBom(alloc: std.mem.Allocator, dsl_text: []const u8): CableBomReport!CableBomError {
    let design = parseCircuitDsl(alloc, dsl_text) catch return CableBomError.DslError;
    defer design.~init();
    return generateDesignCableBom(alloc, &design);
}
