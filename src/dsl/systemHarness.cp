// src/dsl/systemHarness.cp
// Multi-Board System Harness & Pin-to-Pin FPC/B2B Interconnect Auditor (`capeda harness`).
// Audits two mating `.ceda` boards (e.g. Voice Puck S31 Mainboard <-> Top 3-Mic Circular Board)
// before PCB fabrication to eliminate the #1 multi-board hardware disaster (reversed FPC,
// mismatched pinouts, XY mechanical misalignment, or insufficient GND return shielding):
//   1. Discovers mating `Connector:FPC_*` / `Connector:B2B_*` connectors across Board A & Board B
//   2. Verifies exact XY coordinate concentricity (<= 0.50 mm offset for vertical FPC alignment)
//   3. Audits pin-by-pin electrical net equality across every pin (Pin 1..N)
//   4. Audits GND shielding ratio (>= 25% return pins to prevent I2S/analog crosstalk)
//   5. Simulates 180-deg reversed-cable insertion to warn if power/GND short would occur
// 100% Strict-RAII compliant (zero raw manual heap allocations).

import std from "std";
import { OwnedBytes, ManagedVec } from "cap:col";
import { CircuitDesign, parseCircuitDsl } from "./circuit.cp";

pub err HarnessError {
    OutOfMemory,
    DslParseError,
}

pub struct HarnessPinCheck {
    pub pin_num: u32,
    pub net_a_off: u32,
    pub net_a_len: u32,
    pub net_b_off: u32,
    pub net_b_len: u32,
    pub ok: bool,
    pub is_gnd: bool,
}

pub struct SystemHarnessReport {
    pub board_a: OwnedBytes,
    pub board_b: OwnedBytes,
    pub conn_a_ref: OwnedBytes,
    pub conn_b_ref: OwnedBytes,
    pub conn_lcsc: OwnedBytes,
    pub has_mating_connector: bool,
    pub xy_offset_mm: f64,
    pub xy_aligned: bool,
    pub total_pins: u32,
    pub matched_pins: u32,
    pub mismatched_pins: u32,
    pub gnd_pins: u32,
    pub gnd_shield_pct: u32,
    pub shield_ok: bool,
    pub reverse_plug_short_risk: bool,
    pub all_pass: bool,
    pub pins: ManagedVec<HarnessPinCheck>,
    pub pool: OwnedBytes,

    ~init() {
        _.board_a.~init();
        _.board_b.~init();
        _.conn_a_ref.~init();
        _.conn_b_ref.~init();
        _.conn_lcsc.~init();
        _.pins.~init();
        _.pool.~init();
    }

    pub fn netAAt(idx: usize): []const u8 {
        if (p := _.pins.get(idx)) return _.pool.asSlice()[p.net_a_off .. p.net_a_off + p.net_a_len];
        return "";
    }

    pub fn netBAt(idx: usize): []const u8 {
        if (p := _.pins.get(idx)) return _.pool.asSlice()[p.net_b_off .. p.net_b_off + p.net_b_len];
        return "";
    }

    pub fn toJson(alloc: std.mem.Allocator): OwnedBytes!HarnessError {
        let out = OwnedBytes.init(alloc);
        const pass_s: []const u8 = if (_.all_pass) "true" else "false";
        const mate_s: []const u8 = if (_.has_mating_connector) "true" else "false";
        const xy_s: []const u8 = if (_.xy_aligned) "true" else "false";
        const sh_s: []const u8 = if (_.shield_ok) "true" else "false";
        const rev_s: []const u8 = if (_.reverse_plug_short_risk) "true" else "false";
        out.appendFmt(
            "{{\"board_a\":\"{s}\",\"board_b\":\"{s}\",\"all_pass\":{s},\"has_mating_connector\":{s}," ++
            "\"conn_a\":\"{s}\",\"conn_b\":\"{s}\",\"lcsc\":\"{s}\",\"xy_offset_mm\":{d:.2},\"xy_aligned\":{s}," ++
            "\"total_pins\":{d},\"matched_pins\":{d},\"mismatched_pins\":{d}," ++
            "\"gnd_pins\":{d},\"gnd_shield_pct\":{d},\"shield_ok\":{s},\"reverse_plug_short_risk\":{s}}}",
            .{
                _.board_a.asSlice(),
                _.board_b.asSlice(),
                pass_s,
                mate_s,
                _.conn_a_ref.asSlice(),
                _.conn_b_ref.asSlice(),
                _.conn_lcsc.asSlice(),
                _.xy_offset_mm,
                xy_s,
                _.total_pins,
                _.matched_pins,
                _.mismatched_pins,
                _.gnd_pins,
                _.gnd_shield_pct,
                sh_s,
                rev_s,
            },
        ) catch return HarnessError.OutOfMemory;
        return out;
    }

