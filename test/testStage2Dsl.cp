// test/testStage2Dsl.cp
// Stage 2 Comprehensive Unit Tests:
// 1. Declarative .ceda DSL parsing & 5 verified @eda/* hardware blocks expansion
// 2. Anti-hallucination PartStore cross-check, GPIO conflict rejection, USB-C 5.1k CC check
// 3. Deterministic compilation to .kicad_sch, .net, .kicad_pcb (re-parsed via SexpDoc!)
// 4. Synchronized firmware board_pins.h + JLCPCB BOM/CPL CSV generation
// All tests run under DebugAllocator (0 bytes leaked).

import std from "std";
import { test, expect_eq } from "cap:test";
import { SexpDoc, INVALID_NODE } from "../src/kicad/sexp.cp";
import { PartStore } from "../src/kicad/partStore.cp";
import {
    CircuitDesign,
    CircuitError,
    parseCircuitDsl,
} from "../src/dsl/circuit.cp";
import {
    compileSchematic,
    compileNetlist,
    compileInitialPcb,
    compileBoardPinsHeader,
    compileJlcpcbBomCsv,
    compileJlcpcbCplCsv,
} from "../src/dsl/compiler.cp";

fn contains(hay: []const u8, needle: []const u8): bool {
    if (needle.len == 0) return true;
    if (needle.len > hay.len) return false;
    let i: usize = 0;
    const lim = hay.len - needle.len + 1;
    while (i < lim) : (i += 1) {
        if (std.mem.eql(u8, hay[i .. i + needle.len], needle)) return true;
    }
    return false;
}

const VOICE_BOX_DSL: []const u8 =
    "# CapEDA Benchmark #1: ESP32-S3 AI Voice Box\n" ++
    "board \"esp32-s3-voice-box\" 68 54 4\n" ++
    "use @eda/esp32-s3-core at 34 14\n" ++
    "use @eda/typec-lipo-charger at 34 50\n" ++
    "use @eda/es8311-audio at 16 30\n" ++
    "use @eda/inmp441-mic at 12 18\n" ++
    "use @eda/max98357-amp at 54 32\n" ++
    "gpio PIN_I2S_MCLK 2 I2S_MCLK\n" ++
    "gpio PIN_I2S_BCLK 17 I2S_BCLK\n" ++
    "gpio PIN_I2S_WS 45 I2S_WS\n" ++
    "gpio PIN_I2S_DOUT 15 I2S_DOUT\n" ++
    "gpio PIN_I2S_DIN 16 I2S_DIN\n" ++
    "gpio PIN_I2C_SDA 8 I2C_SDA\n" ++
    "gpio PIN_I2C_SCL 18 I2C_SCL\n" ++
    "gpio PIN_BTN_WAKE 0 BTN_WAKE\n";

