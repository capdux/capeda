// src/dsl/types.cp
// Core Code-as-Circuit IR value types, errors, constraint enums & passive value validators.
// Extracted from `src/dsl/circuit.cp` to enforce strict <= 1,500 lines/file modularity.
// 100% Strict-RAII compliant (zero raw manual heap allocations).

import std from "std";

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

pub fn sliceEq(a: []const u8, b: []const u8): bool {
    return std.mem.eql(u8, a, b);
}

pub fn containsStr(haystack: []const u8, needle: []const u8): bool {
    if (needle.len == 0) return true;
    if (needle.len > haystack.len) return false;
    let i: usize = 0;
    const lim = haystack.len - needle.len + 1;
    while (i < lim) : (i += 1) {
        if (std.mem.eql(u8, haystack[i .. i + needle.len], needle)) return true;
    }
    return false;
}

pub fn trimWs(s: []const u8): []const u8 {
    let start: usize = 0;
    let end: usize = s.len;
    while (start < end && (s[start] == ' ' || s[start] == '\t' || s[start] == '\r' || s[start] == '\n')) : (start += 1) {}
    while (end > start && (s[end - 1] == ' ' || s[end - 1] == '\t' || s[end - 1] == '\r' || s[end - 1] == '\n')) : (end -= 1) {}
    return s[start..end];
}

pub fn stripQuotes(s: []const u8): []const u8 {
    if (s.len >= 2 && s[0] == '"' && s[s.len - 1] == '"') {
        return s[1 .. s.len - 1];
    }
    return s;
}

/// Validates passive resistor/capacitor values (allows explicit 0R jumper resistors; rejects bare 0 or negative).
pub fn isValidPassiveValue(val: []const u8): bool {
    if (val.len == 0) return false;
    if (val[0] == '-') return false;
    if (val.len >= 2 && val[0] == '0' && (val[1] == 'R' || val[1] == 'r')) return true;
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