    pub fn toMarkdown(alloc: std.mem.Allocator): OwnedBytes!HarnessError {
        let out = OwnedBytes.init(alloc);
        const verdict: []const u8 = if (_.all_pass) "HARNESS_VERIFIED (100% Pin-to-Pin & Mechanical XY Match)" else "HARNESS_FAILED (Mismatched Interconnect / Missing Mating Connector)";
        out.appendFmt(
            "# Multi-Board System Harness & FPC Interconnect Audit — `{s}` ↔ `{s}`\n\n" ++
            "- **Verdict**: **`{s}`**\n" ++
            "- **Mating Connector Pair**: `{s}` ↔ `{s}` (LCSC `{s}`) | **XY Concentricity Offset**: **`{d:.2} mm`** ({s})\n" ++
            "- **Pin-to-Pin Continuity**: **{d} / {d} Matched** ({d} Mismatched)\n" ++
            "- **GND Shielding Ratio**: **{d} / {d} Pins ({d}%)** ({s})\n" ++
            "- **Reverse-Insertion Guard**: {s}\n\n" ++
            "| Pin | Board A Net (`{s}`) | Board B Net (`{s}`) | Status |\n" ++
            "|---:|---|---|---|\n",
            .{
                _.board_a.asSlice(),
                _.board_b.asSlice(),
                verdict,
                _.conn_a_ref.asSlice(),
                _.conn_b_ref.asSlice(),
                _.conn_lcsc.asSlice(),
                _.xy_offset_mm,
                if (_.xy_aligned) "PASS <=0.50mm" else "FAIL MISALIGNED",
                _.matched_pins,
                _.total_pins,
                _.mismatched_pins,
                _.gnd_pins,
                _.total_pins,
                _.gnd_shield_pct,
                if (_.shield_ok) "PASS >=25%" else "WARN LOW SHIELD",
                if (_.reverse_plug_short_risk) "Type-A Same-Side FPC + Pin-1 Silkscreen Triangle MANDATORY" else "Symmetric safe",
                _.board_a.asSlice(),
                _.board_b.asSlice(),
            },
        ) catch return HarnessError.OutOfMemory;

        let i: usize = 0;
        while (i < _.pins.length()) : (i += 1) {
            const p = _.pins.get(i) ?? continue;
            out.appendFmt(
                "| `{d}` | `{s}` | `{s}` | **{s}** |\n",
                .{ p.pin_num, _.netAAt(i), _.netBAt(i), if (p.ok) "MATCH" else "MISMATCH" },
            ) catch return HarnessError.OutOfMemory;
        }
        return out;
    }
}

fn isInterboardConn(part_id: []const u8): bool {
    return std.mem.indexOf(u8, part_id, "Connector:FPC") != null ||
        std.mem.indexOf(u8, part_id, "Connector:B2B") != null;
}

fn findConnIdx(design: &CircuitDesign): usize? {
    let i: usize = 0;
    while (i < design.components.length()) : (i += 1) {
        if (isInterboardConn(design.compPartIdAt(i))) return i;
    }
    return null;
}

fn findPinNet(design: &CircuitDesign, comp_ref: []const u8, pin_str: []const u8): []const u8 {
    let i: usize = 0;
    while (i < design.connections.length()) : (i += 1) {
        if (std.mem.eql(u8, design.connRefAt(i), comp_ref) &&
            std.mem.eql(u8, design.connPinAt(i), pin_str)) {
            return design.connNetAt(i);
        }
    }
    return "";
}

fn isGndNet(n: []const u8): bool {
    return std.mem.eql(u8, n, "GND") || std.mem.eql(u8, n, "AGND") || std.mem.eql(u8, n, "DGND");
}

fn isPowerNet(n: []const u8): bool {
    return std.mem.indexOf(u8, n, "VDD") != null ||
        std.mem.indexOf(u8, n, "VSYS") != null ||
        std.mem.indexOf(u8, n, "VBUS") != null ||
        std.mem.indexOf(u8, n, "5V") != null ||
        std.mem.indexOf(u8, n, "3V3") != null;
}

