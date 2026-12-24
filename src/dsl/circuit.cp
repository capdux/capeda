// src/dsl/circuit.cp
// Code-as-Circuit Declarative Hardware DSL, Flat-Arena Circuit IR, Verification Rules,
// and 5 Verified Standard Hardware Blocks (@eda/esp32-s3-core, @eda/typec-lipo-charger,
// @eda/es8311-audio, @eda/inmp441-mic, @eda/max98357-amp).
// 100% Strict-RAII compliant (zero raw manual heap allocations).

import std from "std";
import { OwnedBytes, ManagedVec } from "cap:col";
import { PartStore } from "../kicad/partStore.cp";

pub err CircuitError {
    OutOfMemory,
    InvalidSyntax,
    UnknownBlock,
    DuplicateReference,
    DuplicateGpio,
    InvalidPassiveValue,
    MissingUsbCcResistor,
    UnverifiedPart,
    EmptyDesign,
}

pub enum ConstraintKind: u8 {
    AntennaKeepout,
    DecoupleClose,
    DiffPair,
    EdgeConnector,
    KeepoutZone,
}

pub fn constraintKindName(kind: ConstraintKind): []const u8 {
    return switch (kind) {
        ConstraintKind.AntennaKeepout => "antenna_keepout",
        ConstraintKind.DecoupleClose => "decouple_close",
        ConstraintKind.DiffPair => "diff_pair",
        ConstraintKind.EdgeConnector => "edge_connector",
        ConstraintKind.KeepoutZone => "keepout_zone",
    };
}

pub struct ComponentEntry {
    pub ref_off: u32,
    pub ref_len: u32,
    pub part_id_off: u32,
    pub part_id_len: u32,
    pub lcsc_off: u32,
    pub lcsc_len: u32,
    pub val_off: u32,
    pub val_len: u32,
    pub fp_off: u32,
    pub fp_len: u32,
    pub x_mm: f64,
    pub y_mm: f64,
    pub rot_deg: f64,
    pub unit_price_cents: u32,
    pub is_basic: bool,
}

pub struct NetEntry {
    pub name_off: u32,
    pub name_len: u32,
    pub net_code: u32,
    pub is_power: bool,
    pub voltage_mv: u32,
}

pub struct ConnectionEntry {
    pub net_off: u32,
    pub net_len: u32,
    pub ref_off: u32,
    pub ref_len: u32,
    pub pin_off: u32,
    pub pin_len: u32,
    pub pin_name_off: u32,
    pub pin_name_len: u32,
}

pub struct ConstraintEntry {
    pub kind: ConstraintKind,
    pub target_off: u32,
    pub target_len: u32,
    pub aux_off: u32,
    pub aux_len: u32,
    pub value_mm: f64,
}

pub struct GpioBinding {
    pub macro_off: u32,
    pub macro_len: u32,
    pub net_off: u32,
    pub net_len: u32,
    pub comment_off: u32,
    pub comment_len: u32,
    pub gpio_num: i32,
}

pub struct DesignCheckReport {
    pub component_count: u32,
    pub net_count: u32,
    pub connection_count: u32,
    pub gpio_count: u32,
    pub constraint_count: u32,
    pub has_usb_c: bool,
    pub usb_cc_resistor_count: u32,
    pub has_antenna_keepout: bool,
    pub total_bom_cents: u32,
}

fn sliceEq(a: []const u8, b: []const u8): bool {
    return std.mem.eql(u8, a, b);
}

fn containsStr(haystack: []const u8, needle: []const u8): bool {
    if (needle.len == 0) return true;
    if (needle.len > haystack.len) return false;
    let i: usize = 0;
    const lim = haystack.len - needle.len + 1;
    while (i < lim) : (i += 1) {
        if (std.mem.eql(u8, haystack[i .. i + needle.len], needle)) return true;
    }
    return false;
}

fn trimWs(s: []const u8): []const u8 {
    let start: usize = 0;
    let end: usize = s.len;
    while (start < end && (s[start] == ' ' || s[start] == '\t' || s[start] == '\r' || s[start] == '\n')) : (start += 1) {}
    while (end > start && (s[end - 1] == ' ' || s[end - 1] == '\t' || s[end - 1] == '\r' || s[end - 1] == '\n')) : (end -= 1) {}
    return s[start..end];
}

fn stripQuotes(s: []const u8): []const u8 {
    if (s.len >= 2 && s[0] == '"' && s[s.len - 1] == '"') {
        return s[1 .. s.len - 1];
    }
    return s;
}

