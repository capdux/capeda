// src/dsl/motorBlocks.cp
// Flagship #4 (`CapDrive M1`) Embodied-AI Robotics Actuator Hardware Building Blocks:
//   - `@eda/capdrive-motor-bridge`: Dual H-Bridge Motor Driver (`DRV8833` / SOIC-8) + 10uF VBAT Bulk +
//     fail-safe 10k PWM/nSLEEP pull-downs (zero spin on boot!) + 0.2R shunt + Motor JST-PH Header
//   - `@eda/capdrive-canfd-encoder`: 5Mbps CAN-FD Transceiver (`TJA1051T/3` / SOIC-8) + 120R Termination +
//     PESD1CAN ESD + recessive 10k TX/RX pull-ups + `AS5600` 12-bit Magnetic Angle Encoder (`C190379`) w/ 4.7k I2C
// Modularized out of `src/dsl/circuit.cp` to enforce strict <= 1,500 lines/file hygiene.
// 100% Strict-RAII compliant (zero raw manual heap allocations).

import { CircuitError, ConstraintKind } from "./types.cp";
import { CircuitDesign } from "./circuit.cp";

/// `@eda/capdrive-motor-bridge`: Dual H-Bridge Brushless/DC/Stepper Motor Driver (DRV8833)
/// + 10uF VBAT Bulk Filter + 100nF Bypass + fail-safe 10k PWM/nSLEEP pull-downs + 0.2R current sense.
pub fn addCapDriveMotorBridgeBlock(d: *CircuitDesign, cx: f64, cy: f64): void!CircuitError {
    let b1: [16]u8 = undefined;
    let b2: [16]u8 = undefined;
    let b3: [16]u8 = undefined;
    let b4: [16]u8 = undefined;
    let b5: [16]u8 = undefined;
    let b6: [16]u8 = undefined;
    let b7: [16]u8 = undefined;
    let b8: [16]u8 = undefined;

    const u_drv = d.allocRef('U', &d.next_u_idx, &b1);
    const c_bulk = d.allocRef('C', &d.next_c_idx, &b2);
    const c_dec = d.allocRef('C', &d.next_c_idx, &b3);
    const r_slp = d.allocRef('R', &d.next_r_idx, &b4);
    const r_is = d.allocRef('R', &d.next_r_idx, &b5);
    const j_mot = d.allocRef('J', &d.next_j_idx, &b6);
    const r_pa = d.allocRef('R', &d.next_r_idx, &b7);
    const r_pb = d.allocRef('R', &d.next_r_idx, &b8);

    d.addComponent(u_drv, "Motor:DRV8833_SOIC8", "C50506", "DRV8833", "Package_SO:SOIC-8_3.9x4.9mm_P1.27mm", cx, cy, 0.0, 185, false)?;
    d.addComponent(c_bulk, "Passive:C_0603_10uF", "C19702", "10uF", "Capacitor_SMD:C_0603_1608Metric", cx - 6.5, cy - 3.5, 0.0, 3, true)?;
    d.addComponent(c_dec, "Passive:C_0402_100nF", "C1525", "100nF", "Capacitor_SMD:C_0402_1005Metric", cx + 6.5, cy - 3.5, 0.0, 1, true)?;
    d.addComponent(r_slp, "Passive:R_0402_10K", "C25744", "10k", "Resistor_SMD:R_0402_1005Metric", cx - 6.5, cy + 3.5, 0.0, 1, true)?;
    d.addComponent(r_is, "Passive:R_0603_0R2", "C23107", "0.2R", "Resistor_SMD:R_0603_1608Metric", cx + 6.5, cy + 3.5, 0.0, 2, true)?;
    d.addComponent(r_pa, "Passive:R_0402_10K", "C25744", "10k", "Resistor_SMD:R_0402_1005Metric", cx - 5.5, cy + 8.5, 0.0, 1, true)?;
    d.addComponent(r_pb, "Passive:R_0402_10K", "C25744", "10k", "Resistor_SMD:R_0402_1005Metric", cx + 5.5, cy + 8.5, 0.0, 1, true)?;
    d.addComponent(j_mot, "Connector:JST_PH_2P", "C295747", "MOTOR-AB", "Connector_JST:JST_PH_B2B-PH-K_1x02_P2.00mm_Vertical", cx, cy - 11.0, 0.0, 45, true)?;

    // Compact 8-pin H-Bridge interface: 1=VM(VBAT), 2=PWM_A, 3=PWM_B, 4=nSLEEP, 5=GND, 6=ISENSE, 7=OUT_A, 8=OUT_B
    d.connectPin("VBAT", u_drv, "1", "VM")?;
    d.connectPin("MOTOR_PWM_A", u_drv, "2", "IN1")?;
    d.connectPin("MOTOR_PWM_B", u_drv, "3", "IN2")?;
    d.connectPin("MOTOR_EN", u_drv, "4", "NSLEEP")?;
    d.connectPin("GND", u_drv, "5", "GND")?;
    d.connectPin("MOTOR_ISENSE", u_drv, "6", "ISENSE")?;
    d.connectPin("MOTOR_OUT_A", u_drv, "7", "OUT1")?;
    d.connectPin("MOTOR_OUT_B", u_drv, "8", "OUT2")?;

    // Fail-safe pull-downs prevent unintended motor jerk during MCU reset
    d.connectPin("VBAT", c_bulk, "1", "1")?;
    d.connectPin("GND", c_bulk, "2", "2")?;
    d.connectPin("3V3", c_dec, "1", "1")?;
    d.connectPin("GND", c_dec, "2", "2")?;
    d.connectPin("MOTOR_EN", r_slp, "1", "1")?;
    d.connectPin("GND", r_slp, "2", "2")?;
    d.connectPin("MOTOR_ISENSE", r_is, "1", "1")?;
    d.connectPin("GND", r_is, "2", "2")?;
    d.connectPin("MOTOR_PWM_A", r_pa, "1", "1")?;
    d.connectPin("GND", r_pa, "2", "2")?;
    d.connectPin("MOTOR_PWM_B", r_pb, "1", "1")?;
    d.connectPin("GND", r_pb, "2", "2")?;
    d.connectPin("MOTOR_OUT_A", j_mot, "1", "A")?;
    d.connectPin("MOTOR_OUT_B", j_mot, "2", "B")?;

    d.addConstraint(ConstraintKind.DecoupleClose, c_bulk, u_drv, 3.0)?;
}

