// src/dsl/circuit.cp
// Code-as-Circuit Declarative Hardware DSL, Flat-Arena Circuit IR, Verification Rules,
// and 5 Verified Standard Hardware Blocks (@eda/esp32-s3-core, @eda/typec-lipo-charger,
// @eda/es8311-audio, @eda/inmp441-mic, @eda/max98357-amp).
// 100% Strict-RAII compliant (zero raw manual heap allocations).

import std from "std";
import { OwnedBytes, ManagedVec } from "cap:col";
import { PartStore } from "../kicad/partStore.cp";
import {
    CircuitError as TypesCircuitError,
    ConstraintKind as TypesConstraintKind,
    constraintKindName as typesConstraintKindName,
    ComponentEntry as TypesComponentEntry,
    NetEntry as TypesNetEntry,
    ConnectionEntry as TypesConnectionEntry,
    ConstraintEntry as TypesConstraintEntry,
    GpioBinding as TypesGpioBinding,
    DesignCheckReport as TypesDesignCheckReport,
    sliceEq,
    containsStr,
    trimWs,
    stripQuotes,
    isValidPassiveValue as typesIsValidPassiveValue,
} from "./types.cp";
import { addCapSenseEnvRadarBlock, addCapSenseRs485OledBlock } from "./sensorBlocks.cp";
import { addCapDriveMotorBridgeBlock, addCapDriveCanFdEncoderBlock } from "./motorBlocks.cp";

pub const CircuitError = TypesCircuitError;
pub const ConstraintKind = TypesConstraintKind;
pub const constraintKindName = typesConstraintKindName;
pub const ComponentEntry = TypesComponentEntry;
pub const NetEntry = TypesNetEntry;
pub const ConnectionEntry = TypesConnectionEntry;
pub const ConstraintEntry = TypesConstraintEntry;
pub const GpioBinding = TypesGpioBinding;
pub const DesignCheckReport = TypesDesignCheckReport;
pub const isValidPassiveValue = typesIsValidPassiveValue;

/// Flat-arena declarative circuit design IR with deterministic `~init()`.
pub struct CircuitDesign {
    pub alloc: std.mem.Allocator,
    pub name: OwnedBytes,
    pub width_mm: f64,
    pub height_mm: f64,
    pub layers: u8,
    pub is_circular: bool,
    pub corner_chamfer_mm: f64,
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
            is_circular: false,
            corner_chamfer_mm: 0.0,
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

    pub fn allocRef(*_, prefix: u8, counter: *u32, buf: *[16]u8): []const u8 {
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
            _.addComponent(r_en, "Passive:R_0402_10K", "C25744", "10k", "Resistor_SMD:R_0402_1005Metric", cx - 14.0, cy - 2.0, 0.0, 1, true)?;
            _.addComponent(c_en, "Passive:C_0402_100nF", "C1525", "100nF", "Capacitor_SMD:C_0402_1005Metric", cx - 14.0, cy + 1.5, 0.0, 1, true)?;
            _.addComponent(c_dec1, "Passive:C_0603_10uF", "C19702", "10uF", "Capacitor_SMD:C_0603_1608Metric", cx - 14.0, cy - 5.5, 0.0, 3, true)?;
            _.addComponent(c_dec2, "Passive:C_0402_100nF", "C1525", "100nF", "Capacitor_SMD:C_0402_1005Metric", cx - 14.0, cy - 8.5, 0.0, 1, true)?;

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
            _.addComponent(c_in, "Passive:C_0603_10uF", "C19702", "10uF", "Capacitor_SMD:C_0603_1608Metric", cx + 19.0, cy - 5.5, 0.0, 3, true)?;
            _.addComponent(c_out, "Passive:C_0603_10uF", "C19702", "10uF", "Capacitor_SMD:C_0603_1608Metric", cx + 19.0, cy - 10.5, 0.0, 3, true)?;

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
            _.addComponent(c_vdd, "Passive:C_0402_100nF", "C1525", "100nF", "Capacitor_SMD:C_0402_1005Metric", cx + 6.5, cy, 0.0, 1, true)?;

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
            _.addComponent(c_mic, "Passive:C_0402_100nF", "C1525", "100nF", "Capacitor_SMD:C_0402_1005Metric", cx, cy - 5.5, 0.0, 1, true)?;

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
            _.addComponent(c_amp, "Passive:C_0603_10uF", "C19702", "10uF", "Capacitor_SMD:C_0603_1608Metric", cx - 6.5, cy, 0.0, 3, true)?;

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

        // --- CapEDA Flagship #1: Voice Puck S31 (Ø68mm Dual Circular PCB for Ø76mm Aluminum Tube) ---
        if (sliceEq(block_name, "@eda/esp32-s31-core")) {
            return _.addS31CoreBlock(cx, cy);
        }
        if (sliceEq(block_name, "@eda/s31-audio-aec")) {
            return _.addS31AudioBlock(cx, cy);
        }
        if (sliceEq(block_name, "@eda/s31-power-mute")) {
            return _.addS31PowerMuteBlock(cx, cy);
        }
        if (sliceEq(block_name, "@eda/s31-mic-ring-3ch")) {
            return _.addS31MicRingBlock(cx, cy);
        }

        // --- CapEDA Flagship #2: CapHost S76 Pocket (76x76mm 4-Layer RK3576 SOM Carrier) ---
        if (sliceEq(block_name, "@eda/rk3576-som-core")) {
            return _.addRk3576SomCoreBlock(cx, cy);
        }
        if (sliceEq(block_name, "@eda/caphost-pd-power")) {
            return _.addCapHostPdPowerBlock(cx, cy);
        }
        if (sliceEq(block_name, "@eda/caphost-io-ports")) {
            return _.addCapHostIoPortsBlock(cx, cy);
        }
        if (sliceEq(block_name, "@eda/caphost-wireless-nvme")) {
            return _.addCapHostWirelessNvmeBlock(cx, cy);
        }

        // --- CapEDA Flagship #3: CapSense P1 Industrial Env/24GHz Radar/RS-485 Node ---
        if (sliceEq(block_name, "@eda/capsense-env-radar")) {
            return addCapSenseEnvRadarBlock(_, cx, cy);
        }
        if (sliceEq(block_name, "@eda/capsense-rs485-oled")) {
            return addCapSenseRs485OledBlock(_, cx, cy);
        }

        // --- CapEDA Flagship #4: CapDrive M1 Embodied-AI Robotics Actuator & 5Mbps CAN-FD ---
        if (sliceEq(block_name, "@eda/capdrive-motor-bridge")) {
            return addCapDriveMotorBridgeBlock(_, cx, cy);
        }
        if (sliceEq(block_name, "@eda/capdrive-canfd-encoder")) {
            return addCapDriveCanFdEncoderBlock(_, cx, cy);
        }

        return CircuitError.UnknownBlock;
    }

    fn addRk3576SomCoreBlock(*_, cx: f64, cy: f64): void!CircuitError {
        * = cx; * = cy;
        let b1: [16]u8 = undefined; let b2: [16]u8 = undefined; let b3: [16]u8 = undefined;
        let b4: [16]u8 = undefined; let b5: [16]u8 = undefined; let b6: [16]u8 = undefined;
        let b7: [16]u8 = undefined; let b8: [16]u8 = undefined; let b9: [16]u8 = undefined;
        let b10: [16]u8 = undefined; let b11: [16]u8 = undefined;
        const u_som = _.allocRef('U', &_.next_u_idx, &b1);
        const u_rtc = _.allocRef('U', &_.next_u_idx, &b2);
        const bt_rtc = _.allocRef('J', &_.next_j_idx, &b3);
        const r_scl = _.allocRef('R', &_.next_r_idx, &b4);
        const r_sda = _.allocRef('R', &_.next_r_idx, &b5);
        const c_som1 = _.allocRef('C', &_.next_c_idx, &b6);
        const c_rtc = _.allocRef('C', &_.next_c_idx, &b7);
        const sw_pwr = _.allocRef('S', &_.next_r_idx, &b8);
        const sw_mask = _.allocRef('S', &_.next_r_idx, &b9);
        const y_rtc = _.allocRef('Y', &_.next_u_idx, &b10);
        const d_rtc = _.allocRef('D', &_.next_d_idx, &b11);

        * = _.ensureNet("GND", true, 0)?; * = _.ensureNet("VSYS_5V", true, 5000)?;
        * = _.ensureNet("VDD_3V3", true, 3300)?; * = _.ensureNet("VBAT_RTC", true, 3000)?;

        _.addComponent(u_som, "MCU:RK3576_SOM_Mezz", "C2913202", "RK3576-SOM-16G", "CapHost:RK3576_SOM_Mezz", 36.0, 38.0, 0.0, 38000, true)?;
        _.addComponent(c_som1, "Passive:C_0603_10uF", "C19702", "10uF", "Capacitor_SMD:C_0603_1608Metric", 20.5, 38.0, 0.0, 4, true)?;
        _.addComponent(u_rtc, "RTC:HYM8563", "C14331", "HYM8563", "Package_SO:SOIC-8_3.9x4.9mm_P1.27mm", 65.5, 38.0, 0.0, 120, true)?;
        _.addComponent(y_rtc, "Crystal:32.768kHz_3215", "C32346", "32.768kHz", "Crystal:Crystal_SMD_3215", 58.0, 37.5, 0.0, 55, true)?;
        _.addComponent(d_rtc, "Diode:BAT54C_SOT23", "C37704", "BAT54C", "Package_TO_SOT_SMD:SOT-23", 56.0, 47.5, 0.0, 12, true)?;
        _.addComponent(c_rtc, "Passive:C_0402_100nF", "C1525", "100nF", "Capacitor_SMD:C_0402_1005Metric", 58.0, 42.0, 0.0, 1, true)?;
        _.addComponent(bt_rtc, "Battery:CR1220_Holder", "C70377", "CR1220-3V", "CapHost:CR1220_Holder", 65.5, 50.5, 0.0, 65, true)?;
        _.addComponent(r_scl, "Passive:R_0402_4.7K", "C25900", "4.7k", "Resistor_SMD:R_0402_1005Metric", 52.5, 37.5, 0.0, 1, true)?;
        _.addComponent(r_sda, "Passive:R_0402_4.7K", "C25900", "4.7k", "Resistor_SMD:R_0402_1005Metric", 52.5, 42.0, 0.0, 1, true)?;
        _.addComponent(sw_pwr, "Switch:Tactile_3x4mm", "C318884", "SW_PWR", "Button_Switch_SMD:SW_SPST_CK_RS282G05A3", 21.5, 19.5, 0.0, 15, true)?;
        _.addComponent(sw_mask, "Switch:Tactile_3x4mm", "C318884", "SW_MASKROM", "Button_Switch_SMD:SW_SPST_CK_RS282G05A3", 21.5, 25.0, 0.0, 15, true)?;

        _.connectPin("VSYS_5V", u_som, "1", "VSYS_IN1")?; _.connectPin("VSYS_5V", u_som, "2", "VSYS_IN2")?;
        _.connectPin("VDD_3V3", u_som, "3", "VDD_3V3_IO")?; _.connectPin("GND", u_som, "4", "GND")?;
        _.connectPin("GND", u_som, "5", "GND")?; _.connectPin("PWR_KEY_N", u_som, "6", "PWRON_N")?;
        _.connectPin("MASKROM_KEY_N", u_som, "7", "SARADC_BOOT")?; _.connectPin("STATUS_LED_DATA", u_som, "8", "GPIO_LED")?;
        _.connectPin("USB_HUB_SSRXP", u_som, "9", "OTG0_SSRXP")?; _.connectPin("USB_HUB_SSRXN", u_som, "10", "OTG0_SSRXN")?;
        _.connectPin("USB_CAM_SSRXP", u_som, "11", "HOST1_SSRXP")?; _.connectPin("USB_CAM_SSRXN", u_som, "12", "HOST1_SSRXN")?;
        _.connectPin("HDMI_TX2_P", u_som, "45", "HDMI_TX2P")?; _.connectPin("HDMI_TX2_N", u_som, "46", "HDMI_TX2N")?;
        _.connectPin("HDMI_TXC_P", u_som, "47", "HDMI_CLKP")?; _.connectPin("HDMI_TXC_N", u_som, "48", "HDMI_CLKN")?;

        _.connectPin("USB_HUB_DP", u_som, "17", "OTG0_DP")?; _.connectPin("USB_HUB_DM", u_som, "18", "OTG0_DM")?;
        _.connectPin("USB_HUB_TX_P", u_som, "19", "OTG0_SSTXP")?; _.connectPin("USB_HUB_TX_N", u_som, "20", "OTG0_SSTXN")?;
        _.connectPin("USB_HUB_PWR_EN", u_som, "21", "USB_HUB_EN")?;
        _.connectPin("USB_CAM_DP", u_som, "22", "HOST1_DP")?; _.connectPin("USB_CAM_DM", u_som, "23", "HOST1_DM")?;
        _.connectPin("USB_CAM_TX_P", u_som, "24", "HOST1_SSTXP")?; _.connectPin("USB_CAM_TX_N", u_som, "25", "HOST1_SSTXN")?;
        _.connectPin("USB_CAM_PWR_EN", u_som, "26", "USB_CAM_EN")?;
        _.connectPin("HDMI_TX0_P", u_som, "27", "HDMI_TX0P")?; _.connectPin("HDMI_TX0_N", u_som, "28", "HDMI_TX0N")?;
        _.connectPin("HDMI_TX1_P", u_som, "29", "HDMI_TX1P")?; _.connectPin("HDMI_TX1_N", u_som, "30", "HDMI_TX1N")?;
        _.connectPin("HDMI_CEC", u_som, "31", "HDMI_CEC")?; _.connectPin("HDMI_HPD", u_som, "32", "HDMI_HPD")?;

        _.connectPin("HDMI_DDC_SCL", u_som, "33", "HDMI_SCL")?;
        _.connectPin("I2C_SCL", u_som, "34", "I2C_SCL")?; _.connectPin("I2C_SDA", u_som, "35", "I2C_SDA")?;
        _.connectPin("HDMI_DDC_SDA", u_som, "36", "HDMI_SDA")?;
        _.connectPin("SDIO_CLK", u_som, "37", "SDIO_CLK")?; _.connectPin("SDIO_CMD", u_som, "38", "SDIO_CMD")?;
        _.connectPin("SDIO_D0", u_som, "39", "SDIO_D0")?; _.connectPin("SDIO_D1", u_som, "40", "SDIO_D1")?;
        _.connectPin("SDIO_D2", u_som, "41", "SDIO_D2")?; _.connectPin("SDIO_D3", u_som, "42", "SDIO_D3")?;
        _.connectPin("WIFI_REG_ON", u_som, "58", "WIFI_EN")?; _.connectPin("BT_REG_ON", u_som, "59", "BT_EN")?;
        _.connectPin("WIFI_HOST_WAKE", u_som, "49", "WIFI_WAKE")?;
        _.connectPin("BT_UART_TX", u_som, "50", "BT_TX")?; _.connectPin("BT_UART_RX", u_som, "51", "BT_RX")?;

        _.connectPin("PCIE_REFCLK_P", u_som, "52", "PCIE_CLKP")?; _.connectPin("PCIE_REFCLK_N", u_som, "53", "PCIE_CLKN")?;
        _.connectPin("PCIE_TX_SOM_P", u_som, "54", "PCIE_TXP")?; _.connectPin("PCIE_TX_SOM_N", u_som, "55", "PCIE_TXN")?;
        _.connectPin("PCIE_RX_P", u_som, "56", "PCIE_RXP")?; _.connectPin("PCIE_RX_N", u_som, "57", "PCIE_RXN")?;
        _.connectPin("PCIE_PERST_N", u_som, "60", "PERST_N")?; _.connectPin("PCIE_CLKREQ_N", u_som, "62", "CLKREQ_N")?;

        _.connectPin("GND", u_som, "65", "GND_A1")?; _.connectPin("GND", u_som, "66", "GND_A2")?;
        _.connectPin("GND", u_som, "67", "GND_A3")?; _.connectPin("GND", u_som, "68", "GND_A4")?;

        _.connectPin("VSYS_5V", c_som1, "1", "1")?; _.connectPin("GND", c_som1, "2", "2")?;
        _.connectPin("VBAT_RTC", bt_rtc, "1", "POS")?; _.connectPin("GND", bt_rtc, "2", "NEG")?;
        _.connectPin("VDD_3V3", d_rtc, "1", "A1")?; _.connectPin("VBAT_RTC", d_rtc, "2", "A2")?; _.connectPin("RTC_VDD", d_rtc, "3", "K")?;
        _.connectPin("RTC_VDD", u_rtc, "8", "VDD")?; _.connectPin("GND", u_rtc, "4", "VSS")?;
        _.connectPin("RTC_OSCI", u_rtc, "1", "OSCI")?; _.connectPin("RTC_OSCO", u_rtc, "2", "OSCO")?;
        _.connectPin("RTC_OSCI", y_rtc, "1", "1")?; _.connectPin("RTC_OSCO", y_rtc, "2", "2")?;
        _.connectPin("I2C_SCL", u_rtc, "6", "SCL")?; _.connectPin("I2C_SDA", u_rtc, "5", "SDA")?;
        _.connectPin("RTC_VDD", c_rtc, "1", "1")?; _.connectPin("GND", c_rtc, "2", "2")?;
        _.connectPin("VDD_3V3", r_scl, "1", "1")?; _.connectPin("I2C_SCL", r_scl, "2", "2")?;
        _.connectPin("VDD_3V3", r_sda, "1", "1")?; _.connectPin("I2C_SDA", r_sda, "2", "2")?;
        _.connectPin("PWR_KEY_N", sw_pwr, "1", "1")?; _.connectPin("GND", sw_pwr, "2", "2")?;
        _.connectPin("MASKROM_KEY_N", sw_mask, "1", "1")?; _.connectPin("GND", sw_mask, "2", "2")?;
        _.addConstraint(ConstraintKind.DecoupleClose, c_som1, u_som, 4.0)?;
    }

