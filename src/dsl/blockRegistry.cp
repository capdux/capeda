// src/dsl/blockRegistry.cp
// Declarative `@eda/*` Hardware Block Registry & AI Architectural Dependency Resolver.
// Pre-flight validates `.ceda` DSL compositions in <1ms before schematic/PCB compilation:
//   1. Unknown / hallucinated `@eda/*` block detection
//   2. Minimum PCB layer stackup check (4L solid GND plane for RK3576 / ESP32-S31 / PCIe / HDMI)
//   3. Power domain supply contract (5V / 3.3V source present for all consumers)
//   4. Required host MCU contract (prevents orphan peripherals)
//   5. Dual-host bus contention guard (prevents conflicting I2S/I2C/USB masters)
//   6. Cross-family compatibility guard (esp32-s3 / esp32-s31 / rk3576)
// 100% Strict-RAII compliant (zero raw manual heap allocations).

import std from "std";
import { OwnedBytes, ManagedVec } from "cap:col";

pub err BlockRegistryError {
    OutOfMemory,
}

pub enum BlockRole {
    HostMcu,
    PowerSupply,
    Peripheral,
    DaughterBoard,
}

pub struct BlockMeta {
    pub name: []const u8,
    pub family: []const u8,
    pub role: BlockRole,
    pub min_layers: u8,
    pub provides_5v: bool,
    pub provides_3v3: bool,
    pub requires_5v: bool,
    pub requires_3v3: bool,
    pub requires_host: []const u8,
    pub recommended_power: []const u8,
}