fn testVoiceBoxDslAndVerify(alloc: std.mem.Allocator): void! {
    let store = PartStore.openMemory(alloc, "temp/stage2-cache")?;
    defer store.~init();
    store.seedVerifiedCoreParts()?;

    let design = parseCircuitDsl(alloc, VOICE_BOX_DSL)?;
    defer design.~init();

    // Verify against real PartStore (anti-hallucination!)
    const report = design.verify(&store)?;
    expect_eq(report.component_count, 19);
    expect_eq(report.gpio_count, 8);
    expect_eq(report.has_usb_c, true);
    expect_eq(report.usb_cc_resistor_count, 2);
    expect_eq(report.has_antenna_keepout, true);
    expect_eq(report.total_bom_cents > 3000, true);

    // Compile all 6 manufacturing & firmware artifacts
    let sch = compileSchematic(alloc, &design)?;
    defer sch.~init();
    let net = compileNetlist(alloc, &design)?;
    defer net.~init();
    let pcb = compileInitialPcb(alloc, &design)?;
    defer pcb.~init();
    let hdr = compileBoardPinsHeader(alloc, &design)?;
    defer hdr.~init();
    let bom = compileJlcpcbBomCsv(alloc, &design)?;
    defer bom.~init();
    let cpl = compileJlcpcbCplCsv(alloc, &design)?;
    defer cpl.~init();

    // Re-parse generated KiCad S-Expressions to guarantee 100% syntactic validity
    let sch_doc = SexpDoc.parse(alloc, sch.asSlice())?;
    defer sch_doc.~init();
    expect_eq(std.mem.eql(u8, sch_doc.nodeTag(sch_doc.root), "kicad_sch"), true);
    expect_eq(sch_doc.findChild(sch_doc.root, "title_block") != INVALID_NODE, true);

    let net_doc = SexpDoc.parse(alloc, net.asSlice())?;
    defer net_doc.~init();
    expect_eq(std.mem.eql(u8, net_doc.nodeTag(net_doc.root), "export"), true);
    expect_eq(net_doc.findChild(net_doc.root, "nets") != INVALID_NODE, true);

    let pcb_doc = SexpDoc.parse(alloc, pcb.asSlice())?;
    defer pcb_doc.~init();
    expect_eq(std.mem.eql(u8, pcb_doc.nodeTag(pcb_doc.root), "kicad_pcb"), true);
    expect_eq(contains(pcb.asSlice(), "In1.Cu"), true);
    expect_eq(contains(pcb.asSlice(), "Edge.Cuts"), true);
    expect_eq(contains(pcb.asSlice(), "MountingHole_3.2mm_M3"), true);
    expect_eq(contains(pcb.asSlice(), "keepout"), true);

    // Verify synchronized firmware header
    expect_eq(contains(hdr.asSlice(), "#pragma once"), true);
    expect_eq(contains(hdr.asSlice(), "#define PIN_I2S_BCLK (17)"), true);
    expect_eq(contains(hdr.asSlice(), "#define PIN_I2C_SDA (8)"), true);
    expect_eq(contains(hdr.asSlice(), "#define CAPEDA_GPIO_COUNT (8)"), true);

    // Verify JLCPCB BOM & CPL CSV
    expect_eq(contains(bom.asSlice(), "LCSC Part #"), true);
    expect_eq(contains(bom.asSlice(), "C2913202"), true);
    expect_eq(contains(bom.asSlice(), "C25905"), true);
    expect_eq(contains(cpl.asSlice(), "Designator,Mid X,Mid Y,Layer,Rotation"), true);
    expect_eq(contains(cpl.asSlice(), "34.00mm,14.00mm,Top,0"), true);
}

fn expectGpioConflict(alloc: std.mem.Allocator): bool {
    const bad_dsl =
        "board \"conflict\" 40 40 2\n" ++
        "use @eda/esp32-s3-core at 20 12\n" ++
        "gpio PIN_A 17 NET_A\n" ++
        "gpio PIN_B 17 NET_B\n";
    let d = parseCircuitDsl(alloc, bad_dsl) catch (e) {
        return e == CircuitError.DuplicateGpio;
    };
    d.~init();
    return false;
}

fn expectMissingUsbCc(alloc: std.mem.Allocator): bool {
    let d = CircuitDesign.init(alloc, "bad-usbc", 40.0, 40.0, 2) catch return false;
    defer d.~init();
    d.addComponent("J1", "Connector:USB_C_Receptacle_USB2.0_16P", "C2765186", "USB-C", "Connector_USB:USB_C", 20.0, 38.0, 0.0, 110, true) catch return false;
    const _rep = d.verify(null) catch (e) {
        return e == CircuitError.MissingUsbCcResistor;
    };
    * = _rep;
    return false;
}

fn expectInvalidPassive(alloc: std.mem.Allocator): bool {
    let d = CircuitDesign.init(alloc, "bad-r", 40.0, 40.0, 2) catch return false;
    defer d.~init();
    d.addComponent("R1", "Passive:R_0402_10K", "C25744", "-10k", "Resistor_SMD:R_0402", 10.0, 10.0, 0.0, 1, true) catch (e) {
        return e == CircuitError.InvalidPassiveValue;
    };
    return false;
}

fn main() {
    test("1. ESP32-S3 Voice Box DSL -> 5 @eda/* blocks -> .kicad_sch/.net/.kicad_pcb/board_pins.h/BOM/CPL (0 leaks)", () => {
        let gpa = std.heap.DebugAllocator(.{}){};
        const alloc = gpa.allocator();
        testVoiceBoxDslAndVerify(alloc) catch @panic("testVoiceBoxDslAndVerify failed");
        expect_eq(gpa.deinit() == .ok, true);
    });

    test("2. Guardrails: GPIO conflict, missing USB-C 5.1k CC resistors & negative passive rejection (0 leaks)", () => {
        let gpa = std.heap.DebugAllocator(.{}){};
        const alloc = gpa.allocator();
        expect_eq(expectGpioConflict(alloc), true);
        expect_eq(expectMissingUsbCc(alloc), true);
        expect_eq(expectInvalidPassive(alloc), true);
        expect_eq(gpa.deinit() == .ok, true);
    });
}