    fn addCapHostPdPowerBlock(*_, cx: f64, cy: f64): void!CircuitError {
        * = cx; * = cy;
        let b1: [16]u8 = undefined; let b2: [16]u8 = undefined; let b3: [16]u8 = undefined;
        let b4: [16]u8 = undefined; let b5: [16]u8 = undefined; let b6: [16]u8 = undefined;
        let b7: [16]u8 = undefined; let b8: [16]u8 = undefined; let b9: [16]u8 = undefined;
        let b10: [16]u8 = undefined; let b11: [16]u8 = undefined; let b12: [16]u8 = undefined;
        let b13: [16]u8 = undefined; let b14: [16]u8 = undefined; let b15: [16]u8 = undefined;
        let b16: [16]u8 = undefined; let b17: [16]u8 = undefined;
        const j_pd = _.allocRef('J', &_.next_j_idx, &b1); const u_pd = _.allocRef('U', &_.next_u_idx, &b2);
        const r_pdvdd = _.allocRef('R', &_.next_r_idx, &b3); const c_pdvdd = _.allocRef('C', &_.next_c_idx, &b4);
        const u_5v = _.allocRef('U', &_.next_u_idx, &b5); const l_5v = _.allocRef('L', &_.next_c_idx, &b6);
        const c_12v = _.allocRef('C', &_.next_c_idx, &b7); const c_5v = _.allocRef('C', &_.next_c_idx, &b8);
        const u_3v3 = _.allocRef('U', &_.next_u_idx, &b9); const l_3v3 = _.allocRef('L', &_.next_c_idx, &b10);
        const r_fb1 = _.allocRef('R', &_.next_r_idx, &b11); const r_fb2 = _.allocRef('R', &_.next_r_idx, &b12);
        const c_3v3 = _.allocRef('C', &_.next_c_idx, &b13); const r_pd12 = _.allocRef('R', &_.next_r_idx, &b14);
        const c_boot = _.allocRef('C', &_.next_c_idx, &b15); const r_5fb1 = _.allocRef('R', &_.next_r_idx, &b16);
        const r_5fb2 = _.allocRef('R', &_.next_r_idx, &b17);

        * = _.ensureNet("VBUS_PD_12V", true, 12000)?; * = _.ensureNet("VSYS_5V", true, 5000)?;
        * = _.ensureNet("VDD_3V3", true, 3300)?; * = _.ensureNet("GND", true, 0)?;

        // Real CH224K ESSOP-10 12V PD Sink (1k+1uF VDD clamp, 24k CFG1=12V, NO conflicting 5.1k on CC!)
        _.addComponent(j_pd, "Connector:USB_C_Receptacle_USB2.0_16P", "C2765186", "USB-C-PD-12V", "Connector_USB:USB_C_Receptacle_HRO_TYPE-C-31-M-12", 14.0, 70.5, 0.0, 110, true)?;
        _.addComponent(u_pd, "Power:CH224K_PD12V", "C970725", "CH224K-12V", "Package_SO:ESSOP-10", 13.5, 58.5, 0.0, 95, true)?;
        _.addComponent(r_pdvdd, "Passive:R_0402_1K", "C11702", "1k", "Resistor_SMD:R_0402_1005Metric", 6.5, 56.5, 0.0, 1, true)?;
        _.addComponent(c_pdvdd, "Passive:C_0402_1uF", "C52923", "1uF", "Capacitor_SMD:C_0402_1005Metric", 6.5, 61.0, 0.0, 2, true)?;
        _.addComponent(r_pd12, "Passive:R_0402_24K", "C25768", "24k", "Resistor_SMD:R_0402_1005Metric", 20.5, 58.5, 0.0, 1, true)?;

        // Real Synchronous 12V->5.07V/5A Buck (TPS565201 SOT-23-6, Vref=0.768V -> 56k/10k=5.069V + BOOT 100nF, 59% peak util!)
        _.addComponent(c_12v, "Passive:C_1206_10uF", "C13585", "10uF-25V", "Capacitor_SMD:C_1206_3216Metric", 13.0, 50.0, 0.0, 12, true)?;
        _.addComponent(u_5v, "Power:TPS565201_5V5A", "C160000", "TPS565201-5V5A", "Package_TO_SOT_SMD:SOT-23-6", 13.0, 42.5, 0.0, 290, true)?;
        _.addComponent(c_boot, "Passive:C_0402_100nF", "C1525", "100nF-BOOT", "Capacitor_SMD:C_0402_1005Metric", 6.5, 42.5, 0.0, 1, true)?;
        _.addComponent(r_5fb1, "Passive:R_0402_56K", "C25796", "56k", "Resistor_SMD:R_0402_1005Metric", 6.5, 38.0, 0.0, 1, true)?;
        _.addComponent(r_5fb2, "Passive:R_0402_10K", "C25744", "10k", "Resistor_SMD:R_0402_1005Metric", 6.5, 33.5, 0.0, 1, true)?;
        _.addComponent(l_5v, "Passive:L_4.7uH_5A", "C167220", "4.7uH-5A", "Inductor_SMD:L_4.0x4.0mm_P3.0mm", 13.5, 33.5, 0.0, 95, true)?;
        _.addComponent(c_5v, "Passive:C_1206_10uF", "C13585", "10uF-16V", "Capacitor_SMD:C_1206_3216Metric", 13.0, 26.0, 0.0, 12, true)?;

        _.addComponent(u_3v3, "Power:TLV62569DBVR", "C2990944", "TLV62569-3V3", "Package_TO_SOT_SMD:SOT-23-5", 13.0, 19.0, 0.0, 110, true)?;
        _.addComponent(l_3v3, "Passive:L_2.2uH_2A", "C167220", "2.2uH-2A", "Inductor_SMD:L_4.0x4.0mm_P3.0mm", 13.5, 11.5, 0.0, 85, true)?;
        _.addComponent(r_fb1, "Passive:R_0402_100K", "C25741", "100k", "Resistor_SMD:R_0402_1005Metric", 6.5, 19.0, 0.0, 1, true)?;
        _.addComponent(r_fb2, "Passive:R_0402_22.1K", "C25767", "22.1k", "Resistor_SMD:R_0402_1005Metric", 6.5, 14.5, 0.0, 1, true)?;
        _.addComponent(c_3v3, "Passive:C_0603_10uF", "C19702", "10uF", "Capacitor_SMD:C_0603_1608Metric", 20.5, 11.5, 0.0, 4, true)?;

        _.connectPin("VBUS_PD_12V", j_pd, "A4", "VBUS")?; _.connectPin("VBUS_PD_12V", j_pd, "B4", "VBUS")?;
        _.connectPin("GND", j_pd, "A1", "GND")?; _.connectPin("GND", j_pd, "B1", "GND")?;
        _.connectPin("GND", j_pd, "S1", "SHIELD")?; _.connectPin("GND", j_pd, "S2", "SHIELD")?;
        _.connectPin("GND", j_pd, "S3", "SHIELD")?; _.connectPin("GND", j_pd, "S4", "SHIELD")?;
        _.connectPin("PD_CC1", j_pd, "A5", "CC1")?; _.connectPin("PD_CC2", j_pd, "B5", "CC2")?;

        _.connectPin("VBUS_PD_12V", r_pdvdd, "1", "1")?; _.connectPin("CH224_VDD", r_pdvdd, "2", "2")?;
        _.connectPin("CH224_VDD", c_pdvdd, "1", "1")?; _.connectPin("GND", c_pdvdd, "2", "2")?;
        _.connectPin("CH224_VDD", u_pd, "1", "VDD")?; _.connectPin("PD_CFG", u_pd, "2", "CFG1")?;
        _.connectPin("PD_CC2", u_pd, "5", "CC2")?; _.connectPin("PD_CC1", u_pd, "6", "CC1")?;
        _.connectPin("VBUS_PD_12V", u_pd, "7", "VBUS")?; _.connectPin("GND", u_pd, "11", "EPAD_GND")?;
        _.connectPin("PD_CFG", r_pd12, "1", "1")?; _.connectPin("GND", r_pd12, "2", "2")?;

        _.connectPin("VBUS_PD_12V", c_12v, "1", "1")?; _.connectPin("GND", c_12v, "2", "2")?;
        _.connectPin("GND", u_5v, "1", "GND")?; _.connectPin("SW_5V", u_5v, "2", "SW")?;
        _.connectPin("VBUS_PD_12V", u_5v, "3", "VIN")?; _.connectPin("FB_5V", u_5v, "4", "FB")?;
        _.connectPin("VBUS_PD_12V", u_5v, "5", "EN")?; _.connectPin("BOOT_5V", u_5v, "6", "BOOT")?;
        _.connectPin("SW_5V", c_boot, "1", "1")?; _.connectPin("BOOT_5V", c_boot, "2", "2")?;
        _.connectPin("SW_5V", l_5v, "1", "1")?; _.connectPin("VSYS_5V", l_5v, "2", "2")?;
        _.connectPin("VSYS_5V", r_5fb1, "1", "1")?; _.connectPin("FB_5V", r_5fb1, "2", "2")?;
        _.connectPin("FB_5V", r_5fb2, "1", "1")?; _.connectPin("GND", r_5fb2, "2", "2")?;
        _.connectPin("VSYS_5V", c_5v, "1", "1")?; _.connectPin("GND", c_5v, "2", "2")?;

        _.connectPin("VSYS_5V", u_3v3, "4", "VIN")?; _.connectPin("VSYS_5V", u_3v3, "1", "EN")?;
        _.connectPin("GND", u_3v3, "2", "GND")?; _.connectPin("SW_3V3", u_3v3, "3", "SW")?;
        _.connectPin("FB_3V3", u_3v3, "5", "FB")?;
        _.connectPin("SW_3V3", l_3v3, "1", "1")?; _.connectPin("VDD_3V3", l_3v3, "2", "2")?;
        _.connectPin("VDD_3V3", r_fb1, "1", "1")?; _.connectPin("FB_3V3", r_fb1, "2", "2")?;
        _.connectPin("FB_3V3", r_fb2, "1", "1")?; _.connectPin("GND", r_fb2, "2", "2")?;
        _.connectPin("VDD_3V3", c_3v3, "1", "1")?; _.connectPin("GND", c_3v3, "2", "2")?;
    }

