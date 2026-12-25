// src/dsl/sensorBlocks.cp
// Flagship #3 (`CapSense P1`) Industrial Environmental, 24GHz mmWave Presence Radar
// & Isolated RS-485 Hardware Building Blocks (`@eda/capsense-env-radar`, `@eda/capsense-rs485-oled`).
// Modularized out of `src/dsl/circuit.cp` to enforce strict <= 1,500 lines/file hygiene.
// 100% Strict-RAII compliant (zero raw manual heap allocations).

import { CircuitError, ConstraintKind } from "./types.cp";
import { CircuitDesign } from "./circuit.cp";

/// `@eda/capsense-env-radar`: Bosch BME688 VOC/Temp/Humidity/Pressure Sensor + Dual 4.7k I2C Pull-Ups
/// + 100nF Decoupling + 24GHz mmWave Presence Radar Header (LD2410B/C compatible).
pub fn addCapSenseEnvRadarBlock(d: *CircuitDesign, cx: f64, cy: f64): void!CircuitError {
    let b1: [16]u8 = undefined;
    let b2: [16]u8 = undefined;
    let b3: [16]u8 = undefined;
    let b4: [16]u8 = undefined;
    let b5: [16]u8 = undefined;
    let b6: [16]u8 = undefined;

    const u_env = d.allocRef('U', &d.next_u_idx, &b1);
    const r_sda = d.allocRef('R', &d.next_r_idx, &b2);
    const r_scl = d.allocRef('R', &d.next_r_idx, &b3);
    const c_env = d.allocRef('C', &d.next_c_idx, &b4);
    const j_rad = d.allocRef('J', &d.next_j_idx, &b5);
    const r_rad = d.allocRef('R', &d.next_r_idx, &b6);
    let b7: [16]u8 = undefined;
    const c_vbat = d.allocRef('C', &d.next_c_idx, &b7);

    d.addComponent(u_env, "Sensor:BME688_ENV", "C2918231", "BME688", "Package_SO:SOIC-8_3.9x4.9mm_P1.27mm", cx, cy, 0.0, 290, false)?;
    d.addComponent(r_sda, "Passive:R_0402_4.7K", "C25900", "4.7k", "Resistor_SMD:R_0402_1005Metric", cx - 6.0, cy - 3.5, 0.0, 1, true)?;
    d.addComponent(r_scl, "Passive:R_0402_4.7K", "C25900", "4.7k", "Resistor_SMD:R_0402_1005Metric", cx - 6.0, cy + 3.5, 0.0, 1, true)?;
    d.addComponent(c_env, "Passive:C_0402_100nF", "C1525", "100nF", "Capacitor_SMD:C_0402_1005Metric", cx + 6.0, cy - 3.5, 0.0, 1, true)?;
    d.addComponent(j_rad, "Connector:JST_PH_2P", "C295747", "MMWAVE-24G-OUT", "Connector_JST:JST_PH_B2B-PH-K_1x02_P2.00mm_Vertical", cx, cy - 11.0, 0.0, 45, true)?;
    d.addComponent(r_rad, "Passive:R_0402_10K", "C25744", "10k", "Resistor_SMD:R_0402_1005Metric", cx + 6.0, cy + 3.5, 0.0, 1, true)?;
    d.addComponent(c_vbat, "Passive:C_0603_10uF", "C19702", "10uF", "Capacitor_SMD:C_0603_1608Metric", cx, cy + 9.0, 0.0, 3, true)?;

    // BME688 I2C Mode (CSB=3V3, SDO=GND -> 0x76)
    d.connectPin("GND", u_env, "1", "GND1")?;
    d.connectPin("3V3", u_env, "2", "CSB")?;
    d.connectPin("I2C_SDA", u_env, "3", "SDI")?;
    d.connectPin("I2C_SCL", u_env, "4", "SCK")?;
    d.connectPin("GND", u_env, "5", "SDO")?;
    d.connectPin("3V3", u_env, "6", "VDDIO")?;
    d.connectPin("GND", u_env, "7", "GND2")?;
    d.connectPin("3V3", u_env, "8", "VDD")?;

    // Pull-ups + decoupling + mmWave radar presence output pull-down
    d.connectPin("3V3", r_sda, "1", "1")?;
    d.connectPin("I2C_SDA", r_sda, "2", "2")?;
    d.connectPin("3V3", r_scl, "1", "1")?;
    d.connectPin("I2C_SCL", r_scl, "2", "2")?;
    d.connectPin("3V3", c_env, "1", "1")?;
    d.connectPin("GND", c_env, "2", "2")?;

    d.connectPin("RADAR_PRESENCE", j_rad, "1", "OUT")?;
    d.connectPin("GND", j_rad, "2", "GND")?;
    d.connectPin("RADAR_PRESENCE", r_rad, "1", "1")?;
    d.connectPin("GND", r_rad, "2", "2")?;
    d.connectPin("VBAT", c_vbat, "1", "1")?;
    d.connectPin("GND", c_vbat, "2", "2")?;

    d.addConstraint(ConstraintKind.DecoupleClose, c_env, u_env, 3.0)?;
}