/// Validates passive resistor/capacitor values (rejects 0 or negative values).
pub fn isValidPassiveValue(val: []const u8): bool {
    if (val.len == 0) return false;
    if (val[0] == '-') return false;
    let has_nonzero_digit = false;
    let i: usize = 0;
    while (i < val.len) : (i += 1) {
        const c = val[i];
        if (c >= '1' && c <= '9') {
            has_nonzero_digit = true;
            break;
        }
    }
    return has_nonzero_digit;
}

/// Flat-arena declarative circuit design IR with deterministic `~init()`.
pub struct CircuitDesign {
    pub alloc: std.mem.Allocator,
    pub name: OwnedBytes,
    pub width_mm: f64,
    pub height_mm: f64,
    pub layers: u8,
    pub components: ManagedVec<ComponentEntry>,
    pub nets: ManagedVec<NetEntry>,
    pub connections: ManagedVec<ConnectionEntry>,
    pub constraints: ManagedVec<ConstraintEntry>,
    pub gpios: ManagedVec<GpioBinding>,
    pub text: OwnedBytes,
    pub next_r_idx: u32,
    pub next_c_idx: u32,
    pub next_u_idx: u32,
    pub next_j_idx: u32,
    pub next_d_idx: u32,

    pub static fn init(alloc: std.mem.Allocator, name: []const u8, width_mm: f64, height_mm: f64, layers: u8): CircuitDesign!CircuitError {
        const nm = OwnedBytes.fromSlice(alloc, name) catch return CircuitError.OutOfMemory;
        let design = CircuitDesign{
            alloc: alloc,
            name: nm,
            width_mm: width_mm,
            height_mm: height_mm,
            layers: layers,
            components: ManagedVec<ComponentEntry>.init(alloc),
            nets: ManagedVec<NetEntry>.init(alloc),
            connections: ManagedVec<ConnectionEntry>.init(alloc),
            constraints: ManagedVec<ConstraintEntry>.init(alloc),
            gpios: ManagedVec<GpioBinding>.init(alloc),
            text: OwnedBytes.init(alloc),
            next_r_idx: 1,
            next_c_idx: 1,
            next_u_idx: 1,
            next_j_idx: 1,
            next_d_idx: 1,
        };
        // Net 0 is always unconnected in KiCad; add GND and 3V3 as standard default nets on demand.
        return design;
    }

    fn internText(*_, s: []const u8): u32!CircuitError {
        const off: u32 = @intCast(_.text.length());
        _.text.appendSlice(s) catch return CircuitError.OutOfMemory;
        return off;
    }

    pub fn textSlice(off: u32, len: u32): []const u8 {
        if (len == 0) return "";
        const buf = _.text.asSlice();
        return buf[off .. off + len];
    }

    pub fn compRefAt(idx: usize): []const u8 {
        if (c := _.components.get(idx)) return _.textSlice(c.ref_off, c.ref_len);
        return "";
    }

    pub fn compPartIdAt(idx: usize): []const u8 {
        if (c := _.components.get(idx)) return _.textSlice(c.part_id_off, c.part_id_len);
        return "";
    }

    pub fn compLcscAt(idx: usize): []const u8 {
        if (c := _.components.get(idx)) return _.textSlice(c.lcsc_off, c.lcsc_len);
        return "";
    }

    pub fn compValueAt(idx: usize): []const u8 {
        if (c := _.components.get(idx)) return _.textSlice(c.val_off, c.val_len);
        return "";
    }

    pub fn compFootprintAt(idx: usize): []const u8 {
        if (c := _.components.get(idx)) return _.textSlice(c.fp_off, c.fp_len);
        return "";
    }

    pub fn netNameAt(idx: usize): []const u8 {
        if (n := _.nets.get(idx)) return _.textSlice(n.name_off, n.name_len);
        return "";
    }

    pub fn connNetAt(idx: usize): []const u8 {
        if (c := _.connections.get(idx)) return _.textSlice(c.net_off, c.net_len);
        return "";
    }

    pub fn connRefAt(idx: usize): []const u8 {
        if (c := _.connections.get(idx)) return _.textSlice(c.ref_off, c.ref_len);
        return "";
    }

    pub fn connPinAt(idx: usize): []const u8 {
        if (c := _.connections.get(idx)) return _.textSlice(c.pin_off, c.pin_len);
        return "";
    }