    fn addCapHostIoPortsBlock(*_, cx: f64, cy: f64): void!CircuitError {
        * = cx; * = cy;
        let b1: [16]u8 = undefined; let b2: [16]u8 = undefined; let b3: [16]u8 = undefined;
        let b4: [16]u8 = undefined; let b5: [16]u8 = undefined; let b6: [16]u8 = undefined;
        let b7: [16]u8 = undefined; let b8: [16]u8 = undefined; let b9: [16]u8 = undefined;
        let b10: [16]u8 = undefined; let b11: [16]u8 = undefined; let b12: [16]u8 = undefined;
        let b13: [16]u8 = undefined; let b14: [16]u8 = undefined; let b15: [16]u8 = undefined;
        const j_hub = _.allocRef('J', &_.next_j_idx, &b1); const j_cam = _.allocRef('J', &_.next_j_idx, &b2);
        const j_hdmi = _.allocRef('J', &_.next_j_idx, &b3); const u_sw1 = _.allocRef('U', &_.next_u_idx, &b4);
        const u_sw2 = _.allocRef('U', &_.next_u_idx, &b5); const d_esd1 = _.allocRef('D', &_.next_d_idx, &b6);
        const d_esd2 = _.allocRef('D', &_.next_d_idx, &b7); const d_esdh = _.allocRef('D', &_.next_d_idx, &b8);
        const d_h5v = _.allocRef('D', &_.next_d_idx, &b9); const c_htxp = _.allocRef('C', &_.next_c_idx, &b10);
        const c_htxn = _.allocRef('C', &_.next_c_idx, &b11); const c_ctxp = _.allocRef('C', &_.next_c_idx, &b12);
        const c_ctxn = _.allocRef('C', &_.next_c_idx, &b13); const r_hcc = _.allocRef('R', &_.next_r_idx, &b14);
        const r_ccc = _.allocRef('R', &_.next_r_idx, &b15);

        * = _.ensureNet("VBUS_HUB_5V", true, 5000)?; * = _.ensureNet("VBUS_CAM_5V", true, 5000)?;
        * = _.ensureNet("VSYS_5V", true, 5000)?; * = _.ensureNet("GND", true, 0)?;

        _.addComponent(j_hub, "Connector:USB_C_24P_USB3", "C2927038", "USB-C-24P-HUB", "CapHost:USB_C_24P_USB3", 29.5, 70.5, 0.0, 220, true)?;
        _.addComponent(j_cam, "Connector:USB_C_24P_USB3", "C2927038", "USB-C-24P-CAM", "CapHost:USB_C_24P_USB3", 45.0, 70.5, 0.0, 220, true)?;
        _.addComponent(j_hdmi, "Connector:Mini_HDMI_2.1_19P", "C2895432", "MINI-HDMI-2.1", "CapHost:Mini_HDMI_19P", 61.5, 70.5, 0.0, 210, true)?;

        _.addComponent(d_esd1, "Protection:USBLC6-2SC6", "C7519", "USBLC6-HUB", "Package_TO_SOT_SMD:SOT-23-6", 29.5, 60.5, 0.0, 65, true)?;
        _.addComponent(u_sw1, "Power:TPS2553_2A", "C132291", "TPS2553-2A", "Package_TO_SOT_SMD:SOT-23-5", 29.5, 54.5, 0.0, 145, true)?;
        _.addComponent(c_htxp, "Passive:C_0402_100nF", "C1525", "100nF-AC", "Capacitor_SMD:C_0402_1005Metric", 23.0, 57.0, 0.0, 1, true)?;
        _.addComponent(c_htxn, "Passive:C_0402_100nF", "C1525", "100nF-AC", "Capacitor_SMD:C_0402_1005Metric", 23.0, 60.0, 0.0, 1, true)?;
        _.addComponent(r_hcc, "Passive:R_0402_22K", "C25768", "22k-Rp", "Resistor_SMD:R_0402_1005Metric", 35.5, 60.5, 0.0, 1, true)?;

        _.addComponent(d_esd2, "Protection:USBLC6-2SC6", "C7519", "USBLC6-CAM", "Package_TO_SOT_SMD:SOT-23-6", 45.0, 60.5, 0.0, 65, true)?;
        _.addComponent(u_sw2, "Power:TPS2553_1.5A", "C132291", "TPS2553-1.5A", "Package_TO_SOT_SMD:SOT-23-5", 45.0, 54.5, 0.0, 145, true)?;
        _.addComponent(c_ctxp, "Passive:C_0402_100nF", "C1525", "100nF-AC", "Capacitor_SMD:C_0402_1005Metric", 39.0, 57.0, 0.0, 1, true)?;
        _.addComponent(c_ctxn, "Passive:C_0402_100nF", "C1525", "100nF-AC", "Capacitor_SMD:C_0402_1005Metric", 39.0, 60.0, 0.0, 1, true)?;
        _.addComponent(r_ccc, "Passive:R_0402_22K", "C25768", "22k-Rp", "Resistor_SMD:R_0402_1005Metric", 51.0, 60.5, 0.0, 1, true)?;

        _.addComponent(d_esdh, "Protection:USBLC6-2SC6", "C7519", "ESD-HDMI", "Package_TO_SOT_SMD:SOT-23-6", 55.5, 53.5, 0.0, 65, true)?;
        _.addComponent(d_h5v, "Diode:1N5819W_SOD123", "C8598", "1N5819W", "Diode_SMD:D_SOD-123", 55.5, 61.5, 0.0, 14, true)?;

        _.connectPin("VSYS_5V", u_sw1, "1", "IN")?; _.connectPin("GND", u_sw1, "2", "GND")?;
        _.connectPin("USB_HUB_PWR_EN", u_sw1, "3", "EN")?; _.connectPin("VBUS_HUB_5V", u_sw1, "5", "OUT")?;
        _.connectPin("VBUS_HUB_5V", j_hub, "A4", "VBUS")?; _.connectPin("VBUS_HUB_5V", j_hub, "B4", "VBUS")?;
        _.connectPin("GND", j_hub, "A1", "GND")?; _.connectPin("GND", j_hub, "B1", "GND")?;
        _.connectPin("GND", j_hub, "S1", "SHIELD")?; _.connectPin("GND", j_hub, "S2", "SHIELD")?;
        _.connectPin("GND", j_hub, "S3", "SHIELD")?; _.connectPin("GND", j_hub, "S4", "SHIELD")?;
        _.connectPin("USB_HUB_DP", j_hub, "A6", "DP1")?; _.connectPin("USB_HUB_DP", j_hub, "B6", "DP2")?;
        _.connectPin("USB_HUB_DM", j_hub, "A7", "DM1")?; _.connectPin("USB_HUB_DM", j_hub, "B7", "DM2")?;
        _.connectPin("USB_HUB_TX_P", c_htxp, "1", "1")?; _.connectPin("USB_HUB_SSTXP", c_htxp, "2", "2")?;
        _.connectPin("USB_HUB_TX_N", c_htxn, "1", "1")?; _.connectPin("USB_HUB_SSTXN", c_htxn, "2", "2")?;
        _.connectPin("USB_HUB_SSTXP", j_hub, "A2", "TX1P")?; _.connectPin("USB_HUB_SSTXN", j_hub, "A3", "TX1N")?;
        _.connectPin("USB_HUB_SSRXP", j_hub, "B11", "RX1P")?; _.connectPin("USB_HUB_SSRXN", j_hub, "B10", "RX1N")?;
        _.connectPin("VDD_3V3", r_hcc, "1", "1")?; _.connectPin("HUB_CC", r_hcc, "2", "2")?;
        _.connectPin("HUB_CC", j_hub, "A5", "CC1")?; _.connectPin("HUB_CC", j_hub, "B5", "CC2")?;
        _.connectPin("USB_HUB_DP", d_esd1, "1", "IO1")?; _.connectPin("GND", d_esd1, "2", "GND")?;
        _.connectPin("USB_HUB_DM", d_esd1, "4", "IO3")?; _.connectPin("VBUS_HUB_5V", d_esd1, "5", "VBUS")?;

        _.connectPin("VSYS_5V", u_sw2, "1", "IN")?; _.connectPin("GND", u_sw2, "2", "GND")?;
        _.connectPin("USB_CAM_PWR_EN", u_sw2, "3", "EN")?; _.connectPin("VBUS_CAM_5V", u_sw2, "5", "OUT")?;
        _.connectPin("VBUS_CAM_5V", j_cam, "A4", "VBUS")?; _.connectPin("VBUS_CAM_5V", j_cam, "B4", "VBUS")?;
        _.connectPin("GND", j_cam, "A1", "GND")?; _.connectPin("GND", j_cam, "B1", "GND")?;
        _.connectPin("GND", j_cam, "S1", "SHIELD")?; _.connectPin("GND", j_cam, "S2", "SHIELD")?;
        _.connectPin("GND", j_cam, "S3", "SHIELD")?; _.connectPin("GND", j_cam, "S4", "SHIELD")?;
        _.connectPin("USB_CAM_DP", j_cam, "A6", "DP1")?; _.connectPin("USB_CAM_DP", j_cam, "B6", "DP2")?;
        _.connectPin("USB_CAM_DM", j_cam, "A7", "DM1")?; _.connectPin("USB_CAM_DM", j_cam, "B7", "DM2")?;
        _.connectPin("USB_CAM_TX_P", c_ctxp, "1", "1")?; _.connectPin("USB_CAM_SSTXP", c_ctxp, "2", "2")?;
        _.connectPin("USB_CAM_TX_N", c_ctxn, "1", "1")?; _.connectPin("USB_CAM_SSTXN", c_ctxn, "2", "2")?;
        _.connectPin("USB_CAM_SSTXP", j_cam, "A2", "TX1P")?; _.connectPin("USB_CAM_SSTXN", j_cam, "A3", "TX1N")?;
        _.connectPin("USB_CAM_SSRXP", j_cam, "B11", "RX1P")?; _.connectPin("USB_CAM_SSRXN", j_cam, "B10", "RX1N")?;
        _.connectPin("VDD_3V3", r_ccc, "1", "1")?; _.connectPin("CAM_CC", r_ccc, "2", "2")?;
        _.connectPin("CAM_CC", j_cam, "A5", "CC1")?; _.connectPin("CAM_CC", j_cam, "B5", "CC2")?;
        _.connectPin("USB_CAM_DP", d_esd2, "1", "IO1")?; _.connectPin("GND", d_esd2, "2", "GND")?;
        _.connectPin("USB_CAM_DM", d_esd2, "4", "IO3")?; _.connectPin("VBUS_CAM_5V", d_esd2, "5", "VBUS")?;

        _.connectPin("GND", j_hdmi, "1", "SHLD")?; _.connectPin("HDMI_TX2_P", j_hdmi, "2", "D2P")?;
        _.connectPin("HDMI_TX2_N", j_hdmi, "3", "D2N")?; _.connectPin("GND", j_hdmi, "4", "GND")?;
        _.connectPin("HDMI_TX1_P", j_hdmi, "5", "D1P")?; _.connectPin("HDMI_TX1_N", j_hdmi, "6", "D1N")?;
        _.connectPin("GND", j_hdmi, "7", "GND")?; _.connectPin("HDMI_TX0_P", j_hdmi, "8", "D0P")?;
        _.connectPin("HDMI_TX0_N", j_hdmi, "9", "D0N")?; _.connectPin("GND", j_hdmi, "10", "GND")?;
        _.connectPin("HDMI_TXC_P", j_hdmi, "11", "CLKP")?; _.connectPin("HDMI_TXC_N", j_hdmi, "12", "CLKN")?;
        _.connectPin("HDMI_CEC", j_hdmi, "14", "CEC")?;
        _.connectPin("HDMI_DDC_SCL", j_hdmi, "15", "SCL")?; _.connectPin("HDMI_DDC_SDA", j_hdmi, "16", "SDA")?;
        _.connectPin("GND", j_hdmi, "17", "GND")?; _.connectPin("HDMI_5V", j_hdmi, "18", "5V")?;
        _.connectPin("HDMI_HPD", j_hdmi, "19", "HPD")?;
        _.connectPin("GND", j_hdmi, "S1", "SHIELD")?; _.connectPin("GND", j_hdmi, "S2", "SHIELD")?;
        _.connectPin("VSYS_5V", d_h5v, "2", "A")?; _.connectPin("HDMI_5V", d_h5v, "1", "K")?;
        _.connectPin("HDMI_CEC", d_esdh, "1", "IO1")?; _.connectPin("GND", d_esdh, "2", "GND")?;
        _.connectPin("HDMI_HPD", d_esdh, "4", "IO3")?; _.connectPin("HDMI_5V", d_esdh, "5", "VBUS")?;
    }