pub fn auditCedaSystemHarness(alloc: std.mem.Allocator, dsl_a: []const u8, dsl_b: []const u8): SystemHarnessReport!HarnessError {
    let da = parseCircuitDsl(alloc, dsl_a) catch return HarnessError.DslParseError;
    defer da.~init();
    let db = parseCircuitDsl(alloc, dsl_b) catch return HarnessError.DslParseError;
    defer db.~init();

    let ba = OwnedBytes.init(alloc);
    ba.appendSlice(da.name.asSlice()) catch return HarnessError.OutOfMemory;
    let bb = OwnedBytes.init(alloc);
    bb.appendSlice(db.name.asSlice()) catch { ba.~init(); return HarnessError.OutOfMemory; };
    let ca_ref = OwnedBytes.init(alloc);
    let cb_ref = OwnedBytes.init(alloc);
    let clcsc = OwnedBytes.init(alloc);
    let pins = ManagedVec<HarnessPinCheck>.init(alloc);
    let pool = OwnedBytes.init(alloc);

    const ia_opt = findConnIdx(&da);
    const ib_opt = findConnIdx(&db);
    if (ia_opt == null || ib_opt == null) {
        return SystemHarnessReport{
            board_a: ba,
            board_b: bb,
            conn_a_ref: ca_ref,
            conn_b_ref: cb_ref,
            conn_lcsc: clcsc,
            has_mating_connector: false,
            xy_offset_mm: 999.0,
            xy_aligned: false,
            total_pins: 0,
            matched_pins: 0,
            mismatched_pins: 0,
            gnd_pins: 0,
            gnd_shield_pct: 0,
            shield_ok: false,
            reverse_plug_short_risk: false,
            all_pass: false,
            pins: pins,
            pool: pool,
        };
    }

    const ia = ia_opt ?? 0;
    const ib = ib_opt ?? 0;
    const comp_a = da.components.get(ia) ?? return HarnessError.DslParseError;
    const comp_b = db.components.get(ib) ?? return HarnessError.DslParseError;
    const ref_a = da.compRefAt(ia);
    const ref_b = db.compRefAt(ib);
    const lcsc_a = da.compLcscAt(ia);

    ca_ref.appendSlice(ref_a) catch return HarnessError.OutOfMemory;
    cb_ref.appendSlice(ref_b) catch return HarnessError.OutOfMemory;
    clcsc.appendSlice(lcsc_a) catch return HarnessError.OutOfMemory;

    const dx = comp_a.x_mm - comp_b.x_mm;
    const dy = comp_a.y_mm - comp_b.y_mm;
    const xy_off = @sqrt(dx * dx + dy * dy);
    const xy_ok = xy_off <= 0.50;

    let max_pin: u32 = 0;
    let ci: usize = 0;
    while (ci < da.connections.length()) : (ci += 1) {
        if (std.mem.eql(u8, da.connRefAt(ci), ref_a)) {
            const pnum = std.fmt.parseInt(u32, da.connPinAt(ci), 10) catch 0;
            if (pnum > max_pin) max_pin = pnum;
        }
    }
    ci = 0;
    while (ci < db.connections.length()) : (ci += 1) {
        if (std.mem.eql(u8, db.connRefAt(ci), ref_b)) {
            const pnum = std.fmt.parseInt(u32, db.connPinAt(ci), 10) catch 0;
            if (pnum > max_pin) max_pin = pnum;
        }
    }

    let matched: u32 = 0;
    let mismatched: u32 = 0;
    let gnd_cnt: u32 = 0;
    let p: u32 = 1;
    let pbuf: [16]u8 = undefined;
    while (p <= max_pin) : (p += 1) {
        const ps = std.fmt.bufPrint(&pbuf, "{d}", .{p}) catch "";
        const na = findPinNet(&da, ref_a, ps);
        const nb = findPinNet(&db, ref_b, ps);
        const ok = na.len > 0 && std.mem.eql(u8, na, nb);
        const gnd = ok && isGndNet(na);
        if (ok) matched += 1 else mismatched += 1;
        if (gnd) gnd_cnt += 1;

        const oa: u32 = @intCast(pool.length());
        pool.appendSlice(if (na.len > 0) na else "(NC)") catch return HarnessError.OutOfMemory;
        const la: u32 = @intCast(pool.length() - oa);
        const ob: u32 = @intCast(pool.length());
        pool.appendSlice(if (nb.len > 0) nb else "(NC)") catch return HarnessError.OutOfMemory;
        const lb: u32 = @intCast(pool.length() - ob);

        pins.push(HarnessPinCheck{
            pin_num: p,
            net_a_off: oa,
            net_a_len: la,
            net_b_off: ob,
            net_b_len: lb,
            ok: ok,
            is_gnd: gnd,
        }) catch return HarnessError.OutOfMemory;
    }

    // Reverse-insertion check: would Pin k mated with Pin (N+1-k) short Power to GND?
    let rev_risk = false;
    let k: usize = 0;
    while (k < pins.length()) : (k += 1) {
        const opp = pins.length() - 1 - k;
        const pa = pins.get(k) ?? continue;
        const pb = pins.get(opp) ?? continue;
        const na = pool.asSlice()[pa.net_a_off .. pa.net_a_off + pa.net_a_len];
        const nb = pool.asSlice()[pb.net_b_off .. pb.net_b_off + pb.net_b_len];
        if ((isPowerNet(na) && isGndNet(nb)) || (isGndNet(na) && isPowerNet(nb))) {
            rev_risk = true;
        }
    }

    const sh_pct: u32 = if (max_pin > 0) (gnd_cnt * 100) / max_pin else 0;
    const sh_ok = sh_pct >= 25;
    const all_ok = max_pin > 0 && mismatched == 0 && xy_ok && sh_ok;

    return SystemHarnessReport{
        board_a: ba,
        board_b: bb,
        conn_a_ref: ca_ref,
        conn_b_ref: cb_ref,
        conn_lcsc: clcsc,
        has_mating_connector: true,
        xy_offset_mm: xy_off,
        xy_aligned: xy_ok,
        total_pins: max_pin,
        matched_pins: matched,
        mismatched_pins: mismatched,
        gnd_pins: gnd_cnt,
        gnd_shield_pct: sh_pct,
        shield_ok: sh_ok,
        reverse_plug_short_risk: rev_risk,
        all_pass: all_ok,
        pins: pins,
        pool: pool,
    };
}