    pub fn connPinNameAt(idx: usize): []const u8 {
        if (c := _.connections.get(idx)) return _.textSlice(c.pin_name_off, c.pin_name_len);
        return "";
    }

    pub fn constraintTargetAt(idx: usize): []const u8 {
        if (c := _.constraints.get(idx)) return _.textSlice(c.target_off, c.target_len);
        return "";
    }

    pub fn constraintAuxAt(idx: usize): []const u8 {
        if (c := _.constraints.get(idx)) return _.textSlice(c.aux_off, c.aux_len);
        return "";
    }

    pub fn gpioMacroAt(idx: usize): []const u8 {
        if (g := _.gpios.get(idx)) return _.textSlice(g.macro_off, g.macro_len);
        return "";
    }

    pub fn gpioNetAt(idx: usize): []const u8 {
        if (g := _.gpios.get(idx)) return _.textSlice(g.net_off, g.net_len);
        return "";
    }

    pub fn gpioCommentAt(idx: usize): []const u8 {
        if (g := _.gpios.get(idx)) return _.textSlice(g.comment_off, g.comment_len);
        return "";
    }

    pub fn hasComponent(designator: []const u8): bool {
        let i: usize = 0;
        while (i < _.components.length()) : (i += 1) {
            if (sliceEq(_.compRefAt(i), designator)) return true;
        }
        return false;
    }

    pub fn findNetCode(name: []const u8): u32 {
        let i: usize = 0;
        while (i < _.nets.length()) : (i += 1) {
            if (sliceEq(_.netNameAt(i), name)) {
                if (n := _.nets.get(i)) return n.net_code;
            }
        }
        return 0;
    }

    pub fn ensureNet(*_, name: []const u8, is_power: bool, voltage_mv: u32): u32!CircuitError {
        const existing = _.findNetCode(name);
        if (existing != 0) return existing;
        const code: u32 = @intCast(_.nets.length() + 1);
        const off = _.internText(name)?;
        _.nets.push(NetEntry{
            name_off: off,
            name_len: @intCast(name.len),
            net_code: code,
            is_power: is_power,
            voltage_mv: voltage_mv,
        }) catch return CircuitError.OutOfMemory;
        return code;
    }

    pub fn addComponent(
        *_,
        designator: []const u8,
        part_id: []const u8,
        lcsc_id: []const u8,
        value: []const u8,
        footprint: []const u8,
        x_mm: f64,
        y_mm: f64,
        rot_deg: f64,
        unit_price_cents: u32,
        is_basic: bool,
    ): void!CircuitError {
        if (_.hasComponent(designator)) return CircuitError.DuplicateReference;
        if (designator.len > 0 && (designator[0] == 'R' || designator[0] == 'C')) {
            if (!isValidPassiveValue(value)) return CircuitError.InvalidPassiveValue;
        }

        const ref_off = _.internText(designator)?;
        const pid_off = _.internText(part_id)?;
        const lcsc_off = _.internText(lcsc_id)?;
        const val_off = _.internText(value)?;
        const fp_off = _.internText(footprint)?;

        _.components.push(ComponentEntry{
            ref_off: ref_off,
            ref_len: @intCast(designator.len),
            part_id_off: pid_off,
            part_id_len: @intCast(part_id.len),
            lcsc_off: lcsc_off,
            lcsc_len: @intCast(lcsc_id.len),
            val_off: val_off,
            val_len: @intCast(value.len),
            fp_off: fp_off,
            fp_len: @intCast(footprint.len),
            x_mm: x_mm,
            y_mm: y_mm,
            rot_deg: rot_deg,
            unit_price_cents: unit_price_cents,
            is_basic: is_basic,
        }) catch return CircuitError.OutOfMemory;
    }

    pub fn connectPin(*_, net_name: []const u8, comp_ref: []const u8, pin_num: []const u8, pin_name: []const u8): void!CircuitError {
        const is_pwr = sliceEq(net_name, "GND") || sliceEq(net_name, "3V3") || sliceEq(net_name, "VBUS_5V") || sliceEq(net_name, "VBAT");
        let mv: u32 = 0;
        if (sliceEq(net_name, "3V3")) mv = 3300;
        if (sliceEq(net_name, "VBUS_5V")) mv = 5000;
        if (sliceEq(net_name, "VBAT")) mv = 3700;
        * = _.ensureNet(net_name, is_pwr, mv)?;

        const net_off = _.internText(net_name)?;
        const ref_off = _.internText(comp_ref)?;
        const pin_off = _.internText(pin_num)?;
        const pname_off = _.internText(pin_name)?;
        _.connections.push(ConnectionEntry{
            net_off: net_off,
            net_len: @intCast(net_name.len),
            ref_off: ref_off,
            ref_len: @intCast(comp_ref.len),
            pin_off: pin_off,
            pin_len: @intCast(pin_num.len),
            pin_name_off: pname_off,
            pin_name_len: @intCast(pin_name.len),
        }) catch return CircuitError.OutOfMemory;
    }