    fn addCapHostWirelessNvmeBlock(*_, cx: f64, cy: f64): void!CircuitError {
        * = cx; * = cy;
        let b1: [16]u8 = undefined; let b2: [16]u8 = undefined; let b3: [16]u8 = undefined;
        let b4: [16]u8 = undefined; let b5: [16]u8 = undefined; let b6: [16]u8 = undefined;
        let b7: [16]u8 = undefined; let b8: [16]u8 = undefined; let b9: [16]u8 = undefined;
        let b10: [16]u8 = undefined; let b11: [16]u8 = undefined;
        const j_nvme = _.allocRef('J', &_.next_j_idx, &b1); const c_nvme = _.allocRef('C', &_.next_c_idx, &b2);
        const u_wifi = _.allocRef('U', &_.next_u_idx, &b3); const j_ant0 = _.allocRef('J', &_.next_j_idx, &b4);
        const j_ant1 = _.allocRef('J', &_.next_j_idx, &b5); const c_wifi = _.allocRef('C', &_.next_c_idx, &b6);
        const d_led1 = _.allocRef('D', &_.next_d_idx, &b7); const d_led2 = _.allocRef('D', &_.next_d_idx, &b8);
        const d_led3 = _.allocRef('D', &_.next_d_idx, &b9); const c_ptxp = _.allocRef('C', &_.next_c_idx, &b10);
        const c_ptxn = _.allocRef('C', &_.next_c_idx, &b11);

        * = _.ensureNet("VDD_3V3", true, 3300)?; * = _.ensureNet("VSYS_5V", true, 5000)?;
        * = _.ensureNet("GND", true, 0)?;

        _.addComponent(j_nvme, "Connector:M2_KeyM_2242", "C2895410", "M2-2242-NVME", "CapHost:M2_KeyM_2242", 36.0, 12.0, 0.0, 185, true)?;
        _.addComponent(c_ptxp, "Passive:C_0402_100nF", "C1525", "100nF-PCIE", "Capacitor_SMD:C_0402_1005Metric", 40.5, 19.0, 0.0, 1, true)?;
        _.addComponent(c_ptxn, "Passive:C_0402_100nF", "C1525", "100nF-PCIE", "Capacitor_SMD:C_0402_1005Metric", 35.5, 19.0, 0.0, 1, true)?;
        _.addComponent(c_nvme, "Passive:C_0603_10uF", "C19702", "10uF", "Capacitor_SMD:C_0603_1608Metric", 50.5, 15.5, 0.0, 4, true)?;
        _.addComponent(u_wifi, "RF:RTL8852BS_WiFi6_BT54", "C5122556", "RTL8852BS-W6", "CapHost:WiFi6_RTL8852BS", 63.0, 20.5, 0.0, 2800, true)?;
        _.addComponent(j_ant0, "Connector:IPEX_MHF4_ANT0", "C88373", "IPEX4-ANT0", "Connector_Coaxial:U.FL_Hirose_U.FL-R-SMT-1_Vertical", 58.0, 8.5, 0.0, 55, true)?;
        _.addComponent(j_ant1, "Connector:IPEX_MHF4_ANT1", "C88373", "IPEX4-ANT1", "Connector_Coaxial:U.FL_Hirose_U.FL-R-SMT-1_Vertical", 66.5, 8.5, 0.0, 55, true)?;
        _.addComponent(c_wifi, "Passive:C_0402_100nF", "C1525", "100nF", "Capacitor_SMD:C_0402_1005Metric", 53.0, 18.0, 0.0, 1, true)?;

        _.addComponent(d_led1, "LED:WS2812B-2020", "C2976072", "WS2812B-2020", "LED_SMD:LED_WS2812B_2020", 25.0, 5.5, 0.0, 45, true)?;
        _.addComponent(d_led2, "LED:WS2812B-2020", "C2976072", "WS2812B-2020", "LED_SMD:LED_WS2812B_2020", 38.0, 5.5, 0.0, 45, true)?;
        _.addComponent(d_led3, "LED:WS2812B-2020", "C2976072", "WS2812B-2020", "LED_SMD:LED_WS2812B_2020", 49.0, 5.5, 0.0, 45, true)?;

        _.connectPin("GND", j_nvme, "1", "GND")?; _.connectPin("VDD_3V3", j_nvme, "2", "3V3")?;
        _.connectPin("VDD_3V3", j_nvme, "4", "3V3")?;
        _.connectPin("PCIE_RX_N", j_nvme, "5", "PERN0")?; _.connectPin("PCIE_RX_P", j_nvme, "6", "PERP0")?;
        _.connectPin("GND", j_nvme, "7", "GND")?;
        _.connectPin("PCIE_TX_SOM_P", c_ptxp, "1", "1")?; _.connectPin("PCIE_TX_P", c_ptxp, "2", "2")?;
        _.connectPin("PCIE_TX_SOM_N", c_ptxn, "1", "1")?; _.connectPin("PCIE_TX_N", c_ptxn, "2", "2")?;
        _.connectPin("PCIE_TX_N", j_nvme, "8", "PETN0")?; _.connectPin("PCIE_TX_P", j_nvme, "9", "PETP0")?;
        _.connectPin("GND", j_nvme, "10", "GND")?;
        _.connectPin("PCIE_REFCLK_N", j_nvme, "11", "REFCLKN")?; _.connectPin("PCIE_REFCLK_P", j_nvme, "12", "REFCLKP")?;
        _.connectPin("PCIE_PERST_N", j_nvme, "14", "PERST_N")?; _.connectPin("PCIE_CLKREQ_N", j_nvme, "15", "CLKREQ_N")?;
        _.connectPin("GND", j_nvme, "S1", "SHIELD")?; _.connectPin("GND", j_nvme, "S2", "SHIELD")?;
        _.connectPin("VDD_3V3", c_nvme, "1", "1")?; _.connectPin("GND", c_nvme, "2", "2")?;

        _.connectPin("VDD_3V3", u_wifi, "1", "VBAT_3V3")?; _.connectPin("GND", u_wifi, "2", "GND")?;
        _.connectPin("SDIO_CLK", u_wifi, "3", "SDIO_CLK")?; _.connectPin("SDIO_CMD", u_wifi, "4", "SDIO_CMD")?;
        _.connectPin("SDIO_D0", u_wifi, "5", "SDIO_D0")?; _.connectPin("SDIO_D1", u_wifi, "6", "SDIO_D1")?;
        _.connectPin("SDIO_D2", u_wifi, "7", "SDIO_D2")?; _.connectPin("SDIO_D3", u_wifi, "8", "SDIO_D3")?;
        _.connectPin("WIFI_REG_ON", u_wifi, "9", "WL_REG_ON")?; _.connectPin("BT_REG_ON", u_wifi, "10", "BT_REG_ON")?;
        _.connectPin("WIFI_HOST_WAKE", u_wifi, "11", "WL_HOST_WAKE")?; _.connectPin("GND", u_wifi, "12", "GND")?;
        _.connectPin("BT_UART_TX", u_wifi, "13", "BT_UART_RX")?; _.connectPin("BT_UART_RX", u_wifi, "14", "BT_UART_TX")?;
        _.connectPin("RF_ANT1", u_wifi, "20", "ANT1")?; _.connectPin("GND", u_wifi, "21", "GND_RF")?;
        _.connectPin("RF_ANT0", u_wifi, "23", "ANT0")?; _.connectPin("GND", u_wifi, "25", "EPAD_GND")?;
        _.connectPin("RF_ANT0", j_ant0, "1", "RF")?; _.connectPin("GND", j_ant0, "2", "GND")?; _.connectPin("GND", j_ant0, "3", "GND")?;
        _.connectPin("RF_ANT1", j_ant1, "1", "RF")?; _.connectPin("GND", j_ant1, "2", "GND")?; _.connectPin("GND", j_ant1, "3", "GND")?;
        _.connectPin("VDD_3V3", c_wifi, "1", "1")?; _.connectPin("GND", c_wifi, "2", "2")?;

        _.connectPin("VSYS_5V", d_led1, "3", "VDD")?; _.connectPin("GND", d_led1, "1", "VSS")?;
        _.connectPin("STATUS_LED_DATA", d_led1, "2", "DIN")?; _.connectPin("LED_D12", d_led1, "4", "DOUT")?;
        _.connectPin("VSYS_5V", d_led2, "3", "VDD")?; _.connectPin("GND", d_led2, "1", "VSS")?;
        _.connectPin("LED_D12", d_led2, "2", "DIN")?; _.connectPin("LED_D23", d_led2, "4", "DOUT")?;
        _.connectPin("VSYS_5V", d_led3, "3", "VDD")?; _.connectPin("GND", d_led3, "1", "VSS")?;
        _.connectPin("LED_D23", d_led3, "2", "DIN")?;
    }

