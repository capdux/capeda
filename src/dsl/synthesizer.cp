// src/dsl/synthesizer.cp
// Deterministic Natural-Language Prompt -> Code-as-Circuit (.ceda) Hardware Synthesizer.
// Translates Chinese/English product descriptions into verified, zero-hallucination `.ceda`
// designs composed strictly from `@eda/*` hardware blocks, self-validated via `blockRegistry.cp`
// (<1ms) and enriched with live BOM cost & passive thermal feasibility preview.
// 100% Strict-RAII compliant (zero raw manual heap allocations).

import std from "std";
import { OwnedBytes } from "cap:col";
import { validateBlockComposition } from "./blockRegistry.cp";
import { auditCedaBom } from "../mfg/bomAudit.cp";
import { analyzeCedaThermal } from "../kicad/thermalBudget.cp";

pub err SynthError {
    OutOfMemory,
    EmptyPrompt,
    ValidationFailed,
}

pub enum TargetPlatform {
    Esp32S3Iot,
    Esp32S3Voice,
    Esp32S31Puck,
    Rk3576Host,
    CapSenseP1,
    CapDriveM1,
}

pub struct SynthesizedDesign {
    pub platform: TargetPlatform,
    pub board_name: OwnedBytes,
    pub ceda_source: OwnedBytes,
    pub rationale: OwnedBytes,
    pub block_count: u32,
    pub layers: u8,
    pub unit_cost_qty100_cents: u32,
    pub est_case_temp_c: f64,
    pub preflight_pass: bool,

    ~init() {
        _.board_name.~init();
        _.ceda_source.~init();
        _.rationale.~init();
    }

    pub fn platformLabel(): []const u8 {
        switch (_.platform) {
            TargetPlatform.Esp32S3Iot => return "esp32-s3-iot",
            TargetPlatform.Esp32S3Voice => return "esp32-s3-voice",
            TargetPlatform.Esp32S31Puck => return "esp32-s31-puck",
            TargetPlatform.Rk3576Host => return "rk3576-mini-host",
            TargetPlatform.CapSenseP1 => return "capsense-p1-industrial",
            TargetPlatform.CapDriveM1 => return "capdrive-m1-robotics",
        }
    }

    pub fn toJson(alloc: std.mem.Allocator): OwnedBytes!SynthError {
        let out = OwnedBytes.init(alloc);
        const ok_s: []const u8 = if (_.preflight_pass) "true" else "false";
        out.appendFmt(
            "{{\"ok\":{s},\"platform\":\"{s}\",\"board\":\"{s}\",\"layers\":{d},\"blocks\":{d},\"est_qty100_cny\":{d:.2},\"est_case_temp_c\":{d:.1},\"rationale\":\"{s}\",\"ceda_source\":\"",
            .{
                ok_s,
                _.platformLabel(),
                _.board_name.asSlice(),
                _.layers,
                _.block_count,
                @as(f64, @floatFromInt(_.unit_cost_qty100_cents)) / 100.0,
                _.est_case_temp_c,
                _.rationale.asSlice(),
            },
        ) catch return SynthError.OutOfMemory;

        let i: usize = 0;
        const src = _.ceda_source.asSlice();
        while (i < src.len) : (i += 1) {
            const c = src[i];
            if (c == '"') {
                out.appendSlice("\\\"") catch return SynthError.OutOfMemory;
            } else if (c == '\\') {
                out.appendSlice("\\\\") catch return SynthError.OutOfMemory;
            } else if (c == '\n') {
                out.appendSlice("\\n") catch return SynthError.OutOfMemory;
            } else if (c == '\r') {
                // skip
            } else {
                out.appendByte(c) catch return SynthError.OutOfMemory;
            }
        }
        out.appendSlice("\"}") catch return SynthError.OutOfMemory;
        return out;
    }