    pub fn addConstraint(*_, kind: ConstraintKind, target_ref: []const u8, aux_ref: []const u8, value_mm: f64): void!CircuitError {
        const t_off = _.internText(target_ref)?;
        const a_off = _.internText(aux_ref)?;
        _.constraints.push(ConstraintEntry{
            kind: kind,
            target_off: t_off,
            target_len: @intCast(target_ref.len),
            aux_off: a_off,
            aux_len: @intCast(aux_ref.len),
            value_mm: value_mm,
        }) catch return CircuitError.OutOfMemory;
    }

    pub fn bindGpio(*_, macro_name: []const u8, gpio_num: i32, net_name: []const u8, comment: []const u8): void!CircuitError {
        // Strict GPIO conflict check
        let i: usize = 0;
        while (i < _.gpios.length()) : (i += 1) {
            if (g := _.gpios.get(i)) {
                if (g.gpio_num == gpio_num) return CircuitError.DuplicateGpio;
            }
        }
        * = _.ensureNet(net_name, false, 3300)?;
        const m_off = _.internText(macro_name)?;
        const n_off = _.internText(net_name)?;
        const c_off = _.internText(comment)?;
        _.gpios.push(GpioBinding{
            macro_off: m_off,
            macro_len: @intCast(macro_name.len),
            net_off: n_off,
            net_len: @intCast(net_name.len),
            comment_off: c_off,
            comment_len: @intCast(comment.len),
            gpio_num: gpio_num,
        }) catch return CircuitError.OutOfMemory;
    }

    fn allocRef(*_, prefix: u8, counter: *u32, buf: *[16]u8): []const u8 {
        const idx = counter.*;
        counter.* = idx + 1;
        return std.fmt.bufPrint(buf, "{c}{d}", .{ prefix, idx }) catch "X0";
    }