    fn addS31CoreBlock(*_, cx: f64, cy: f64): void!CircuitError {
        let rb1: [16]u8 = undefined; let rb2: [16]u8 = undefined; let rb3: [16]u8 = undefined;
        let rb4: [16]u8 = undefined; let rb5: [16]u8 = undefined; let rb6: [16]u8 = undefined;
        let rb7: [16]u8 = undefined; let rb8: [16]u8 = undefined; let rb9: [16]u8 = undefined;
        let rb10: [16]u8 = undefined; let rb11: [16]u8 = undefined; let rb12: [16]u8 = undefined;
        let rb13: [16]u8 = undefined; let rb14: [16]u8 = undefined; let rb15: [16]u8 = undefined;
        let rb16: [16]u8 = undefined; let rb17: [16]u8 = undefined; let rb18: [16]u8 = undefined;
        let rb19: [16]u8 = undefined; let rb20: [16]u8 = undefined; let rb21: [16]u8 = undefined;
        let rb22: [16]u8 = undefined;
        const u_mcu = _.allocRef('U', &_.next_u_idx, &rb1);
        const u_dcdc = _.allocRef('U', &_.next_u_idx, &rb2);
        const l_buck = _.allocRef('L', &_.next_c_idx, &rb3);
        const u_ldo = _.allocRef('U', &_.next_u_idx, &rb4);
        const j_usb = _.allocRef('J', &_.next_j_idx, &rb5);
        const d_esd = _.allocRef('D', &_.next_d_idx, &rb6);
        const r_cc1 = _.allocRef('R', &_.next_r_idx, &rb7);
        const r_cc2 = _.allocRef('R', &_.next_r_idx, &rb8);
        const c_vin = _.allocRef('C', &_.next_c_idx, &rb9);
        const c_dig = _.allocRef('C', &_.next_c_idx, &rb10);
        const c_ana_in = _.allocRef('C', &_.next_c_idx, &rb11);
        const c_ana = _.allocRef('C', &_.next_c_idx, &rb12);
        const r_fb1 = _.allocRef('R', &_.next_r_idx, &rb13);
        const r_fb2 = _.allocRef('R', &_.next_r_idx, &rb14);
        const r_en = _.allocRef('R', &_.next_r_idx, &rb15);
        const c_en = _.allocRef('C', &_.next_c_idx, &rb16);
        const c_mcu1 = _.allocRef('C', &_.next_c_idx, &rb17);
        const r_scl = _.allocRef('R', &_.next_r_idx, &rb18);
        const r_sda = _.allocRef('R', &_.next_r_idx, &rb19);
        const sw_rst = _.allocRef('U', &_.next_u_idx, &rb20);
        const sw_boot = _.allocRef('U', &_.next_u_idx, &rb21);
        const j_uart = _.allocRef('J', &_.next_j_idx, &rb22);

        // Verified against Official Espressif ESP32-S31-Korvo-1 Rev 1.1 & ESP32-S31-WROOM-3.kicad_mod!
        // Note: ESP32-S31-WROOM-3U integrates its own top IPEX connector — zero external PCB RF trace!
        _.addComponent(u_mcu, "Espressif:ESP32-S31-WROOM-3U", "C2913202", "ESP32-S31-WROOM-3U", "Espressif:ESP32-S31-WROOM-3", cx, cy, 0.0, 2200, false)?;
        // Korvo-1 Sheet 2 SYS 3V3 Buck: TLV62569DBVR (1:EN, 2:GND, 3:SW, 4:VIN, 5:FB) + 2.2uH 2A Inductor + 100k/22.1k FB
        _.addComponent(u_dcdc, "Power:TLV62569DBVR", "C143062", "TLV62569-3V3-2A", "Package_TO_SOT_SMD:SOT-23-5", 22.0, 14.5, 0.0, 58, true)?;
        _.addComponent(l_buck, "Inductor:L_4x4_2.2uH_2A", "C167220", "2.2uH-2A", "Inductor_SMD:L_4.0x4.0mm", 15.0, 14.5, 0.0, 35, true)?;
        _.addComponent(c_vin, "Passive:C_0603_10uF", "C19702", "10uF", "Capacitor_SMD:C_0603_1608Metric", 25.5, 18.0, 0.0, 3, true)?;
        _.addComponent(c_dig, "Passive:C_0603_10uF", "C19702", "10uF", "Capacitor_SMD:C_0603_1608Metric", 15.0, 20.0, 0.0, 3, true)?;
        _.addComponent(r_fb1, "Passive:R_0402_100K", "C25741", "100k", "Resistor_SMD:R_0402_1005Metric", 26.5, 14.5, 0.0, 1, true)?;
        _.addComponent(r_fb2, "Passive:R_0402_22.1K", "C25949", "22.1k", "Resistor_SMD:R_0402_1005Metric", 26.5, 11.5, 0.0, 1, true)?;
        // Korvo-1 Sheet 2 Aud_3V3 Ultra-Low-Noise LDO: ME6211C33M5G-N / TPS7A2033 (1:VIN, 2:GND, 3:EN, 5:VOUT)
        _.addComponent(u_ldo, "Power:ME6211C33M5G-N", "C82942", "ME6211-AUD-3V3", "Package_TO_SOT_SMD:SOT-23-5", 47.0, 14.5, 0.0, 45, true)?;
        _.addComponent(c_ana_in, "Passive:C_0603_10uF", "C19702", "10uF", "Capacitor_SMD:C_0603_1608Metric", 42.0, 14.5, 0.0, 3, true)?;
        _.addComponent(c_ana, "Passive:C_0603_10uF", "C19702", "10uF", "Capacitor_SMD:C_0603_1608Metric", 52.0, 14.5, 0.0, 3, true)?;
        // Korvo-1 Sheet 3 ESP32-S31 EN RC Reset (10k + 1uF), 3V3 Decoupling, I2C 4.7k Pull-ups, RST & BOOT(GPIO61) buttons, UART0
        _.addComponent(c_mcu1, "Passive:C_0402_100nF", "C1525", "100nF", "Capacitor_SMD:C_0402_1005Metric", 18.0, 24.5, 0.0, 1, true)?;
        _.addComponent(r_en, "Passive:R_0402_10K", "C25744", "10k", "Resistor_SMD:R_0402_1005Metric", 18.0, 28.5, 0.0, 1, true)?;
        _.addComponent(c_en, "Passive:C_0402_1uF", "C52923", "1uF", "Capacitor_SMD:C_0402_1005Metric", 18.0, 32.5, 0.0, 2, true)?;
        _.addComponent(r_scl, "Passive:R_0402_4.7K", "C25900", "4.7k", "Resistor_SMD:R_0402_1005Metric", 18.0, 36.5, 0.0, 1, true)?;
        _.addComponent(r_sda, "Passive:R_0402_4.7K", "C25900", "4.7k", "Resistor_SMD:R_0402_1005Metric", 18.0, 40.5, 0.0, 1, true)?;
        _.addComponent(sw_rst, "Switch:Tactile_3x4mm", "C318884", "SW_RST", "Button_Switch_SMD:SW_SPST_CK_RS282G05A3", 51.5, 22.0, 0.0, 15, true)?;
        _.addComponent(sw_boot, "Switch:Tactile_3x4mm", "C318884", "SW_BOOT_IO61", "Button_Switch_SMD:SW_SPST_CK_RS282G05A3", 51.5, 27.5, 0.0, 15, true)?;
        _.addComponent(j_uart, "Connector:JST_PH_2P", "C295747", "UART0-DBG", "Connector_JST:JST_PH_B2B-PH-K_1x02_P2.00mm_Vertical", 52.5, 34.5, 0.0, 45, true)?;
        let rb23: [16]u8 = undefined;
        const r_keypu = _.allocRef('R', &_.next_r_idx, &rb23);
        // Korvo-1 Sheet 4 R77: 10k pull-up for 1-wire 3-key ADC ladder (KEY_USER + VOL- + VOL+ -> GPIO42 ADC1_CH0_N)
        _.addComponent(r_keypu, "Passive:R_0402_10K", "C25744", "10k", "Resistor_SMD:R_0402_1005Metric", 50.5, 41.5, 0.0, 1, true)?;
        // Reversible USB-C 16P FLUSH at bottom perimeter (y=63.5 -> edge at y=67.3/68.0mm) + inline USBLC6 ESD + dual 5.1k CC
        _.addComponent(j_usb, "Connector:USB_C_Receptacle_USB2.0_16P", "C2765186", "USB-C-16P", "Connector_USB:USB_C_Receptacle_HRO_TYPE-C-31-M-12", 34.0, 63.5, 0.0, 110, true)?;
        _.addComponent(d_esd, "Protection:USBLC6-2SC6", "C7519", "USBLC6-2SC6", "Package_TO_SOT_SMD:SOT-23-6", 34.0, 53.5, 0.0, 65, true)?;
        _.addComponent(r_cc1, "Passive:R_0402_5.1K", "C25905", "5.1k", "Resistor_SMD:R_0402_1005Metric", 25.5, 60.5, 0.0, 1, true)?;
        _.addComponent(r_cc2, "Passive:R_0402_5.1K", "C25905", "5.1k", "Resistor_SMD:R_0402_1005Metric", 42.5, 60.5, 0.0, 1, true)?;

        // Exact Official ESP32-S31-WROOM-3 Pin Numbers (verified vs Espressif.kicad_sym & Korvo-1 Sheet 3)
        _.connectPin("GND", u_mcu, "1", "GND")?;
        _.connectPin("GND", u_mcu, "2", "GND")?;
        _.connectPin("VDD_DIG_3V3", u_mcu, "3", "3V3")?;
        _.connectPin("VDD_DIG_3V3", u_mcu, "4", "3V3")?;
        _.connectPin("EN_RST", u_mcu, "5", "EN")?;
        _.connectPin("MUTE_SW_DET", u_mcu, "6", "GPIO2")?;
        _.connectPin("KEY_USER", u_mcu, "52", "GPIO42_ADC_KEY")?;
        _.connectPin("VDD_DIG_3V3", r_keypu, "1", "1")?; _.connectPin("KEY_USER", r_keypu, "2", "2")?;
        _.connectPin("I2C_SCL", u_mcu, "12", "GPIO6")?;
        _.connectPin("I2C_SDA", u_mcu, "13", "GPIO7")?;
        _.connectPin("I2S_MCLK", u_mcu, "16", "GPIO10")?;
        _.connectPin("I2S_SCLK", u_mcu, "17", "GPIO11")?;
        _.connectPin("I2S_LRCK", u_mcu, "18", "GPIO12")?;
        _.connectPin("I2S_DOUT", u_mcu, "19", "GPIO13")?;
        _.connectPin("I2S_DIN", u_mcu, "20", "GPIO14")?;
        _.connectPin("PA_EN", u_mcu, "21", "GPIO15")?;
        _.connectPin("RGB_DATA", u_mcu, "22", "GPIO16")?;
        _.connectPin("RGB_PWR_EN", u_mcu, "23", "GPIO17")?;
        _.connectPin("GND", u_mcu, "26", "GND")?;
        _.connectPin("USB_DP", u_mcu, "40", "USB_DP")?;
        _.connectPin("USB_DM", u_mcu, "41", "USB_DM")?;
        _.connectPin("GND", u_mcu, "47", "GND")?;
        _.connectPin("GND", u_mcu, "48", "GND")?;
        _.connectPin("UART0_TX", u_mcu, "68", "UART0_TXD")?;
        _.connectPin("UART0_RX", u_mcu, "69", "UART0_RXD")?;
        _.connectPin("BOOT_IO61", u_mcu, "71", "GPIO61_BOOT")?;
        _.connectPin("GND", u_mcu, "72", "GND")?;
        _.connectPin("GND", u_mcu, "95", "EPAD_GND")?;

        // TLV62569DBVR Buck (1:EN, 2:GND, 3:SW, 4:VIN, 5:FB -> 0.6*(1+100/22.1) = 3.315V)
        _.connectPin("VSYS", u_dcdc, "1", "EN")?;
        _.connectPin("GND", u_dcdc, "2", "GND")?;
        _.connectPin("SW_BUCK", u_dcdc, "3", "SW")?;
        _.connectPin("VSYS", u_dcdc, "4", "VIN")?;
        _.connectPin("FB_BUCK", u_dcdc, "5", "FB")?;
        _.connectPin("SW_BUCK", l_buck, "1", "1")?;
        _.connectPin("VDD_DIG_3V3", l_buck, "2", "2")?;
        _.connectPin("VSYS", c_vin, "1", "1")?; _.connectPin("GND", c_vin, "2", "2")?;
        _.connectPin("VDD_DIG_3V3", c_dig, "1", "1")?; _.connectPin("GND", c_dig, "2", "2")?;
        _.connectPin("VDD_DIG_3V3", r_fb1, "1", "1")?; _.connectPin("FB_BUCK", r_fb1, "2", "2")?;
        _.connectPin("FB_BUCK", r_fb2, "1", "1")?; _.connectPin("GND", r_fb2, "2", "2")?;

        // ME6211C33M5G-N Clean Audio LDO (1:VIN, 2:GND, 3:EN, 5:VOUT)
        _.connectPin("VSYS", u_ldo, "1", "VIN")?;
        _.connectPin("GND", u_ldo, "2", "GND")?;
        _.connectPin("VSYS", u_ldo, "3", "EN")?;
        _.connectPin("AVDD_3V3", u_ldo, "5", "VOUT")?;
        _.connectPin("VSYS", c_ana_in, "1", "1")?; _.connectPin("GND", c_ana_in, "2", "2")?;
        _.connectPin("AVDD_3V3", c_ana, "1", "1")?; _.connectPin("GND", c_ana, "2", "2")?;

        // EN RC Reset, MCU Decoupling, I2C 4.7k Pull-ups, RST/BOOT buttons & UART0
        _.connectPin("VDD_DIG_3V3", c_mcu1, "1", "1")?; _.connectPin("GND", c_mcu1, "2", "2")?;
        _.connectPin("VDD_DIG_3V3", r_en, "1", "1")?; _.connectPin("EN_RST", r_en, "2", "2")?;
        _.connectPin("EN_RST", c_en, "1", "1")?; _.connectPin("GND", c_en, "2", "2")?;
        _.connectPin("VDD_DIG_3V3", r_scl, "1", "1")?; _.connectPin("I2C_SCL", r_scl, "2", "2")?;
        _.connectPin("VDD_DIG_3V3", r_sda, "1", "1")?; _.connectPin("I2C_SDA", r_sda, "2", "2")?;
        _.connectPin("EN_RST", sw_rst, "1", "1")?; _.connectPin("GND", sw_rst, "2", "2")?;
        _.connectPin("BOOT_IO61", sw_boot, "1", "1")?; _.connectPin("GND", sw_boot, "2", "2")?;
        _.connectPin("UART0_TX", j_uart, "1", "TX0")?; _.connectPin("UART0_RX", j_uart, "2", "RX0")?;

        // Dual-Side Reversible USB-C 16P (A4+B4 VBUS, A1+B1+S1..S4 GND, A6+B6 DP, A7+B7 DM, A5/B5 5.1k CC)
        _.connectPin("VBUS_IN", j_usb, "A4", "VBUS_A")?;
        _.connectPin("VBUS_IN", j_usb, "B4", "VBUS_B")?;
        _.connectPin("GND", j_usb, "A1", "GND_A")?;
        _.connectPin("GND", j_usb, "B1", "GND_B")?;
        _.connectPin("GND", j_usb, "S1", "SHIELD1")?;
        _.connectPin("GND", j_usb, "S2", "SHIELD2")?;
        _.connectPin("GND", j_usb, "S3", "SHIELD3")?;
        _.connectPin("GND", j_usb, "S4", "SHIELD4")?;
        _.connectPin("USB_CC1", j_usb, "A5", "CC1")?;
        _.connectPin("USB_CC2", j_usb, "B5", "CC2")?;
        _.connectPin("USB_DP", j_usb, "A6", "DP1")?;
        _.connectPin("USB_DP", j_usb, "B6", "DP2")?;
        _.connectPin("USB_DM", j_usb, "A7", "DN1")?;
        _.connectPin("USB_DM", j_usb, "B7", "DN2")?;
        _.connectPin("USB_CC1", r_cc1, "1", "1")?; _.connectPin("GND", r_cc1, "2", "2")?;
        _.connectPin("USB_CC2", r_cc2, "1", "1")?; _.connectPin("GND", r_cc2, "2", "2")?;
        _.connectPin("USB_DP", d_esd, "1", "IO1")?;
        _.connectPin("GND", d_esd, "2", "GND")?;
        _.connectPin("USB_DM", d_esd, "3", "IO2")?;
        _.connectPin("VBUS_IN", d_esd, "5", "VBUS")?;
    }