/// `@eda/capdrive-canfd-encoder`: 5Mbps Industrial CAN-FD Transceiver (`TJA1051T/3`)
/// + 120-ohm Bus Termination + PESD1CAN ESD + recessive 10k TX/RX pull-ups + AS5600 12-bit I2C Magnetic Encoder.
pub fn addCapDriveCanFdEncoderBlock(d: *CircuitDesign, cx: f64, cy: f64): void!CircuitError {
    let b1: [16]u8 = undefined;
    let b2: [16]u8 = undefined;
    let b3: [16]u8 = undefined;
    let b4: [16]u8 = undefined;
    let b5: [16]u8 = undefined;
    let b6: [16]u8 = undefined;
    let b7: [16]u8 = undefined;
    let b8: [16]u8 = undefined;
    let b9: [16]u8 = undefined;
    let b10: [16]u8 = undefined;

    const u_can = d.allocRef('U', &d.next_u_idx, &b1);
    const d_esd = d.allocRef('D', &d.next_d_idx, &b2);
    const r_term = d.allocRef('R', &d.next_r_idx, &b3);
    const c_can = d.allocRef('C', &d.next_c_idx, &b4);
    const r_sda = d.allocRef('R', &d.next_r_idx, &b5);
    const r_scl = d.allocRef('R', &d.next_r_idx, &b6);
    const j_can = d.allocRef('J', &d.next_j_idx, &b7);
    const u_enc = d.allocRef('U', &d.next_u_idx, &b8);
    const r_tx = d.allocRef('R', &d.next_r_idx, &b9);
    const r_rx = d.allocRef('R', &d.next_r_idx, &b10);

    d.addComponent(u_can, "Interface:TJA1051T3_SOIC8", "C386827", "TJA1051T/3", "Package_SO:SOIC-8_3.9x4.9mm_P1.27mm", cx, cy - 2.0, 0.0, 145, false)?;
    d.addComponent(u_enc, "Sensor:AS5600_SOIC8", "C190379", "AS5600", "Package_SO:SOIC-8_3.9x4.9mm_P1.27mm", cx - 10.5, cy + 7.0, 0.0, 210, false)?;
    d.addComponent(d_esd, "Protection:PESD1CAN_ESD", "C135714", "PESD1CAN", "Package_TO_SOT_SMD:SOT-23", cx + 6.5, cy + 2.5, 0.0, 48, true)?;
    d.addComponent(r_term, "Passive:R_0402_120R", "C25079", "120R", "Resistor_SMD:R_0402_1005Metric", cx + 6.5, cy - 4.5, 0.0, 1, true)?;
    d.addComponent(c_can, "Passive:C_0402_100nF", "C1525", "100nF", "Capacitor_SMD:C_0402_1005Metric", cx - 6.5, cy - 4.5, 0.0, 1, true)?;
    d.addComponent(r_tx, "Passive:R_0402_10K", "C25744", "10k", "Resistor_SMD:R_0402_1005Metric", cx - 6.5, cy - 0.5, 0.0, 1, true)?;
    d.addComponent(r_rx, "Passive:R_0402_10K", "C25744", "10k", "Resistor_SMD:R_0402_1005Metric", cx - 6.5, cy + 2.5, 0.0, 1, true)?;
    d.addComponent(r_sda, "Passive:R_0402_4.7K", "C25900", "4.7k", "Resistor_SMD:R_0402_1005Metric", cx - 1.5, cy + 7.5, 0.0, 1, true)?;
    d.addComponent(r_scl, "Passive:R_0402_4.7K", "C25900", "4.7k", "Resistor_SMD:R_0402_1005Metric", cx + 4.5, cy + 7.5, 0.0, 1, true)?;
    d.addComponent(j_can, "Connector:JST_PH_2P", "C295747", "CANFD-HL", "Connector_JST:JST_PH_B2B-PH-K_1x02_P2.00mm_Vertical", cx, cy - 11.5, 0.0, 45, true)?;

    // TJA1051T/3 SOIC-8: 1=TXD, 2=GND, 3=VCC(5V), 4=RXD, 5=VIO(3V3), 6=CANL, 7=CANH, 8=S(GND)
    d.connectPin("CAN_TX", u_can, "1", "TXD")?;
    d.connectPin("GND", u_can, "2", "GND")?;
    d.connectPin("VBUS_5V", u_can, "3", "VCC")?;
    d.connectPin("CAN_RX", u_can, "4", "RXD")?;
    d.connectPin("3V3", u_can, "5", "VIO")?;
    d.connectPin("CAN_L", u_can, "6", "CANL")?;
    d.connectPin("CAN_H", u_can, "7", "CANH")?;
    d.connectPin("GND", u_can, "8", "S")?;

    // AS5600 12-bit Magnetic Angle Encoder SOIC-8: 1=VDD5V(3V3), 2=VDD3V3, 3=OUT(3V3), 4=GND, 5=PGO(GND), 6=SDA, 7=SCL, 8=DIR(GND)
    d.connectPin("3V3", u_enc, "1", "VDD5V")?;
    d.connectPin("3V3", u_enc, "2", "VDD3V3")?;
    d.connectPin("3V3", u_enc, "3", "OUT_PU")?;
    d.connectPin("GND", u_enc, "4", "GND")?;
    d.connectPin("GND", u_enc, "5", "PGO")?;
    d.connectPin("I2C_SDA", u_enc, "6", "SDA")?;
    d.connectPin("I2C_SCL", u_enc, "7", "SCL")?;
    d.connectPin("GND", u_enc, "8", "DIR")?;

    d.connectPin("3V3", c_can, "1", "1")?;
    d.connectPin("GND", c_can, "2", "2")?;
    d.connectPin("3V3", r_tx, "1", "1")?;
    d.connectPin("CAN_TX", r_tx, "2", "2")?;
    d.connectPin("3V3", r_rx, "1", "1")?;
    d.connectPin("CAN_RX", r_rx, "2", "2")?;
    d.connectPin("CAN_H", r_term, "1", "1")?;
    d.connectPin("CAN_L", r_term, "2", "2")?;
    d.connectPin("CAN_H", d_esd, "1", "K1")?;
    d.connectPin("CAN_L", d_esd, "2", "K2")?;
    d.connectPin("GND", d_esd, "3", "GND")?;
    d.connectPin("CAN_H", j_can, "1", "H")?;
    d.connectPin("CAN_L", j_can, "2", "L")?;

    // Dual 4.7k I2C pull-ups for AS5600 encoder
    d.connectPin("3V3", r_sda, "1", "1")?;
    d.connectPin("I2C_SDA", r_sda, "2", "2")?;
    d.connectPin("3V3", r_scl, "1", "1")?;
    d.connectPin("I2C_SCL", r_scl, "2", "2")?;

    d.addConstraint(ConstraintKind.DecoupleClose, c_can, u_can, 3.0)?;
}