    /// Instantiates one of the 5 verified standard `@eda/*` hardware blocks at `(cx, cy)`.
    pub fn addStandardBlock(*_, block_name: []const u8, cx: f64, cy: f64): void!CircuitError {
        let rb1: [16]u8 = undefined;
        let rb2: [16]u8 = undefined;
        let rb3: [16]u8 = undefined;
        let rb4: [16]u8 = undefined;
        let rb5: [16]u8 = undefined;
        let rb6: [16]u8 = undefined;

        if (sliceEq(block_name, "@eda/esp32-s3-core")) {
            const u_mcu = _.allocRef('U', &_.next_u_idx, &rb1);
            const r_en = _.allocRef('R', &_.next_r_idx, &rb2);
            const c_en = _.allocRef('C', &_.next_c_idx, &rb3);
            const c_dec1 = _.allocRef('C', &_.next_c_idx, &rb4);
            const c_dec2 = _.allocRef('C', &_.next_c_idx, &rb5);

            _.addComponent(u_mcu, "Espressif:ESP32-S3-WROOM-1", "C2913202", "ESP32-S3-WROOM-1-N16R8", "Espressif:ESP32-S3-WROOM-1", cx, cy, 0.0, 1650, false)?;
            _.addComponent(r_en, "Passive:R_0402_10K", "C25744", "10k", "Resistor_SMD:R_0402_1005Metric", cx - 12.0, cy - 2.0, 0.0, 1, true)?;
            _.addComponent(c_en, "Passive:C_0402_100nF", "C1525", "100nF", "Capacitor_SMD:C_0402_1005Metric", cx - 12.0, cy + 1.0, 0.0, 1, true)?;
            _.addComponent(c_dec1, "Passive:C_0603_10uF", "C19702", "10uF", "Capacitor_SMD:C_0603_1608Metric", cx - 12.0, cy - 6.0, 0.0, 3, true)?;
            _.addComponent(c_dec2, "Passive:C_0402_100nF", "C1525", "100nF", "Capacitor_SMD:C_0402_1005Metric", cx - 12.0, cy - 8.5, 0.0, 1, true)?;

            _.connectPin("GND", u_mcu, "1", "GND")?;
            _.connectPin("3V3", u_mcu, "2", "3V3")?;
            _.connectPin("MCU_EN", u_mcu, "3", "EN")?;
            _.connectPin("USB_DM", u_mcu, "13", "IO19_USB_DN")?;
            _.connectPin("USB_DP", u_mcu, "14", "IO20_USB_DP")?;
            _.connectPin("GND", u_mcu, "40", "GND")?;
            _.connectPin("GND", u_mcu, "41", "EPAD_GND")?;

            _.connectPin("3V3", r_en, "1", "1")?;
            _.connectPin("MCU_EN", r_en, "2", "2")?;
            _.connectPin("MCU_EN", c_en, "1", "1")?;
            _.connectPin("GND", c_en, "2", "2")?;
            _.connectPin("3V3", c_dec1, "1", "1")?;
            _.connectPin("GND", c_dec1, "2", "2")?;
            _.connectPin("3V3", c_dec2, "1", "1")?;
            _.connectPin("GND", c_dec2, "2", "2")?;

            _.addConstraint(ConstraintKind.AntennaKeepout, u_mcu, "F.Cu,B.Cu", 18.0)?;
            _.addConstraint(ConstraintKind.DecoupleClose, c_dec2, u_mcu, 3.0)?;
            _.addConstraint(ConstraintKind.DiffPair, "USB_DP", "USB_DM", 90.0)?;
            return;
        }

        if (sliceEq(block_name, "@eda/typec-lipo-charger")) {
            const j_usb = _.allocRef('J', &_.next_j_idx, &rb1);
            const r_cc1 = _.allocRef('R', &_.next_r_idx, &rb2);
            const r_cc2 = _.allocRef('R', &_.next_r_idx, &rb3);
            const u_esd = _.allocRef('D', &_.next_d_idx, &rb4);
            const u_chg = _.allocRef('U', &_.next_u_idx, &rb5);
            const u_ldo = _.allocRef('U', &_.next_u_idx, &rb6);
            let rb7: [16]u8 = undefined;
            let rb8: [16]u8 = undefined;
            const c_in = _.allocRef('C', &_.next_c_idx, &rb7);
            const c_out = _.allocRef('C', &_.next_c_idx, &rb8);

            _.addComponent(j_usb, "Connector:USB_C_Receptacle_USB2.0_16P", "C2765186", "USB-C-16P", "Connector_USB:USB_C_Receptacle_HRO_TYPE-C-31-M-12", cx, cy, 0.0, 110, true)?;
            _.addComponent(r_cc1, "Passive:R_0402_5.1K", "C25905", "5.1k", "Resistor_SMD:R_0402_1005Metric", cx - 6.0, cy - 4.0, 0.0, 1, true)?;
            _.addComponent(r_cc2, "Passive:R_0402_5.1K", "C25905", "5.1k", "Resistor_SMD:R_0402_1005Metric", cx + 6.0, cy - 4.0, 0.0, 1, true)?;
            _.addComponent(u_esd, "Protection:USBLC6-2SC6", "C7519", "USBLC6-2SC6", "Package_TO_SOT_SMD:SOT-23-6", cx, cy - 7.5, 0.0, 65, true)?;
            _.addComponent(u_chg, "Power:TP4056", "C16581", "TP4056", "Package_SO:SOIC-8-1EP_3.9x4.9mm_P1.27mm_EP2.41x3.3mm", cx - 12.0, cy - 8.0, 0.0, 45, true)?;
            _.addComponent(u_ldo, "Power:ME6211C33M5G", "C82942", "ME6211C33M5G", "Package_TO_SOT_SMD:SOT-23-5", cx + 12.0, cy - 8.0, 0.0, 28, true)?;
            _.addComponent(c_in, "Passive:C_0603_10uF", "C19702", "10uF", "Capacitor_SMD:C_0603_1608Metric", cx + 16.0, cy - 6.0, 0.0, 3, true)?;
            _.addComponent(c_out, "Passive:C_0603_10uF", "C19702", "10uF", "Capacitor_SMD:C_0603_1608Metric", cx + 16.0, cy - 10.0, 0.0, 3, true)?;

            _.connectPin("VBUS_5V", j_usb, "A4", "VBUS")?;
            _.connectPin("GND", j_usb, "A1", "GND")?;
            _.connectPin("USB_CC1", j_usb, "A5", "CC1")?;
            _.connectPin("USB_CC2", j_usb, "B5", "CC2")?;
            _.connectPin("USB_DP", j_usb, "A6", "DP1")?;
            _.connectPin("USB_DM", j_usb, "A7", "DN1")?;

            _.connectPin("USB_CC1", r_cc1, "1", "1")?;
            _.connectPin("GND", r_cc1, "2", "2")?;
            _.connectPin("USB_CC2", r_cc2, "1", "1")?;
            _.connectPin("GND", r_cc2, "2", "2")?;

            _.connectPin("USB_DP", u_esd, "1", "IO1")?;
            _.connectPin("GND", u_esd, "2", "GND")?;
            _.connectPin("USB_DM", u_esd, "3", "IO2")?;
            _.connectPin("VBUS_5V", u_esd, "5", "VBUS")?;

            _.connectPin("VBUS_5V", u_chg, "4", "VCC")?;
            _.connectPin("VBAT", u_chg, "5", "BAT")?;
            _.connectPin("GND", u_chg, "3", "GND")?;

            _.connectPin("VBUS_5V", u_ldo, "1", "VIN")?;
            _.connectPin("GND", u_ldo, "2", "GND")?;
            _.connectPin("VBUS_5V", u_ldo, "3", "CE")?;
            _.connectPin("3V3", u_ldo, "5", "VOUT")?;

            _.connectPin("VBUS_5V", c_in, "1", "1")?;
            _.connectPin("GND", c_in, "2", "2")?;
            _.connectPin("3V3", c_out, "1", "1")?;
            _.connectPin("GND", c_out, "2", "2")?;

            _.addConstraint(ConstraintKind.EdgeConnector, j_usb, "BOTTOM", 0.0)?;
            _.addConstraint(ConstraintKind.DecoupleClose, c_out, u_ldo, 2.5)?;
            return;
        }

        if (sliceEq(block_name, "@eda/es8311-audio")) {
            const u_codec = _.allocRef('U', &_.next_u_idx, &rb1);
            const c_vdd = _.allocRef('C', &_.next_c_idx, &rb2);

            _.addComponent(u_codec, "Audio:ES8311", "C2920990", "ES8311", "Package_DFN_QFN:QFN-20-1EP_3x3mm_P0.4mm_EP1.65x1.65mm", cx, cy, 0.0, 320, false)?;
            _.addComponent(c_vdd, "Passive:C_0402_100nF", "C1525", "100nF", "Capacitor_SMD:C_0402_1005Metric", cx + 4.5, cy, 0.0, 1, true)?;

            _.connectPin("3V3", u_codec, "1", "PVDD")?;
            _.connectPin("GND", u_codec, "21", "EPAD_GND")?;
            _.connectPin("I2C_SDA", u_codec, "14", "CDATA")?;
            _.connectPin("I2C_SCL", u_codec, "13", "CCLK")?;
            _.connectPin("I2S_MCLK", u_codec, "2", "MCLK")?;
            _.connectPin("I2S_BCLK", u_codec, "4", "SCLK")?;
            _.connectPin("I2S_WS", u_codec, "5", "LRCK")?;
            _.connectPin("I2S_DOUT", u_codec, "3", "DSDIN")?;
            _.connectPin("I2S_DIN", u_codec, "6", "ASDOUT")?;

            _.connectPin("3V3", c_vdd, "1", "1")?;
            _.connectPin("GND", c_vdd, "2", "2")?;
            _.addConstraint(ConstraintKind.DecoupleClose, c_vdd, u_codec, 2.5)?;
            return;
        }

        if (sliceEq(block_name, "@eda/inmp441-mic")) {
            const u_mic = _.allocRef('U', &_.next_u_idx, &rb1);
            const c_mic = _.allocRef('C', &_.next_c_idx, &rb2);

            _.addComponent(u_mic, "Audio:INMP441", "C2895154", "INMP441", "Sensor_Audio:InvenSense_INMP441", cx, cy, 0.0, 480, false)?;
            _.addComponent(c_mic, "Passive:C_0402_100nF", "C1525", "100nF", "Capacitor_SMD:C_0402_1005Metric", cx + 4.0, cy, 0.0, 1, true)?;

            _.connectPin("3V3", u_mic, "7", "VDD")?;
            _.connectPin("GND", u_mic, "9", "GND")?;
            _.connectPin("GND", u_mic, "2", "L_R")?;
            _.connectPin("I2S_BCLK", u_mic, "4", "SCK")?;
            _.connectPin("I2S_WS", u_mic, "3", "WS")?;
            _.connectPin("I2S_DIN", u_mic, "1", "SD")?;

            _.connectPin("3V3", c_mic, "1", "1")?;
            _.connectPin("GND", c_mic, "2", "2")?;
            _.addConstraint(ConstraintKind.DecoupleClose, c_mic, u_mic, 2.0)?;
            return;
        }

        if (sliceEq(block_name, "@eda/max98357-amp")) {
            const u_amp = _.allocRef('U', &_.next_u_idx, &rb1);
            const c_amp = _.allocRef('C', &_.next_c_idx, &rb2);

            _.addComponent(u_amp, "Audio:MAX98357A", "C2682619", "MAX98357A", "Package_DFN_QFN:TQFN-16-1EP_3x3mm_P0.5mm_EP1.23x1.23mm", cx, cy, 0.0, 650, false)?;
            _.addComponent(c_amp, "Passive:C_0603_10uF", "C19702", "10uF", "Capacitor_SMD:C_0603_1608Metric", cx - 4.5, cy, 0.0, 3, true)?;

            _.connectPin("VBUS_5V", u_amp, "7", "VDD")?;
            _.connectPin("GND", u_amp, "3", "GND")?;
            _.connectPin("I2S_BCLK", u_amp, "16", "BCLK")?;
            _.connectPin("I2S_WS", u_amp, "14", "LRCLK")?;
            _.connectPin("I2S_DOUT", u_amp, "1", "DIN")?;
            _.connectPin("SPK_P", u_amp, "9", "OUTP")?;
            _.connectPin("SPK_N", u_amp, "10", "OUTN")?;

            _.connectPin("VBUS_5V", c_amp, "1", "1")?;
            _.connectPin("GND", c_amp, "2", "2")?;
            _.addConstraint(ConstraintKind.DecoupleClose, c_amp, u_amp, 2.5)?;
            return;
        }

        return CircuitError.UnknownBlock;
    }