/// `@eda/capsense-rs485-oled`: Industrial Half-Duplex RS-485 Transceiver (SP3485EN, 3.3V)
/// + 120-ohm Bus Termination + SM712 Asymmetric ESD Suppressor + 100nF Decoupling + Bus Header.
pub fn addCapSenseRs485OledBlock(d: *CircuitDesign, cx: f64, cy: f64): void!CircuitError {
    let b1: [16]u8 = undefined;
    let b2: [16]u8 = undefined;
    let b3: [16]u8 = undefined;
    let b4: [16]u8 = undefined;
    let b5: [16]u8 = undefined;
    let b6: [16]u8 = undefined;

    const u_485 = d.allocRef('U', &d.next_u_idx, &b1);
    const d_esd = d.allocRef('D', &d.next_d_idx, &b2);
    const r_term = d.allocRef('R', &d.next_r_idx, &b3);
    const c_485 = d.allocRef('C', &d.next_c_idx, &b4);
    const j_bus = d.allocRef('J', &d.next_j_idx, &b5);
    const r_de = d.allocRef('R', &d.next_r_idx, &b6);

    d.addComponent(u_485, "Interface:SP3485EN_SOIC8", "C8963", "SP3485EN", "Package_SO:SOIC-8_3.9x4.9mm_P1.27mm", cx, cy, 0.0, 95, true)?;
    d.addComponent(d_esd, "Protection:SM712_RS485_ESD", "C135714", "SM712", "Package_TO_SOT_SMD:SOT-23", cx + 6.5, cy + 4.5, 0.0, 48, true)?;
    d.addComponent(r_term, "Passive:R_0402_120R", "C25079", "120R", "Resistor_SMD:R_0402_1005Metric", cx + 6.5, cy - 3.5, 0.0, 1, true)?;
    d.addComponent(c_485, "Passive:C_0402_100nF", "C1525", "100nF", "Capacitor_SMD:C_0402_1005Metric", cx - 6.0, cy - 3.5, 0.0, 1, true)?;
    d.addComponent(j_bus, "Connector:JST_PH_2P", "C295747", "RS485-AB", "Connector_JST:JST_PH_B2B-PH-K_1x02_P2.00mm_Vertical", cx, cy - 11.0, 0.0, 45, true)?;
    d.addComponent(r_de, "Passive:R_0402_10K", "C25744", "10k", "Resistor_SMD:R_0402_1005Metric", cx - 6.0, cy + 3.5, 0.0, 1, true)?;

    // SP3485EN 8-pin pinout: 1=RO, 2=RE_N, 3=DE, 4=DI, 5=GND, 6=A, 7=B, 8=VCC
    d.connectPin("I2C_SDA", u_485, "1", "RO")?;
    d.connectPin("RS485_DE", u_485, "2", "RE_N")?;
    d.connectPin("RS485_DE", u_485, "3", "DE")?;
    d.connectPin("I2C_SCL", u_485, "4", "DI")?;
    d.connectPin("GND", u_485, "5", "GND")?;
    d.connectPin("RS485_A", u_485, "6", "A")?;
    d.connectPin("RS485_B", u_485, "7", "B")?;
    d.connectPin("3V3", u_485, "8", "VCC")?;

    // DE fail-safe pull-down to RX mode + 120R bus termination + SM712 ESD + 100nF decoupling
    d.connectPin("RS485_DE", r_de, "1", "1")?;
    d.connectPin("GND", r_de, "2", "2")?;
    d.connectPin("3V3", c_485, "1", "1")?;
    d.connectPin("GND", c_485, "2", "2")?;
    d.connectPin("RS485_A", r_term, "1", "1")?;
    d.connectPin("RS485_B", r_term, "2", "2")?;
    d.connectPin("RS485_A", d_esd, "1", "K1")?;
    d.connectPin("RS485_B", d_esd, "2", "K2")?;
    d.connectPin("GND", d_esd, "3", "GND")?;
    d.connectPin("RS485_A", j_bus, "1", "A")?;
    d.connectPin("RS485_B", j_bus, "2", "B")?;

    d.addConstraint(ConstraintKind.DecoupleClose, c_485, u_485, 3.0)?;
}