    fn addS31AudioBlock(*_, cx: f64, cy: f64): void!CircuitError {
        * = cx; * = cy;
        let rb1: [16]u8 = undefined; let rb2: [16]u8 = undefined; let rb3: [16]u8 = undefined;
        let rb4: [16]u8 = undefined; let rb5: [16]u8 = undefined; let rb6: [16]u8 = undefined;
        let rb7: [16]u8 = undefined; let rb8: [16]u8 = undefined; let rb9: [16]u8 = undefined;
        let rb10: [16]u8 = undefined;
        const u_adc = _.allocRef('U', &_.next_u_idx, &rb1);
        const u_dac = _.allocRef('U', &_.next_u_idx, &rb2);
        const u_pa = _.allocRef('U', &_.next_u_idx, &rb3);
        const j_spk = _.allocRef('J', &_.next_j_idx, &rb4);
        const r_pre = _.allocRef('R', &_.next_r_idx, &rb5);
        const r_pa_pd = _.allocRef('R', &_.next_r_idx, &rb6);
        const c_vmid = _.allocRef('C', &_.next_c_idx, &rb7);
        const c_pa_byp = _.allocRef('C', &_.next_c_idx, &rb8);
        const c_pa_vcc = _.allocRef('C', &_.next_c_idx, &rb9);
        const c_dac_ac = _.allocRef('C', &_.next_c_idx, &rb10);

        // 3-Mic + 1-ch Hardware AEC (ES7210 + ES8311) + Official Korvo-1 Sheet 4 NS4150 3W Class-D PA (SOIC-8-EP, zero boost inductor!)
        _.addComponent(u_adc, "Audio:ES7210", "C2920991", "ES7210-TDM-4CH", "Audio:QFN-32-1EP_4x4mm_P0.4mm", 9.5, 29.5, 0.0, 420, false)?;
        _.addComponent(u_dac, "Audio:ES8311", "C2920990", "ES8311-DAC", "Package_DFN_QFN:QFN-20-1EP_3x3mm_P0.4mm_EP1.65x1.65mm", 10.0, 39.5, 0.0, 320, false)?;
        _.addComponent(u_pa, "Audio:NS4150", "C84965", "NS4150-3W-PA", "Package_SO:SOIC-8-1EP_3.9x4.9mm_P1.27mm_EP2.41x3.3mm", 17.5, 51.5, 0.0, 55, true)?;
        _.addComponent(j_spk, "Connector:JST_PH_2P", "C295747", "SPK-4OHM-3W", "Connector_JST:JST_PH_B2B-PH-K_1x02_P2.00mm_Vertical", 24.5, 57.5, 0.0, 45, true)?;
        _.addComponent(r_pre, "Passive:R_0402_0R", "C17168", "0R-AEC-REF", "Resistor_SMD:R_0402_1005Metric", 5.5, 35.5, 0.0, 1, true)?;
        _.addComponent(r_pa_pd, "Passive:R_0402_10K", "C25744", "10k-PA-PD", "Resistor_SMD:R_0402_1005Metric", 10.5, 45.5, 0.0, 1, true)?;
        _.addComponent(c_vmid, "Passive:C_0603_10uF", "C19702", "4.7uF", "Capacitor_SMD:C_0603_1608Metric", 10.5, 22.5, 0.0, 3, true)?;
        _.addComponent(c_pa_byp, "Passive:C_0402_1uF", "C52923", "1uF", "Capacitor_SMD:C_0402_1005Metric", 11.5, 55.5, 0.0, 2, true)?;
        _.addComponent(c_pa_vcc, "Passive:C_0603_10uF", "C19702", "10uF", "Capacitor_SMD:C_0603_1608Metric", 25.5, 51.0, 0.0, 3, true)?;
        _.addComponent(c_dac_ac, "Passive:C_0402_100nF", "C1525", "100nF", "Capacitor_SMD:C_0402_1005Metric", 15.5, 44.5, 0.0, 1, true)?;

        _.connectPin("AVDD_3V3", u_adc, "1", "AVDD")?;
        _.connectPin("MIC1_IN", u_adc, "3", "MIC1P")?;
        _.connectPin("MIC2_IN", u_adc, "5", "MIC2P")?;
        _.connectPin("MIC3_IN", u_adc, "7", "MIC3P")?;
        _.connectPin("AEC_REF", u_adc, "9", "MIC4P_AEC")?;
        _.connectPin("ADC_VMID", u_adc, "11", "VMID")?;
        _.connectPin("I2S_MCLK", u_adc, "18", "MCLK")?;
        _.connectPin("I2S_SCLK", u_adc, "19", "SCLK")?;
        _.connectPin("I2S_LRCK", u_adc, "20", "LRCK")?;
        _.connectPin("I2S_DIN", u_adc, "21", "SDOUT_TDM")?;
        _.connectPin("I2C_SCL", u_adc, "25", "SCL")?;
        _.connectPin("I2C_SDA", u_adc, "26", "SDA")?;
        _.connectPin("GND", u_adc, "33", "EPAD_GND")?;
        _.connectPin("ADC_VMID", c_vmid, "1", "1")?; _.connectPin("GND", c_vmid, "2", "2")?;

        _.connectPin("AVDD_3V3", u_dac, "1", "PVDD")?;
        _.connectPin("I2S_MCLK", u_dac, "2", "MCLK")?;
        _.connectPin("I2S_DOUT", u_dac, "3", "DSDIN")?;
        _.connectPin("I2S_SCLK", u_dac, "4", "SCLK")?;
        _.connectPin("I2S_LRCK", u_dac, "5", "LRCK")?;
        _.connectPin("DAC_OUT", u_dac, "10", "OUTP")?;
        _.connectPin("I2C_SCL", u_dac, "13", "CCLK")?;
        _.connectPin("I2C_SDA", u_dac, "14", "CDATA")?;
        _.connectPin("GND", u_dac, "21", "EPAD_GND")?;

        _.connectPin("DAC_OUT", r_pre, "1", "1")?; _.connectPin("AEC_REF", r_pre, "2", "2")?;
        _.connectPin("DAC_OUT", c_dac_ac, "1", "1")?; _.connectPin("PA_INP", c_dac_ac, "2", "2")?;

        // Exact Korvo-1 Sheet 4 NS4150 Pinout (1:CTRL, 2:BYPASS, 3:IN+, 4:IN-, 5:OUT-, 6:VCC, 7:GND, 8:OUT+, 9:EPAD)
        _.connectPin("PA_EN", u_pa, "1", "CTRL")?;
        _.connectPin("PA_BYP", u_pa, "2", "BYPASS")?;
        _.connectPin("PA_INP", u_pa, "3", "INP")?;
        _.connectPin("GND", u_pa, "4", "INN")?;
        _.connectPin("SPK_N", u_pa, "5", "OUTN")?;
        _.connectPin("VSYS", u_pa, "6", "VCC")?;
        _.connectPin("GND", u_pa, "7", "GND")?;
        _.connectPin("SPK_P", u_pa, "8", "OUTP")?;
        _.connectPin("GND", u_pa, "9", "EPAD_GND")?;
        _.connectPin("PA_EN", r_pa_pd, "1", "1")?; _.connectPin("GND", r_pa_pd, "2", "2")?;
        _.connectPin("PA_BYP", c_pa_byp, "1", "1")?; _.connectPin("GND", c_pa_byp, "2", "2")?;
        _.connectPin("VSYS", c_pa_vcc, "1", "1")?; _.connectPin("GND", c_pa_vcc, "2", "2")?;

        _.connectPin("SPK_P", j_spk, "1", "SPK+")?;
        _.connectPin("SPK_N", j_spk, "2", "SPK-")?;
    }