    /// Runs deterministic electrical & anti-hallucination verification rules on the design.
    pub fn verify(store_opt: (&PartStore)?): DesignCheckReport!CircuitError {
        if (_.components.length() == 0) return CircuitError.EmptyDesign;

        let has_usb_c = false;
        let cc_resistors: u32 = 0;
        let total_bom: u32 = 0;

        let i: usize = 0;
        while (i < _.components.length()) : (i += 1) {
            const c = _.components.get(i) ?? continue;
            const pid = _.compPartIdAt(i);
            const val = _.compValueAt(i);
            total_bom += c.unit_price_cents;

            if (containsStr(pid, "USB_C")) {
                has_usb_c = true;
            }
            if (sliceEq(val, "5.1k") || sliceEq(val, "5.1K")) {
                cc_resistors += 1;
            }

            if (store := store_opt) {
                let rec = store.findByPartId(pid) catch return CircuitError.UnverifiedPart;
                rec.~init();
            }
        }

        // Classic hardware pitfall rule: USB-C receptacle MUST have >= 2x 5.1k CC resistors
        if (has_usb_c && cc_resistors < 2) {
            return CircuitError.MissingUsbCcResistor;
        }

        let has_ant = false;
        let k: usize = 0;
        while (k < _.constraints.length()) : (k += 1) {
            if (con := _.constraints.get(k)) {
                if (con.kind == ConstraintKind.AntennaKeepout) has_ant = true;
            }
        }

        return DesignCheckReport{
            component_count: @intCast(_.components.length()),
            net_count: @intCast(_.nets.length()),
            connection_count: @intCast(_.connections.length()),
            gpio_count: @intCast(_.gpios.length()),
            constraint_count: @intCast(_.constraints.length()),
            has_usb_c: has_usb_c,
            usb_cc_resistor_count: cc_resistors,
            has_antenna_keepout: has_ant,
            total_bom_cents: total_bom,
        };
    }