    pub fn toMarkdown(alloc: std.mem.Allocator): OwnedBytes!SynthError {
        let out = OwnedBytes.init(alloc);
        const st: []const u8 = if (_.preflight_pass) "PASS (0 Architectural Errors)" else "FAIL";
        out.appendFmt(
            "# CapEDA Natural-Language Hardware Synthesis — `{s}`\n\n" ++
            "- **Selected Platform**: `{s}` (**{d} layers**, **{d} verified `@eda/*` blocks**)\n" ++
            "- **Pre-Flight Architecture Check**: **{s}**\n" ++
            "- **Estimated Qty100 PCBA Cost**: **¥{d:.2} / board** | **Est. Passive Case Temp**: **{d:.1} °C**\n" ++
            "- **Design Rationale**: {s}\n\n" ++
            "```ceda\n{s}```\n",
            .{
                _.board_name.asSlice(),
                _.platformLabel(),
                _.layers,
                _.block_count,
                st,
                @as(f64, @floatFromInt(_.unit_cost_qty100_cents)) / 100.0,
                _.est_case_temp_c,
                _.rationale.asSlice(),
                _.ceda_source.asSlice(),
            },
        ) catch return SynthError.OutOfMemory;
        return out;
    }
}

fn containsAsciiFold(hay: []const u8, needle: []const u8): bool {
    if (needle.len == 0) return true;
    if (needle.len > hay.len) return false;
    let i: usize = 0;
    const lim = hay.len - needle.len + 1;
    while (i < lim) : (i += 1) {
        let ok = true;
        let j: usize = 0;
        while (j < needle.len) : (j += 1) {
            const a = std.ascii.toLower(hay[i + j]);
            const b = std.ascii.toLower(needle[j]);
            if (a != b) {
                ok = false;
                break;
            }
        }
        if (ok) return true;
    }
    return false;
}

fn hasAny(hay: []const u8, k1: []const u8, k2: []const u8, k3: []const u8, k4: []const u8): bool {
    if (k1.len > 0 && containsAsciiFold(hay, k1)) return true;
    if (k2.len > 0 && containsAsciiFold(hay, k2)) return true;
    if (k3.len > 0 && containsAsciiFold(hay, k3)) return true;
    if (k4.len > 0 && containsAsciiFold(hay, k4)) return true;
    return false;
}