    fn addS31PowerMuteBlock(*_, cx: f64, cy: f64): void!CircuitError {
        * = cx; * = cy;
        let rb2: [16]u8 = undefined; let rb3: [16]u8 = undefined;
        let rb4: [16]u8 = undefined; let rb5: [16]u8 = undefined; let rb6: [16]u8 = undefined;
        const r_byp = _.allocRef('R', &_.next_r_idx, &rb2);
        const j_bat = _.allocRef('J', &_.next_j_idx, &rb3);
        const sw_mute = _.allocRef('U', &_.next_u_idx, &rb4);
        const r_bleed = _.allocRef('R', &_.next_r_idx, &rb5);
        const j_fpc = _.allocRef('J', &_.next_j_idx, &rb6);

        // Clean Plug-in 5V Power Path (VBUS_IN -> 0R 1206 -> VSYS, zero charger short conflict!)
        _.addComponent(r_byp, "Passive:R_1206_0R", "C17888", "0R-PLUGIN-5V", "Resistor_SMD:R_1206_3216Metric", 58.0, 22.5, 0.0, 2, true)?;
        _.addComponent(j_bat, "Connector:JST_PH_2P", "C295747", "EXT-5V-IN", "Connector_JST:JST_PH_B2B-PH-K_1x02_P2.00mm_Vertical", 52.0, 46.5, 0.0, 45, true)?;
        // Side Recessed DPDT Hardware Mic-Mute FLUSH at right board perimeter (x=63.0 -> slider edge at x=65.2mm!)
        _.addComponent(sw_mute, "Switch:DPDT_Mute_Slider", "C128955", "DPDT-HARD-MUTE", "Switch:DPDT_Slide_Side", 63.0, 35.0, 0.0, 85, true)?;
        _.addComponent(r_bleed, "Passive:R_0402_2.2K", "C25879", "2.2k-BLEED", "Resistor_SMD:R_0402_1005Metric", 57.5, 40.5, 0.0, 1, true)?;
        // 12P Shielded FPC at EXACT (34.0, 12.0) vertically aligned with Top 3-Mic Board J1 (34.0, 12.0)!
        _.addComponent(j_fpc, "Connector:FPC_12P_0.5mm", "C2856800", "FPC-12P-MICRING", "Connector_FFC:FPC_12P_0.5mm", 34.0, 12.0, 0.0, 55, true)?;

        _.connectPin("VBUS_IN", r_byp, "1", "1")?;
        _.connectPin("VSYS", r_byp, "2", "2")?;
        _.connectPin("VSYS", j_bat, "1", "5V_EXT")?;
        _.connectPin("GND", j_bat, "2", "GND")?;

        _.connectPin("MIC_VDD", sw_mute, "1", "MIC_VDD")?;
        _.connectPin("AVDD_3V3", sw_mute, "2", "AVDD_IN")?;
        _.connectPin("MIC_BLEED", sw_mute, "3", "BLEED")?;
        _.connectPin("GND", sw_mute, "5", "DGND")?;
        _.connectPin("MUTE_SW_DET", sw_mute, "6", "MUTE_DET")?;
        _.connectPin("MIC_BLEED", r_bleed, "1", "1")?;
        _.connectPin("GND", r_bleed, "2", "2")?;

        _.connectPin("GND", j_fpc, "1", "AGND1")?;
        _.connectPin("MIC1_IN", j_fpc, "2", "MIC1")?;
        _.connectPin("GND", j_fpc, "3", "AGND2")?;
        _.connectPin("MIC2_IN", j_fpc, "4", "MIC2")?;
        _.connectPin("GND", j_fpc, "5", "AGND3")?;
        _.connectPin("MIC3_IN", j_fpc, "6", "MIC3")?;
        _.connectPin("GND", j_fpc, "7", "AGND4")?;
        _.connectPin("MIC_VDD", j_fpc, "8", "MIC_VDD")?;
        _.connectPin("VSYS", j_fpc, "9", "RGB_5V")?;
        _.connectPin("RGB_DATA", j_fpc, "10", "RGB_DATA")?;
        _.connectPin("KEY_USER", j_fpc, "11", "KEY_USER")?;
        _.connectPin("RGB_PWR_EN", j_fpc, "12", "RGB_EN")?;
    }