    ~init() {
        _.name.~init();
        _.components.~init();
        _.nets.~init();
        _.connections.~init();
        _.constraints.~init();
        _.gpios.~init();
        _.text.~init();
    }
}

fn splitNextToken(line: []const u8, pos: *usize): []const u8 {
    let i = pos.*;
    while (i < line.len && (line[i] == ' ' || line[i] == '\t')) : (i += 1) {}
    if (i >= line.len) {
        pos.* = i;
        return "";
    }
    if (line[i] == '"') {
        const start = i;
        i += 1;
        while (i < line.len && line[i] != '"') : (i += 1) {}
        if (i < line.len) i += 1;
        pos.* = i;
        return line[start..i];
    }
    const start = i;
    while (i < line.len && line[i] != ' ' && line[i] != '\t') : (i += 1) {}
    pos.* = i;
    return line[start..i];
}

fn parseFloatToken(tok: []const u8): f64 {
    return std.fmt.parseFloat(f64, tok) catch 0.0;
}

fn parseIntToken(tok: []const u8): i32 {
    return std.fmt.parseInt(i32, tok, 10) catch 0;
}

/// Parses a declarative `.ceda` Code-as-Circuit script into a verified `CircuitDesign`.
/// Supported statements:
///   board "<name>" <w> <h> <layers>
///   use <@eda/block> at <x> <y>
///   gpio <MACRO_NAME> <gpio_num> <net_name>
///   constraint <antenna_keepout|decouple_close|diff_pair|edge_connector> <target> <aux> <mm>
pub fn parseCircuitDsl(alloc: std.mem.Allocator, source: []const u8): CircuitDesign!CircuitError {
    let design = CircuitDesign.init(alloc, "untitled", 60.0, 50.0, 2)?;
    let line_start: usize = 0;

    while (line_start <= source.len) {
        let line_end = line_start;
        while (line_end < source.len && source[line_end] != '\n') : (line_end += 1) {}
        const raw_line = trimWs(source[line_start..line_end]);
        line_start = line_end + 1;

        if (raw_line.len == 0 || raw_line[0] == '#') continue;
        if (raw_line.len >= 2 && raw_line[0] == '/' && raw_line[1] == '/') continue;

        let pos: usize = 0;
        const kw = splitNextToken(raw_line, &pos);

        if (sliceEq(kw, "board")) {
            const nm = stripQuotes(splitNextToken(raw_line, &pos));
            const w = parseFloatToken(splitNextToken(raw_line, &pos));
            const h = parseFloatToken(splitNextToken(raw_line, &pos));
            const l = parseIntToken(splitNextToken(raw_line, &pos));
            if (nm.len > 0) {
                design.name.clear();
                design.name.appendSlice(nm) catch return CircuitError.OutOfMemory;
            }
            if (w > 0.0) design.width_mm = w;
            if (h > 0.0) design.height_mm = h;
            if (l >= 2 && l <= 16) design.layers = @intCast(l);
        } else if (sliceEq(kw, "use")) {
            const block_name = splitNextToken(raw_line, &pos);
            const at_kw = splitNextToken(raw_line, &pos);
            if (!sliceEq(at_kw, "at")) return CircuitError.InvalidSyntax;
            const x = parseFloatToken(splitNextToken(raw_line, &pos));
            const y = parseFloatToken(splitNextToken(raw_line, &pos));
            design.addStandardBlock(block_name, x, y)?;
        } else if (sliceEq(kw, "gpio")) {
            const macro_name = splitNextToken(raw_line, &pos);
            const num = parseIntToken(splitNextToken(raw_line, &pos));
            const net_name = splitNextToken(raw_line, &pos);
            if (macro_name.len == 0 || net_name.len == 0) return CircuitError.InvalidSyntax;
            design.bindGpio(macro_name, num, net_name, "DSL GPIO binding")?;
        } else if (sliceEq(kw, "constraint")) {
            const kind_tok = splitNextToken(raw_line, &pos);
            const target = splitNextToken(raw_line, &pos);
            const aux = splitNextToken(raw_line, &pos);
            const val = parseFloatToken(splitNextToken(raw_line, &pos));
            const kind = if (sliceEq(kind_tok, "antenna_keepout"))
                ConstraintKind.AntennaKeepout
            else if (sliceEq(kind_tok, "decouple_close"))
                ConstraintKind.DecoupleClose
            else if (sliceEq(kind_tok, "diff_pair"))
                ConstraintKind.DiffPair
            else if (sliceEq(kind_tok, "edge_connector"))
                ConstraintKind.EdgeConnector
            else
                ConstraintKind.KeepoutZone;
            design.addConstraint(kind, target, aux, val)?;
        } else {
            return CircuitError.InvalidSyntax;
        }
    }
    return design;
}