pub const BLOCK_CATALOG: [17]BlockMeta = .{
    .{
        name: "@eda/esp32-s3-core", family: "esp32-s3", role: BlockRole.HostMcu, min_layers: 2,
        provides_5v: false, provides_3v3: false, requires_5v: false, requires_3v3: true,
        requires_host: "", recommended_power: "@eda/typec-lipo-charger",
    },
    .{
        name: "@eda/typec-lipo-charger", family: "shared", role: BlockRole.PowerSupply, min_layers: 2,
        provides_5v: true, provides_3v3: true, requires_5v: false, requires_3v3: false,
        requires_host: "", recommended_power: "",
    },
    .{
        name: "@eda/es8311-audio", family: "esp32-s3", role: BlockRole.Peripheral, min_layers: 2,
        provides_5v: false, provides_3v3: false, requires_5v: false, requires_3v3: true,
        requires_host: "@eda/esp32-s3-core", recommended_power: "@eda/typec-lipo-charger",
    },
    .{
        name: "@eda/inmp441-mic", family: "esp32-s3", role: BlockRole.Peripheral, min_layers: 2,
        provides_5v: false, provides_3v3: false, requires_5v: false, requires_3v3: true,
        requires_host: "@eda/esp32-s3-core", recommended_power: "@eda/typec-lipo-charger",
    },
    .{
        name: "@eda/max98357-amp", family: "esp32-s3", role: BlockRole.Peripheral, min_layers: 2,
        provides_5v: false, provides_3v3: false, requires_5v: true, requires_3v3: false,
        requires_host: "@eda/esp32-s3-core", recommended_power: "@eda/typec-lipo-charger",
    },
    .{
        name: "@eda/esp32-s31-core", family: "esp32-s31", role: BlockRole.HostMcu, min_layers: 4,
        provides_5v: true, provides_3v3: true, requires_5v: false, requires_3v3: false,
        requires_host: "", recommended_power: "",
    },
    .{
        name: "@eda/s31-audio-aec", family: "esp32-s31", role: BlockRole.Peripheral, min_layers: 4,
        provides_5v: false, provides_3v3: false, requires_5v: true, requires_3v3: true,
        requires_host: "@eda/esp32-s31-core", recommended_power: "@eda/esp32-s31-core",
    },
    .{
        name: "@eda/s31-power-mute", family: "esp32-s31", role: BlockRole.Peripheral, min_layers: 4,
        provides_5v: true, provides_3v3: false, requires_5v: false, requires_3v3: true,
        requires_host: "@eda/esp32-s31-core", recommended_power: "@eda/esp32-s31-core",
    },
    .{
        name: "@eda/s31-mic-ring-3ch", family: "esp32-s31-daughter", role: BlockRole.DaughterBoard, min_layers: 4,
        provides_5v: false, provides_3v3: false, requires_5v: false, requires_3v3: false,
        requires_host: "", recommended_power: "",
    },
    .{
        name: "@eda/rk3576-som-core", family: "rk3576", role: BlockRole.HostMcu, min_layers: 4,
        provides_5v: false, provides_3v3: false, requires_5v: true, requires_3v3: true,
        requires_host: "", recommended_power: "@eda/caphost-pd-power",
    },
    .{
        name: "@eda/caphost-pd-power", family: "rk3576", role: BlockRole.PowerSupply, min_layers: 4,
        provides_5v: true, provides_3v3: true, requires_5v: false, requires_3v3: false,
        requires_host: "", recommended_power: "",
    },
    .{
        name: "@eda/caphost-io-ports", family: "rk3576", role: BlockRole.Peripheral, min_layers: 4,
        provides_5v: true, provides_3v3: false, requires_5v: true, requires_3v3: true,
        requires_host: "@eda/rk3576-som-core", recommended_power: "@eda/caphost-pd-power",
    },
    .{
        name: "@eda/caphost-wireless-nvme", family: "rk3576", role: BlockRole.Peripheral, min_layers: 4,
        provides_5v: false, provides_3v3: false, requires_5v: true, requires_3v3: true,
        requires_host: "@eda/rk3576-som-core", recommended_power: "@eda/caphost-pd-power",
    },
    .{
        name: "@eda/capsense-env-radar", family: "esp32-s3", role: BlockRole.Peripheral, min_layers: 2,
        provides_5v: false, provides_3v3: false, requires_5v: false, requires_3v3: true,
        requires_host: "@eda/esp32-s3-core", recommended_power: "@eda/typec-lipo-charger",
    },
    .{
        name: "@eda/capsense-rs485-oled", family: "esp32-s3", role: BlockRole.Peripheral, min_layers: 2,
        provides_5v: false, provides_3v3: false, requires_5v: false, requires_3v3: true,
        requires_host: "@eda/esp32-s3-core", recommended_power: "@eda/typec-lipo-charger",
    },
    .{
        name: "@eda/capdrive-motor-bridge", family: "esp32-s3", role: BlockRole.Peripheral, min_layers: 2,
        provides_5v: false, provides_3v3: false, requires_5v: true, requires_3v3: true,
        requires_host: "@eda/esp32-s3-core", recommended_power: "@eda/typec-lipo-charger",
    },
    .{
        name: "@eda/capdrive-canfd-encoder", family: "esp32-s3", role: BlockRole.Peripheral, min_layers: 2,
        provides_5v: false, provides_3v3: false, requires_5v: true, requires_3v3: true,
        requires_host: "@eda/esp32-s3-core", recommended_power: "@eda/typec-lipo-charger",
    },
};

pub fn lookupBlockMeta(name: []const u8): BlockMeta? {
    let i: usize = 0;
    while (i < BLOCK_CATALOG.len) : (i += 1) {
        if (std.mem.eql(u8, BLOCK_CATALOG[i].name, name)) return BLOCK_CATALOG[i];
    }
    return null;
}

pub struct BlockDiagnostic {
    pub code: []const u8,
    pub severity: []const u8,
    pub msg_off: usize,
    pub msg_len: usize,
    pub fix_off: usize,
    pub fix_len: usize,
}

pub struct BlockCheckReport {
    pub board_name: OwnedBytes,
    pub layers: u8,
    pub block_count: u32,
    pub error_count: u32,
    pub warning_count: u32,
    pub all_pass: bool,
    pub diags: ManagedVec<BlockDiagnostic>,
    pub pool: OwnedBytes,

    ~init() {
        _.board_name.~init();
        _.diags.~init();
        _.pool.~init();
    }