/// Synthesizes a verified, production-ready `.ceda` Code-as-Circuit design from natural language.
pub fn synthesizeCedaFromPrompt(alloc: std.mem.Allocator, prompt: []const u8): SynthesizedDesign!SynthError {
    const trimmed = std.mem.trim(u8, prompt, " \t\r\n");
    if (trimmed.len == 0) return SynthError.EmptyPrompt;

    const want_host = hasAny(trimmed, "rk3576", "linux", "hdmi", "nvme") ||
        hasAny(trimmed, "mini host", "mini-host", "主机", "迷你主机");
    const want_puck = hasAny(trimmed, "s31", "puck", "3-mic", "3麦") ||
        hasAny(trimmed, "360", "硬静音", "mute", "圆柱");
    const want_sense = hasAny(trimmed, "bme688", "rs485", "rs-485", "modbus") ||
        hasAny(trimmed, "mmwave", "radar", "雷达", "温湿度") ||
        hasAny(trimmed, "capsense", "工业节点", "环境传感", "存在感知");
    const want_drive = hasAny(trimmed, "motor", "drv8833", "canfd", "can-fd") ||
        hasAny(trimmed, "robotics", "actuator", "as5600", "capdrive") ||
        hasAny(trimmed, "电机", "机器人", "机械臂", "执行器");
    const want_audio = hasAny(trimmed, "voice", "audio", "mic", "speaker") ||
        hasAny(trimmed, "语音", "麦克风", "喇叭", "功放") ||
        hasAny(trimmed, "es8311", "inmp441", "max98357", "对话");

    let platform = TargetPlatform.Esp32S3Iot;
    if (want_host) {
        platform = TargetPlatform.Rk3576Host;
    } else if (want_puck) {
        platform = TargetPlatform.Esp32S31Puck;
    } else if (want_drive) {
        platform = TargetPlatform.CapDriveM1;
    } else if (want_sense) {
        platform = TargetPlatform.CapSenseP1;
    } else if (want_audio) {
        platform = TargetPlatform.Esp32S3Voice;
    }

    let bname = OwnedBytes.init(alloc);
    errdefer bname.~init();
    let ceda = OwnedBytes.init(alloc);
    errdefer ceda.~init();
    let rat = OwnedBytes.init(alloc);
    errdefer rat.~init();

    let layers: u8 = 4;
    let blocks: u32 = 2;

    switch (platform) {
        TargetPlatform.Rk3576Host => {
            bname.appendSlice("synth_rk3576_host") catch return SynthError.OutOfMemory;
            layers = 4;
            const want_io = hasAny(trimmed, "hdmi", "usb", "camera", "摄像头") || !hasAny(trimmed, "headless-only", "minimal", "", "");
            const want_wl = hasAny(trimmed, "wifi", "wi-fi", "nvme", "ssd") || hasAny(trimmed, "无线", "蓝牙", "bluetooth", "bt");
            ceda.appendSlice(
                "# Synthesized by CapEDA Natural-Language Hardware Synthesizer\n" ++
                "board \"synth_rk3576_host\" 76 76 4\n" ++
                "chamfer 8.0\n" ++
                "use @eda/rk3576-som-core at 36 38\n" ++
                "use @eda/caphost-pd-power at 14 50\n",
            ) catch return SynthError.OutOfMemory;
            blocks = 2;
            if (want_io) {
                ceda.appendSlice("use @eda/caphost-io-ports at 45 70\n") catch return SynthError.OutOfMemory;
                blocks += 1;
            }
            if (want_wl) {
                ceda.appendSlice("use @eda/caphost-wireless-nvme at 50 18\n") catch return SynthError.OutOfMemory;
                blocks += 1;
            }
            ceda.appendSlice(
                "gpio HOST_LED_DATA 30 STATUS_LED_DATA\n" ++
                "gpio HOST_PWR_BTN 34 PWR_KEY_N\n" ++
                "gpio HOST_USB_HUB_EN 26 USB_HUB_PWR_EN\n" ++
                "gpio HOST_USB_CAM_EN 27 USB_CAM_PWR_EN\n",
            ) catch return SynthError.OutOfMemory;
            rat.appendSlice("RK3576 4-layer 8mm-chamfered carrier + CH224K 12V PD + TPS565201 5V/5A Buck + verified I/O & wireless blocks") catch return SynthError.OutOfMemory;
        },
        TargetPlatform.Esp32S31Puck => {
            bname.appendSlice("synth_esp32_s31_puck") catch return SynthError.OutOfMemory;
            layers = 4;
            blocks = 3;
            ceda.appendSlice(
                "# Synthesized by CapEDA Natural-Language Hardware Synthesizer\n" ++
                "board \"synth_esp32_s31_puck\" 68.0 68.0 4\n" ++
                "shape circle\n" ++
                "use @eda/esp32-s31-core at 34.0 34.0\n" ++
                "use @eda/s31-audio-aec at 15.0 32.0\n" ++
                "use @eda/s31-power-mute at 53.0 32.0\n" ++
                "gpio PIN_I2S_MCLK 10 I2S_MCLK\n" ++
                "gpio PIN_I2S_SCLK 11 I2S_SCLK\n" ++
                "gpio PIN_I2S_LRCK 12 I2S_LRCK\n" ++
                "gpio PIN_I2S_DOUT 13 I2S_DOUT\n" ++
                "gpio PIN_I2S_DIN 14 I2S_DIN\n" ++
                "gpio PIN_MUTE_SW_DET 2 MUTE_SW_DET\n",
            ) catch return SynthError.OutOfMemory;
            rat.appendSlice("ESP32-S31 Wi-Fi 6 circular Ø68mm 4L voice puck mainboard + ES7210/ES8311 AEC audio + DPDT hardware mic mute") catch return SynthError.OutOfMemory;
        },
        TargetPlatform.CapSenseP1 => {
            bname.appendSlice("synth_capsense_p1") catch return SynthError.OutOfMemory;
            layers = 4;
            blocks = 4;
            ceda.appendSlice(
                "# Synthesized by CapEDA Natural-Language Hardware Synthesizer\n" ++
                "board \"synth_capsense_p1\" 68.0 54.0 4\n" ++
                "use @eda/esp32-s3-core at 34.0 14.0\n" ++
                "use @eda/typec-lipo-charger at 34.0 50.0\n" ++
                "use @eda/capsense-env-radar at 14.0 30.0\n" ++
                "use @eda/capsense-rs485-oled at 54.0 30.0\n" ++
                "gpio PIN_I2C_SDA 8 I2C_SDA\n" ++
                "gpio PIN_I2C_SCL 9 I2C_SCL\n" ++
                "gpio PIN_RADAR_PRESENCE 10 RADAR_PRESENCE\n" ++
                "gpio PIN_RS485_DE 11 RS485_DE\n",
            ) catch return SynthError.OutOfMemory;
            rat.appendSlice("CapSense P1 4L industrial node: ESP32-S3 Wi-Fi/BLE + BME688 VOC/Env + 24GHz mmWave radar + SP3485EN RS-485 w/ SM712 ESD") catch return SynthError.OutOfMemory;
        },
        TargetPlatform.CapDriveM1 => {
            bname.appendSlice("synth_capdrive_m1") catch return SynthError.OutOfMemory;
            layers = 4;
            blocks = 4;
            ceda.appendSlice(
                "# Synthesized by CapEDA Natural-Language Hardware Synthesizer\n" ++
                "board \"synth_capdrive_m1\" 68.0 54.0 4\n" ++
                "use @eda/esp32-s3-core at 34.0 14.0\n" ++
                "use @eda/typec-lipo-charger at 34.0 50.0\n" ++
                "use @eda/capdrive-motor-bridge at 14.0 30.0\n" ++
                "use @eda/capdrive-canfd-encoder at 54.0 30.0\n" ++
                "gpio PIN_MOTOR_PWM_A 4 MOTOR_PWM_A\n" ++
                "gpio PIN_MOTOR_PWM_B 5 MOTOR_PWM_B\n" ++
                "gpio PIN_MOTOR_EN 6 MOTOR_EN\n" ++
                "gpio PIN_CAN_TX 12 CAN_TX\n" ++
                "gpio PIN_CAN_RX 13 CAN_RX\n" ++
                "gpio PIN_I2C_SDA 8 I2C_SDA\n" ++
                "gpio PIN_I2C_SCL 9 I2C_SCL\n",
            ) catch return SynthError.OutOfMemory;
            rat.appendSlice("CapDrive M1 4L robotics actuator: ESP32-S3 + DRV8833 H-Bridge + TJA1051T/3 5Mbps CAN-FD w/ 120R/ESD + AS5600 12-bit angle encoder") catch return SynthError.OutOfMemory;
        },
        TargetPlatform.Esp32S3Voice => {
            bname.appendSlice("synth_esp32_s3_voice") catch return SynthError.OutOfMemory;
            layers = 4;
            ceda.appendSlice(
                "# Synthesized by CapEDA Natural-Language Hardware Synthesizer\n" ++
                "board \"synth_esp32_s3_voice\" 68.0 54.0 4\n" ++
                "use @eda/esp32-s3-core at 34.0 14.0\n" ++
                "use @eda/typec-lipo-charger at 34.0 50.0\n",
            ) catch return SynthError.OutOfMemory;
            blocks = 2;
            const want_codec = hasAny(trimmed, "es8311", "codec", "解码", "audio") || hasAny(trimmed, "语音", "对话", "voice", "");
            const want_mic = hasAny(trimmed, "mic", "inmp441", "麦克风", "收音") || hasAny(trimmed, "语音", "voice", "对话", "");
            const want_amp = hasAny(trimmed, "amp", "speaker", "max98357", "喇叭") || hasAny(trimmed, "功放", "播报", "voice", "语音");
            if (want_codec) {
                ceda.appendSlice("use @eda/es8311-audio at 16.0 30.0\n") catch return SynthError.OutOfMemory;
                blocks += 1;
            }
            if (want_mic) {
                ceda.appendSlice("use @eda/inmp441-mic at 12.0 18.0\n") catch return SynthError.OutOfMemory;
                blocks += 1;
            }
            if (want_amp) {
                ceda.appendSlice("use @eda/max98357-amp at 54.0 32.0\n") catch return SynthError.OutOfMemory;
                blocks += 1;
            }
            ceda.appendSlice(
                "gpio PIN_I2S_MCLK 2 I2S_MCLK\n" ++
                "gpio PIN_I2S_BCLK 17 I2S_BCLK\n" ++
                "gpio PIN_I2S_WS 45 I2S_WS\n" ++
                "gpio PIN_I2S_DOUT 15 I2S_DOUT\n" ++
                "gpio PIN_I2S_DIN 16 I2S_DIN\n" ++
                "gpio PIN_I2C_SDA 8 I2C_SDA\n" ++
                "gpio PIN_I2C_SCL 18 I2C_SCL\n",
            ) catch return SynthError.OutOfMemory;
            rat.appendSlice("ESP32-S3 4-layer compact voice board + USB-C LiPo charger + ES8311/INMP441/MAX98357 audio chain") catch return SynthError.OutOfMemory;
        },
        TargetPlatform.Esp32S3Iot => {
            bname.appendSlice("synth_esp32_s3_iot") catch return SynthError.OutOfMemory;
            layers = 4;
            blocks = 2;
            ceda.appendSlice(
                "# Synthesized by CapEDA Natural-Language Hardware Synthesizer\n" ++
                "board \"synth_esp32_s3_iot\" 68.0 54.0 4\n" ++
                "use @eda/esp32-s3-core at 34.0 14.0\n" ++
                "use @eda/typec-lipo-charger at 34.0 50.0\n" ++
                "gpio PIN_I2C_SDA 8 I2C_SDA\n" ++
                "gpio PIN_I2C_SCL 18 I2C_SCL\n" ++
                "gpio PIN_STATUS_LED 48 STATUS_LED\n",
            ) catch return SynthError.OutOfMemory;
            rat.appendSlice("Compact 4-layer ESP32-S3 IoT core + USB-C 5.1k CC + TP4056/ME6211 regulated 3.3V power block") catch return SynthError.OutOfMemory;
        },
    }

    // Mandatory self-validation through our <1ms architectural dependency resolver
    let chk = validateBlockComposition(alloc, ceda.asSlice()) catch return SynthError.ValidationFailed;
    defer chk.~init();
    if (!chk.all_pass) return SynthError.ValidationFailed;

    let bom = auditCedaBom(alloc, ceda.asSlice()) catch return SynthError.ValidationFailed;
    defer bom.~init();
    const cost100: u32 = bom.unit_total_qty100_cents;

    let th = analyzeCedaThermal(alloc, ceda.asSlice(), 25.0) catch return SynthError.ValidationFailed;
    defer th.~init();
    const case_t: f64 = th.est_case_temp_typ_c;

    return SynthesizedDesign{
        platform: platform,
        board_name: bname,
        ceda_source: ceda,
        rationale: rat,
        block_count: blocks,
        layers: layers,
        unit_cost_qty100_cents: cost100,
        est_case_temp_c: case_t,
        preflight_pass: chk.all_pass,
    };
}