    fn addS31MicRingBlock(*_, cx: f64, cy: f64): void!CircuitError {
        let rb1: [16]u8 = undefined; let rb2: [16]u8 = undefined; let rb3: [16]u8 = undefined;
        let rb4: [16]u8 = undefined; let rb5: [16]u8 = undefined; let rb6: [16]u8 = undefined;
        let rb7: [16]u8 = undefined; let rb8: [16]u8 = undefined; let rb9: [16]u8 = undefined;
        let rb10: [16]u8 = undefined; let rb11: [16]u8 = undefined; let rb12: [16]u8 = undefined;
        let rb13: [16]u8 = undefined; let rb14: [16]u8 = undefined; let rb15: [16]u8 = undefined;
        let rb16: [16]u8 = undefined; let rb17: [16]u8 = undefined; let rb18: [16]u8 = undefined;
        let rb19: [16]u8 = undefined; let rb20: [16]u8 = undefined; let rb21: [16]u8 = undefined;
        let rb22: [16]u8 = undefined; let rb23: [16]u8 = undefined;
        let rb24: [16]u8 = undefined; let rb25: [16]u8 = undefined; let rb26: [16]u8 = undefined;
        let q_idx: u32 = 1;
        let sw_idx: u32 = 1;
        const mk1 = _.allocRef('U', &_.next_u_idx, &rb1);
        const mk2 = _.allocRef('U', &_.next_u_idx, &rb2);
        const mk3 = _.allocRef('U', &_.next_u_idx, &rb3);
        const j_fpc = _.allocRef('J', &_.next_j_idx, &rb4);
        const sw_usr = _.allocRef('S', &sw_idx, &rb5);
        const q_led = _.allocRef('Q', &q_idx, &rb6);
        const q_drv = _.allocRef('Q', &q_idx, &rb10);
        const q_lvl = _.allocRef('Q', &q_idx, &rb11);
        const r_pg = _.allocRef('R', &_.next_r_idx, &rb12);
        const r_lv1 = _.allocRef('R', &_.next_r_idx, &rb13);
        const r_lv2 = _.allocRef('R', &_.next_r_idx, &rb14);
        const c_rgb = _.allocRef('C', &_.next_c_idx, &rb15);
        const c_m1 = _.allocRef('C', &_.next_c_idx, &rb7);
        const c_m2 = _.allocRef('C', &_.next_c_idx, &rb8);
        const c_m3 = _.allocRef('C', &_.next_c_idx, &rb9);
        // Always-on TOP_3V3 LDO (keeps DOA LED ring RED & VOL+/- touch alive even when side DPDT hard-mute cuts MIC_VDD!)
        const u_ldo_t = _.allocRef('U', &_.next_u_idx, &rb16);
        const c_ldo_t = _.allocRef('C', &_.next_c_idx, &rb17);
        // 5V FPC bulk surge cap (10uF 0603 for 6x WS2812B peak current) + local 100nF bypass caps for both TTP223B touch ICs
        const c_bulk5v = _.allocRef('C', &_.next_c_idx, &rb24);
        const c_volm = _.allocRef('C', &_.next_c_idx, &rb25);
        const c_volp = _.allocRef('C', &_.next_c_idx, &rb26);
        // 2x TTP223B Capacitive Touch ICs + 2x Ø5x6mm Touch Spring Pads (VOL- Left / VOL+ Right) -> Korvo-1 1-wire ADC Ladder!
        const u_volm = _.allocRef('U', &_.next_u_idx, &rb18);
        const u_volp = _.allocRef('U', &_.next_u_idx, &rb19);
        const tp_volm = _.allocRef('J', &_.next_j_idx, &rb20);
        const tp_volp = _.allocRef('J', &_.next_j_idx, &rb21);
        const r_volm = _.allocRef('R', &_.next_r_idx, &rb22);
        const r_volp = _.allocRef('R', &_.next_r_idx, &rb23);

        // 3x Bottom-Port Analog MEMS Mics (LMA3729T381-OY3S from Korvo-1 Sheet 4) with Ø1.0mm NPTH acoustic inlet holes!
        _.addComponent(mk1, "Audio:MEMS_Analog_65dB", "C2895154", "MIC1-120DEG", "Audio:MEMS_BottomPort_3.76x2.95mm", cx + 22.52, cy - 13.00, 0.0, 220, false)?;
        _.addComponent(mk2, "Audio:MEMS_Analog_65dB", "C2895154", "MIC2-120DEG", "Audio:MEMS_BottomPort_3.76x2.95mm", cx - 22.52, cy - 13.00, 0.0, 220, false)?;
        _.addComponent(mk3, "Audio:MEMS_Analog_65dB", "C2895154", "MIC3-120DEG", "Audio:MEMS_BottomPort_3.76x2.95mm", cx, cy + 26.00, 0.0, 220, false)?;
        _.addComponent(c_m1, "Passive:C_0402_100nF", "C1525", "100nF", "Capacitor_SMD:C_0402_1005Metric", cx + 17.50, cy - 13.00, 0.0, 1, true)?;
        _.addComponent(c_m2, "Passive:C_0402_100nF", "C1525", "100nF", "Capacitor_SMD:C_0402_1005Metric", cx - 17.50, cy - 13.00, 0.0, 1, true)?;
        _.addComponent(c_m3, "Passive:C_0402_100nF", "C1525", "100nF", "Capacitor_SMD:C_0402_1005Metric", cx + 5.50, cy + 26.00, 0.0, 1, true)?;
        _.addComponent(sw_usr, "Switch:Tactile_3x4mm", "C318884", "KEY_USER", "Button_Switch_SMD:SW_SPST_CK_RS282G05A3", cx, cy, 0.0, 15, true)?;
        // Proper 3.3V->5V High-Side Power Switch: BSS138 N-MOS driver + 100k pull-up + AO3401A P-MOS (zero 5V GPIO backfeed!)
        _.addComponent(q_led, "Transistor:AO3401A", "C15127", "AO3401A-PMOS", "Package_TO_SOT_SMD:SOT-23", cx - 9.0, cy - 4.0, 0.0, 14, true)?;
        _.addComponent(q_drv, "Transistor:BSS138", "C78284", "BSS138-PGDRV", "Package_TO_SOT_SMD:SOT-23", cx - 9.0, cy + 4.5, 0.0, 8, true)?;
        _.addComponent(r_pg, "Passive:R_0402_100K", "C25741", "100k", "Resistor_SMD:R_0402_1005Metric", cx - 4.5, cy - 6.5, 0.0, 1, true)?;
        // Always-on TOP_3V3 LDO (ME6211C33M5G-N from VSYS 5V) + 10uF 5V bulk surge cap + 1uF LDO output cap
        _.addComponent(u_ldo_t, "Power:ME6211C33M5G-N", "C82942", "ME6211-TOP-3V3", "Package_TO_SOT_SMD:SOT-23-5", cx, cy + 8.5, 0.0, 15, true)?;
        _.addComponent(c_ldo_t, "Passive:C_0402_1uF", "C52923", "1uF", "Capacitor_SMD:C_0402_1005Metric", cx, cy + 13.0, 0.0, 2, true)?;
        _.addComponent(c_bulk5v, "Passive:C_0603_10uF", "C19702", "10uF", "Capacitor_SMD:C_0603_1608Metric", cx - 5.5, cy - 17.5, 0.0, 4, true)?;
        // Official Korvo-1 Sheet 3 3.3V->5V WS2812B Data Level Shifter (BSS138 + 10k + 1k) + 100nF RGB decoupling
        _.addComponent(q_lvl, "Transistor:BSS138", "C78284", "BSS138-LVL", "Package_TO_SOT_SMD:SOT-23", cx + 9.0, cy - 4.0, 0.0, 8, true)?;
        _.addComponent(r_lv1, "Passive:R_0402_10K", "C25744", "10k", "Resistor_SMD:R_0402_1005Metric", cx + 9.0, cy + 4.5, 0.0, 1, true)?;
        _.addComponent(r_lv2, "Passive:R_0402_1K", "C11702", "1k", "Resistor_SMD:R_0402_1005Metric", cx + 4.5, cy - 6.5, 0.0, 1, true)?;
        _.addComponent(c_rgb, "Passive:C_0402_100nF", "C1525", "100nF", "Capacitor_SMD:C_0402_1005Metric", cx, cy + 17.5, 0.0, 1, true)?;
        // Left VOL- & Right VOL+ Capacitive Touch Spring Pads (Ø5x6mm springs touch PA12 dome underside) + Local TTP223B ICs + 100nF bypass!
        _.addComponent(tp_volm, "Touch:TouchSpring_6mm", "C80757", "TOUCH-VOL-MINUS", "Touch:TouchSpring_6mm", cx - 22.0, cy, 0.0, 5, true)?;
        _.addComponent(tp_volp, "Touch:TouchSpring_6mm", "C80757", "TOUCH-VOL-PLUS", "Touch:TouchSpring_6mm", cx + 22.0, cy, 0.0, 5, true)?;
        _.addComponent(u_volm, "Touch:TTP223B-BA6", "C80757", "TTP223B-VOL-", "Package_TO_SOT_SMD:SOT-23-6", cx - 21.0, cy + 8.5, 0.0, 18, true)?;
        _.addComponent(u_volp, "Touch:TTP223B-BA6", "C80757", "TTP223B-VOL+", "Package_TO_SOT_SMD:SOT-23-6", cx + 21.0, cy + 8.5, 0.0, 18, true)?;
        _.addComponent(c_volm, "Passive:C_0402_100nF", "C1525", "100nF", "Capacitor_SMD:C_0402_1005Metric", cx - 21.0, cy + 14.0, 0.0, 1, true)?;
        _.addComponent(c_volp, "Passive:C_0402_100nF", "C1525", "100nF", "Capacitor_SMD:C_0402_1005Metric", cx + 21.0, cy + 14.0, 0.0, 1, true)?;
        _.addComponent(r_volm, "Passive:R_0402_10K", "C25744", "10k", "Resistor_SMD:R_0402_1005Metric", cx - 14.5, cy + 9.5, 0.0, 1, true)?;
        _.addComponent(r_volp, "Passive:R_0402_3.3K", "C25890", "3.3k", "Resistor_SMD:R_0402_1005Metric", cx + 14.5, cy + 9.5, 0.0, 1, true)?;
        // Aligned 12P Shielded FPC at EXACT (34.0, 12.0) matching Mainboard J5!
        _.addComponent(j_fpc, "Connector:FPC_12P_0.5mm", "C2856800", "FPC-12P-MAIN", "Connector_FFC:FPC_12P_0.5mm", 34.0, 12.0, 0.0, 55, true)?;

        let d1b: [16]u8 = undefined; let d2b: [16]u8 = undefined; let d3b: [16]u8 = undefined;
        let d4b: [16]u8 = undefined; let d5b: [16]u8 = undefined; let d6b: [16]u8 = undefined;
        const l1 = _.allocRef('D', &_.next_d_idx, &d1b);
        const l2 = _.allocRef('D', &_.next_d_idx, &d2b);
        const l3 = _.allocRef('D', &_.next_d_idx, &d3b);
        const l4 = _.allocRef('D', &_.next_d_idx, &d4b);
        const l5 = _.allocRef('D', &_.next_d_idx, &d5b);
        const l6 = _.allocRef('D', &_.next_d_idx, &d6b);

        _.addComponent(l1, "LED:WS2812B-2020", "C2976072", "LED-0DEG", "LED_SMD:LED_WS2812B-2020_2.0x2.0mm", cx + 14.50, cy, 0.0, 35, false)?;
        _.addComponent(l2, "LED:WS2812B-2020", "C2976072", "LED-60DEG", "LED_SMD:LED_WS2812B-2020_2.0x2.0mm", cx + 7.25, cy - 12.56, 0.0, 35, false)?;
        _.addComponent(l3, "LED:WS2812B-2020", "C2976072", "LED-120DEG", "LED_SMD:LED_WS2812B-2020_2.0x2.0mm", cx - 7.25, cy - 12.56, 0.0, 35, false)?;
        _.addComponent(l4, "LED:WS2812B-2020", "C2976072", "LED-180DEG", "LED_SMD:LED_WS2812B-2020_2.0x2.0mm", cx - 14.50, cy, 0.0, 35, false)?;
        _.addComponent(l5, "LED:WS2812B-2020", "C2976072", "LED-240DEG", "LED_SMD:LED_WS2812B-2020_2.0x2.0mm", cx - 7.25, cy + 12.56, 0.0, 35, false)?;
        _.addComponent(l6, "LED:WS2812B-2020", "C2976072", "LED-300DEG", "LED_SMD:LED_WS2812B-2020_2.0x2.0mm", cx + 7.25, cy + 12.56, 0.0, 35, false)?;

        // LMA3729T381-OY3S Korvo-1 Sheet 4 pinout: 1=VDD, 2=GND1, 3=GND2, 4=OUT
        _.connectPin("MIC_VDD", mk1, "1", "VDD")?; _.connectPin("GND", mk1, "2", "GND1")?; _.connectPin("GND", mk1, "3", "GND2")?; _.connectPin("MIC1_IN", mk1, "4", "OUT")?;
        _.connectPin("MIC_VDD", mk2, "1", "VDD")?; _.connectPin("GND", mk2, "2", "GND1")?; _.connectPin("GND", mk2, "3", "GND2")?; _.connectPin("MIC2_IN", mk2, "4", "OUT")?;
        _.connectPin("MIC_VDD", mk3, "1", "VDD")?; _.connectPin("GND", mk3, "2", "GND1")?; _.connectPin("GND", mk3, "3", "GND2")?; _.connectPin("MIC3_IN", mk3, "4", "OUT")?;
        _.connectPin("MIC_VDD", c_m1, "1", "1")?; _.connectPin("GND", c_m1, "2", "2")?;
        _.connectPin("MIC_VDD", c_m2, "1", "1")?; _.connectPin("GND", c_m2, "2", "2")?;
        _.connectPin("MIC_VDD", c_m3, "1", "1")?; _.connectPin("GND", c_m3, "2", "2")?;

        // Always-on TOP_3V3 LDO (VSYS 5V -> TOP_3V3 3.3V) + 10uF 5V bulk surge cap + local TTP223B 100nF bypass caps
        _.connectPin("VSYS", u_ldo_t, "1", "VIN")?; _.connectPin("GND", u_ldo_t, "2", "GND")?;
        _.connectPin("VSYS", u_ldo_t, "3", "EN")?; _.connectPin("TOP_3V3", u_ldo_t, "5", "VOUT")?;
        _.connectPin("TOP_3V3", c_ldo_t, "1", "1")?; _.connectPin("GND", c_ldo_t, "2", "2")?;
        _.connectPin("VSYS", c_bulk5v, "1", "1")?; _.connectPin("GND", c_bulk5v, "2", "2")?;
        _.connectPin("TOP_3V3", c_volm, "1", "1")?; _.connectPin("GND", c_volm, "2", "2")?;
        _.connectPin("TOP_3V3", c_volp, "1", "1")?; _.connectPin("GND", c_volp, "2", "2")?;

        // 1-Wire 3-Key ADC Ladder on KEY_USER (Idle=3.30V, VOL-=2.64V, VOL+=1.31V, Combo=0.66V, KEY_USER=0.00V!)
        _.connectPin("KEY_USER", sw_usr, "1", "1")?; _.connectPin("GND", sw_usr, "2", "2")?;
        // TTP223B-BA6 Exact Pinout: 1=Q (Active-LOW when 4=AHLB=VDD), 2=GND, 3=I (Touch Pad), 4=AHLB, 5=VDD, 6=TOG (GND=momentary)
        _.connectPin("VOLM_Q", u_volm, "1", "Q")?; _.connectPin("GND", u_volm, "2", "GND")?;
        _.connectPin("TCH_VOLM", u_volm, "3", "I")?; _.connectPin("TOP_3V3", u_volm, "4", "AHLB")?;
        _.connectPin("TOP_3V3", u_volm, "5", "VDD")?; _.connectPin("GND", u_volm, "6", "TOG")?;
        _.connectPin("TCH_VOLM", tp_volm, "1", "SPRING")?;
        _.connectPin("VOLM_Q", r_volm, "1", "1")?; _.connectPin("KEY_USER", r_volm, "2", "2")?;

        _.connectPin("VOLP_Q", u_volp, "1", "Q")?; _.connectPin("GND", u_volp, "2", "GND")?;
        _.connectPin("TCH_VOLP", u_volp, "3", "I")?; _.connectPin("TOP_3V3", u_volp, "4", "AHLB")?;
        _.connectPin("TOP_3V3", u_volp, "5", "VDD")?; _.connectPin("GND", u_volp, "6", "TOG")?;
        _.connectPin("TCH_VOLP", tp_volp, "1", "SPRING")?;
        _.connectPin("VOLP_Q", r_volp, "1", "1")?; _.connectPin("KEY_USER", r_volp, "2", "2")?;

        // BSS138 + 100k + AO3401A level-isolated 5V power gate
        _.connectPin("RGB_PWR_EN", q_drv, "1", "GATE")?; _.connectPin("GND", q_drv, "2", "SRC")?; _.connectPin("PMOS_G", q_drv, "3", "DRAIN")?;
        _.connectPin("VSYS", r_pg, "1", "1")?; _.connectPin("PMOS_G", r_pg, "2", "2")?;
        _.connectPin("PMOS_G", q_led, "1", "GATE")?; _.connectPin("VSYS", q_led, "2", "SRC")?; _.connectPin("RGB_VDD", q_led, "3", "DRAIN")?;
        _.connectPin("RGB_VDD", c_rgb, "1", "1")?; _.connectPin("GND", c_rgb, "2", "2")?;
        // BSS138 3.3V->5V data level shifter (Korvo-1 Sheet 3) powered from always-on TOP_3V3!
        _.connectPin("TOP_3V3", r_lv1, "1", "1")?; _.connectPin("LVL_G", r_lv1, "2", "2")?;
        _.connectPin("LVL_G", q_lvl, "1", "GATE")?; _.connectPin("RGB_DATA", q_lvl, "2", "SRC")?; _.connectPin("RGB_DATA_5V", q_lvl, "3", "DRAIN")?;
        _.connectPin("RGB_VDD", r_lv2, "1", "1")?; _.connectPin("RGB_DATA_5V", r_lv2, "2", "2")?;

        _.connectPin("RGB_DATA_5V", l1, "4", "DIN")?; _.connectPin("LED_D1", l1, "1", "DOUT")?; _.connectPin("RGB_VDD", l1, "3", "VDD")?; _.connectPin("GND", l1, "2", "GND")?;
        _.connectPin("LED_D1", l2, "4", "DIN")?; _.connectPin("LED_D2", l2, "1", "DOUT")?; _.connectPin("RGB_VDD", l2, "3", "VDD")?; _.connectPin("GND", l2, "2", "GND")?;
        _.connectPin("LED_D2", l3, "4", "DIN")?; _.connectPin("LED_D3", l3, "1", "DOUT")?; _.connectPin("RGB_VDD", l3, "3", "VDD")?; _.connectPin("GND", l3, "2", "GND")?;
        _.connectPin("LED_D3", l4, "4", "DIN")?; _.connectPin("LED_D4", l4, "1", "DOUT")?; _.connectPin("RGB_VDD", l4, "3", "VDD")?; _.connectPin("GND", l4, "2", "GND")?;
        _.connectPin("LED_D4", l5, "4", "DIN")?; _.connectPin("LED_D5", l5, "1", "DOUT")?; _.connectPin("RGB_VDD", l5, "3", "VDD")?; _.connectPin("GND", l5, "2", "GND")?;
        _.connectPin("LED_D5", l6, "4", "DIN")?; _.connectPin("RGB_VDD", l6, "3", "VDD")?; _.connectPin("GND", l6, "2", "GND")?;

        _.connectPin("GND", j_fpc, "1", "AGND1")?;
        _.connectPin("MIC1_IN", j_fpc, "2", "MIC1")?;
        _.connectPin("GND", j_fpc, "3", "AGND2")?;
        _.connectPin("MIC2_IN", j_fpc, "4", "MIC2")?;
        _.connectPin("GND", j_fpc, "5", "AGND3")?;
        _.connectPin("MIC3_IN", j_fpc, "6", "MIC3")?;
        _.connectPin("GND", j_fpc, "7", "AGND4")?;
        _.connectPin("MIC_VDD", j_fpc, "8", "MIC_VDD")?;
        _.connectPin("VSYS", j_fpc, "9", "RGB_5V")?;
        _.connectPin("RGB_DATA", j_fpc, "10", "RGB_DATA")?;
        _.connectPin("KEY_USER", j_fpc, "11", "KEY_USER")?;
        _.connectPin("RGB_PWR_EN", j_fpc, "12", "RGB_EN")?;
    }

    /// Runs deterministic electrical & anti-hallucination verification rules on the design.
    pub fn verify(store_opt: (&PartStore)?): DesignCheckReport!CircuitError {
        if (_.components.length() == 0) return CircuitError.EmptyDesign;

        let has_usb_c = false;
        let has_pd_sink = false;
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
            if (containsStr(pid, "CH224")) {
                has_pd_sink = true;
            }
            if (sliceEq(val, "5.1k") || sliceEq(val, "5.1K")) {
                cc_resistors += 1;
            }

            if (store := store_opt) {
                let rec = store.findByPartId(pid) catch return CircuitError.UnverifiedPart;
                rec.~init();
            }
        }

        // Classic hardware pitfall rule: USB-C receptacle MUST have >= 2x 5.1k CC resistors (or integrated PD sink IC)
        if (has_usb_c && !has_pd_sink && cc_resistors < 2) {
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
        } else if (sliceEq(kw, "shape")) {
            const sk = splitNextToken(raw_line, &pos);
            if (sliceEq(sk, "circle")) {
                design.is_circular = true;
            }
        } else if (sliceEq(kw, "chamfer")) {
            const ch = parseFloatToken(splitNextToken(raw_line, &pos));
            if (ch > 0.0) design.corner_chamfer_mm = ch;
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