    pub fn pushDiag(*_, code: []const u8, severity: []const u8, msg: []const u8, fix: []const u8): void!BlockRegistryError {
        const m_off = _.pool.length();
        _.pool.appendSlice(msg) catch return BlockRegistryError.OutOfMemory;
        const f_off = _.pool.length();
        _.pool.appendSlice(fix) catch return BlockRegistryError.OutOfMemory;
        _.diags.push(BlockDiagnostic{
            code: code,
            severity: severity,
            msg_off: m_off,
            msg_len: msg.len,
            fix_off: f_off,
            fix_len: fix.len,
        }) catch return BlockRegistryError.OutOfMemory;
        if (std.mem.eql(u8, severity, "ERROR")) {
            _.error_count += 1;
            _.all_pass = false;
        } else {
            _.warning_count += 1;
        }
    }

    pub fn msgAt(idx: usize): []const u8 {
        const d = _.diags.get(idx) ?? return "";
        return _.pool.asSlice()[d.msg_off .. d.msg_off + d.msg_len];
    }

    pub fn fixAt(idx: usize): []const u8 {
        const d = _.diags.get(idx) ?? return "";
        return _.pool.asSlice()[d.fix_off .. d.fix_off + d.fix_len];
    }

    pub fn hasCode(code: []const u8): bool {
        let i: usize = 0;
        while (i < _.diags.length()) : (i += 1) {
            const d = _.diags.get(i) ?? continue;
            if (std.mem.eql(u8, d.code, code)) return true;
        }
        return false;
    }

    pub fn toJson(alloc: std.mem.Allocator): OwnedBytes!BlockRegistryError {
        let out = OwnedBytes.init(alloc);
        const ok_s: []const u8 = if (_.all_pass) "true" else "false";
        out.appendFmt(
            "{{\"board\":\"{s}\",\"layers\":{d},\"blocks\":{d},\"catalog_size\":{d},\"all_pass\":{s},\"errors\":{d},\"warnings\":{d},\"diagnostics\":[",
            .{ _.board_name.asSlice(), _.layers, _.block_count, BLOCK_CATALOG.len, ok_s, _.error_count, _.warning_count },
        ) catch return BlockRegistryError.OutOfMemory;
        let i: usize = 0;
        while (i < _.diags.length()) : (i += 1) {
            const d = _.diags.get(i) ?? continue;
            if (i > 0) out.appendSlice(",") catch return BlockRegistryError.OutOfMemory;
            out.appendFmt(
                "{{\"code\":\"{s}\",\"severity\":\"{s}\",\"message\":\"{s}\",\"recommendation\":\"{s}\"}}",
                .{ d.code, d.severity, _.msgAt(i), _.fixAt(i) },
            ) catch return BlockRegistryError.OutOfMemory;
        }
        out.appendSlice("]}") catch return BlockRegistryError.OutOfMemory;
        return out;
    }

    pub fn toMarkdown(alloc: std.mem.Allocator): OwnedBytes!BlockRegistryError {
        let out = OwnedBytes.init(alloc);
        const st: []const u8 = if (_.all_pass) "PASS (All Architectural & Power Contracts Satisfied)" else "FAIL (Architectural Contract Violation)";
        out.appendFmt(
            "# `@eda/*` Block Dependency & Compatibility Check — `{s}`\n\n" ++
            "- **Verdict**: **{s}**\n" ++
            "- **Board Stackup**: **{d} layers** | **Instantiated Blocks**: **{d}** (Registry: {d} verified `@eda/*` blocks)\n" ++
            "- **Diagnostics**: **{d} errors**, **{d} warnings**\n\n",
            .{ _.board_name.asSlice(), st, _.layers, _.block_count, BLOCK_CATALOG.len, _.error_count, _.warning_count },
        ) catch return BlockRegistryError.OutOfMemory;
        if (_.diags.length() > 0) {
            out.appendSlice("| Severity | Code | Finding | Actionable Fix |\n|---|---|---|---|\n") catch return BlockRegistryError.OutOfMemory;
            let i: usize = 0;
            while (i < _.diags.length()) : (i += 1) {
                const d = _.diags.get(i) ?? continue;
                out.appendFmt("| **{s}** | `{s}` | {s} | {s} |\n", .{ d.severity, d.code, _.msgAt(i), _.fixAt(i) }) catch return BlockRegistryError.OutOfMemory;
            }
        }
        return out;
    }
}

fn containsUsed(used: &ManagedVec<usize>, cat_idx: usize): bool {
    let i: usize = 0;
    while (i < used.length()) : (i += 1) {
        if ((used.get(i) ?? 9999) == cat_idx) return true;
    }
    return false;
}

fn findCatalogIndex(name: []const u8): usize? {
    let i: usize = 0;
    while (i < BLOCK_CATALOG.len) : (i += 1) {
        if (std.mem.eql(u8, BLOCK_CATALOG[i].name, name)) return i;
    }
    return null;
}

fn parseLayersFromBoardLine(line: []const u8): u8 {
    // Handles: board "name" 76 76 4   OR   board "name" diameter 68 4
    let it = std.mem.tokenizeAny(u8, line, " \t\r");
    let last_num: u8 = 4;
    while (tok := it.next()) {
        const parsed = std.fmt.parseInt(u8, tok, 10) catch continue;
        if (parsed == 2 || parsed == 4 || parsed == 6 || parsed == 8) {
            last_num = parsed;
        }
    }
    return last_num;
}

/// Validates `.ceda` block composition contracts in <1ms without running full PCB routing.
pub fn validateBlockComposition(alloc: std.mem.Allocator, dsl_source: []const u8): BlockCheckReport!BlockRegistryError {
    let rep = BlockCheckReport{
        board_name: OwnedBytes.init(alloc),
        layers: 4,
        block_count: 0,
        error_count: 0,
        warning_count: 0,
        all_pass: true,
        diags: ManagedVec<BlockDiagnostic>.init(alloc),
        pool: OwnedBytes.init(alloc),
    };
    errdefer rep.~init();

    let used_indices = ManagedVec<usize>.init(alloc);
    defer used_indices.~init();

    let has_board = false;
    let lines = std.mem.splitScalar(u8, dsl_source, '\n');
    while (raw_line := lines.next()) {
        const line = std.mem.trim(u8, raw_line, " \t\r");
        if (line.len == 0 || line[0] == '#' || std.mem.startsWith(u8, line, "//")) continue;

        if (std.mem.startsWith(u8, line, "board ")) {
            has_board = true;
            rep.layers = parseLayersFromBoardLine(line);
            const q1 = std.mem.indexOfScalar(u8, line, '"');
            if (q1 != null) {
                const rest = line[q1.? + 1 ..];
                const q2 = std.mem.indexOfScalar(u8, rest, '"');
                if (q2 != null) {
                    rep.board_name.clear();
                    rep.board_name.appendSlice(rest[0..q2.?]) catch return BlockRegistryError.OutOfMemory;
                }
            }
            continue;
        }

        if (std.mem.startsWith(u8, line, "use ")) {
            let it = std.mem.tokenizeAny(u8, line[4..], " \t\r");
            const bname = it.next() ?? continue;
            rep.block_count += 1;
            const cat_idx = findCatalogIndex(bname);
            if (cat_idx == null) {
                let mbuf: [192]u8 = undefined;
                const m = std.fmt.bufPrint(&mbuf, "Unknown or hallucinated block {s} is not in verified @eda/* catalog", .{bname}) catch "Unknown block";
                rep.pushDiag("UNKNOWN_BLOCK", "ERROR", m, "Replace with a verified @eda/* block from eda_list_blocks")?;
            } else {
                used_indices.push(cat_idx.?) catch return BlockRegistryError.OutOfMemory;
            }
        }
    }

    if (rep.board_name.length() == 0) {
        rep.board_name.appendSlice("unnamed-board") catch return BlockRegistryError.OutOfMemory;
    }
    if (!has_board) {
        rep.pushDiag("MISSING_BOARD", "ERROR", "No board declaration found in .ceda source", "Add board \"my-board\" 68 54 4")?;
    }
    if (rep.block_count == 0) {
        rep.pushDiag("EMPTY_DESIGN", "ERROR", "No @eda/* blocks instantiated", "Add at least one verified @eda/* block")?;
        return rep;
    }

    // Aggregate capabilities across instantiated blocks
    let provides_5v = false;
    let provides_3v3 = false;
    let host_count: u32 = 0;
    let primary_host_name: []const u8 = "";
    let primary_host_family: []const u8 = "";
    let is_daughter_only = true;

    let i: usize = 0;
    while (i < used_indices.length()) : (i += 1) {
        const meta = BLOCK_CATALOG[used_indices.get(i) ?? 0];
        if (meta.provides_5v) provides_5v = true;
        if (meta.provides_3v3) provides_3v3 = true;
        if (meta.role != BlockRole.DaughterBoard) is_daughter_only = false;
        if (meta.role == BlockRole.HostMcu) {
            host_count += 1;
            if (host_count == 1) {
                primary_host_name = meta.name;
                primary_host_family = meta.family;
            }
        }
    }

    // Rule 5: Dual-host contention check
    if (host_count > 1) {
        rep.pushDiag(
            "DUAL_HOST_CONFLICT",
            "ERROR",
            "Multiple Host MCU/SOM blocks on a single board cause I2S/I2C/USB bus contention",
            "Split into separate carrier/daughter .ceda boards or keep exactly one Host MCU block",
        )?;
    }

    // Per-block checks: stackup layers, power supply, host requirement, family compatibility
    let j: usize = 0;
    while (j < used_indices.length()) : (j += 1) {
        const meta = BLOCK_CATALOG[used_indices.get(j) ?? 0];

        if (rep.layers < meta.min_layers) {
            let mbuf: [192]u8 = undefined;
            const m = std.fmt.bufPrint(&mbuf, "{s} requires >= {d} PCB layers (solid In1.Cu GND), got {d}L", .{ meta.name, meta.min_layers, rep.layers }) catch "Stackup too thin";
            rep.pushDiag("STACKUP_TOO_THIN", "ERROR", m, "Upgrade board declaration to 4 layers (JLC04161H-7628)")?;
        }

        if (!is_daughter_only) {
            if ((meta.requires_3v3 && !provides_3v3) || (meta.requires_5v && !provides_5v)) {
                if (!rep.hasCode("MISSING_POWER_SOURCE")) {
                    let mbuf: [192]u8 = undefined;
                    let fbuf: [160]u8 = undefined;
                    const m = std.fmt.bufPrint(&mbuf, "{s} requires regulated power rail (5V/3.3V) with no supply block on board", .{meta.name}) catch "Missing power supply";
                    const rec = if (meta.recommended_power.len > 0) meta.recommended_power else "@eda/typec-lipo-charger";
                    const fx = std.fmt.bufPrint(&fbuf, "Add companion power block: use {s} at 14 50", .{rec}) catch "Add power supply block";
                    rep.pushDiag("MISSING_POWER_SOURCE", "ERROR", m, fx)?;
                }
            }
        }

        if (meta.requires_host.len > 0) {
            const host_idx = findCatalogIndex(meta.requires_host);
            const has_req_host = if (host_idx != null) containsUsed(&used_indices, host_idx.?) else false;
            if (!has_req_host) {
                if (host_count > 0 && !std.mem.eql(u8, primary_host_family, meta.family)) {
                    let mbuf: [200]u8 = undefined;
                    const m = std.fmt.bufPrint(&mbuf, "Family mismatch: {s} ({s}) cannot attach to {s} ({s})", .{ meta.name, meta.family, primary_host_name, primary_host_family }) catch "Family mismatch";
                    rep.pushDiag("FAMILY_MISMATCH", "ERROR", m, "Use blocks from the same hardware family (esp32-s3 / esp32-s31 / rk3576)")?;
                } else {
                    let mbuf: [192]u8 = undefined;
                    let fbuf: [160]u8 = undefined;
                    const m = std.fmt.bufPrint(&mbuf, "Orphan peripheral {s} requires host MCU {s}", .{ meta.name, meta.requires_host }) catch "Missing host MCU";
                    const fx = std.fmt.bufPrint(&fbuf, "Add host block: use {s} at 34 28", .{meta.requires_host}) catch "Add host MCU";
                    rep.pushDiag("MISSING_HOST_MCU", "ERROR", m, fx)?;
                }
            }
        }
    }

    return rep;
}
