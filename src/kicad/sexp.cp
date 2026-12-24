// src/kicad/sexp.cp
// Strict-RAII KiCad S-Expression (.kicad_sch, .kicad_pcb, .kicad_sym, .kicad_mod)
// high-speed iterative parser, flat arena AST, serializer, and symbol/footprint extractors.
// Zero raw heap allocations — backed exclusively by `ManagedVec<T>` and `OwnedBytes`.

import std from "std";
import { OwnedBytes, ManagedVec } from "cap:col";

pub err SexpError {
    OutOfMemory,
    UnexpectedEof,
    UnexpectedCloseParen,
    UnterminatedString,
    NestingTooDeep,
    InvalidNodeId,
    SymbolNotFound,
}

pub const INVALID_NODE: u32 = 0xFFFFFFFF;
pub const MAX_NESTING_DEPTH: usize = 256;

pub enum SexpKind: u8 {
    List,
    Atom,
    String,
}

pub struct SexpNode {
    pub kind: SexpKind,
    pub parent: u32,
    pub first_child: u32,
    pub last_child: u32,
    pub next_sibling: u32,
    pub child_count: u32,
    pub text_off: u32,
    pub text_len: u32,
}

pub struct PinEntry {
    pub num_off: u32,
    pub num_len: u32,
    pub name_off: u32,
    pub name_len: u32,
    pub elec_off: u32,
    pub elec_len: u32,
    pub style_off: u32,
    pub style_len: u32,
    pub x_mm: f64,
    pub y_mm: f64,
    pub angle_deg: f64,
    pub length_mm: f64,
}

/// Zero-leak flat-arena collection of extracted KiCad symbol pins.
pub struct PinList {
    pub items: ManagedVec<PinEntry>,
    pub text: OwnedBytes,

    pub static fn init(alloc: std.mem.Allocator): PinList {
        return PinList{
            items: ManagedVec<PinEntry>.init(alloc),
            text: OwnedBytes.init(alloc),
        };
    }

    pub fn length(): usize {
        return _.items.length();
    }

    pub fn pushPin(
        *_,
        number: []const u8,
        name: []const u8,
        electrical_type: []const u8,
        graphic_style: []const u8,
        x_mm: f64,
        y_mm: f64,
        angle_deg: f64,
        length_mm: f64,
    ): void!SexpError {
        const num_off: u32 = @intCast(_.text.length());
        _.text.appendSlice(number) catch return SexpError.OutOfMemory;
        const name_off: u32 = @intCast(_.text.length());
        _.text.appendSlice(name) catch return SexpError.OutOfMemory;
        const elec_off: u32 = @intCast(_.text.length());
        _.text.appendSlice(electrical_type) catch return SexpError.OutOfMemory;
        const style_off: u32 = @intCast(_.text.length());
        _.text.appendSlice(graphic_style) catch return SexpError.OutOfMemory;

        _.items.push(PinEntry{
            num_off: num_off,
            num_len: @intCast(number.len),
            name_off: name_off,
            name_len: @intCast(name.len),
            elec_off: elec_off,
            elec_len: @intCast(electrical_type.len),
            style_off: style_off,
            style_len: @intCast(graphic_style.len),
            x_mm: x_mm,
            y_mm: y_mm,
            angle_deg: angle_deg,
            length_mm: length_mm,
        }) catch return SexpError.OutOfMemory;
    }

    pub fn numberAt(idx: usize): []const u8 {
        if (e := _.items.get(idx)) {
            const s = _.text.asSlice();
            return s[e.num_off .. e.num_off + e.num_len];
        }
        return "";
    }

    pub fn nameAt(idx: usize): []const u8 {
        if (e := _.items.get(idx)) {
            const s = _.text.asSlice();
            return s[e.name_off .. e.name_off + e.name_len];
        }
        return "";
    }

    pub fn electricalTypeAt(idx: usize): []const u8 {
        if (e := _.items.get(idx)) {
            const s = _.text.asSlice();
            return s[e.elec_off .. e.elec_off + e.elec_len];
        }
        return "";
    }

    pub fn entryAt(idx: usize): PinEntry? {
        return _.items.get(idx);
    }

    ~init() {
        _.items.~init();
        _.text.~init();
    }
}

pub struct PadEntry {
    pub num_off: u32,
    pub num_len: u32,
    pub type_off: u32,
    pub type_len: u32,
    pub shape_off: u32,
    pub shape_len: u32,
    pub x_mm: f64,
    pub y_mm: f64,
    pub angle_deg: f64,
    pub width_mm: f64,
    pub height_mm: f64,
}

/// Zero-leak flat-arena collection of extracted KiCad footprint pads.
pub struct PadList {
    pub items: ManagedVec<PadEntry>,
    pub text: OwnedBytes,

    pub static fn init(alloc: std.mem.Allocator): PadList {
        return PadList{
            items: ManagedVec<PadEntry>.init(alloc),
            text: OwnedBytes.init(alloc),
        };
    }

    pub fn length(): usize {
        return _.items.length();
    }

    pub fn pushPad(
        *_,
        number: []const u8,
        pad_type: []const u8,
        shape: []const u8,
        x_mm: f64,
        y_mm: f64,
        angle_deg: f64,
        width_mm: f64,
        height_mm: f64,
    ): void!SexpError {
        const num_off: u32 = @intCast(_.text.length());
        _.text.appendSlice(number) catch return SexpError.OutOfMemory;
        const type_off: u32 = @intCast(_.text.length());
        _.text.appendSlice(pad_type) catch return SexpError.OutOfMemory;
        const shape_off: u32 = @intCast(_.text.length());
        _.text.appendSlice(shape) catch return SexpError.OutOfMemory;

        _.items.push(PadEntry{
            num_off: num_off,
            num_len: @intCast(number.len),
            type_off: type_off,
            type_len: @intCast(pad_type.len),
            shape_off: shape_off,
            shape_len: @intCast(shape.len),
            x_mm: x_mm,
            y_mm: y_mm,
            angle_deg: angle_deg,
            width_mm: width_mm,
            height_mm: height_mm,
        }) catch return SexpError.OutOfMemory;
    }

    pub fn numberAt(idx: usize): []const u8 {
        if (e := _.items.get(idx)) {
            const s = _.text.asSlice();
            return s[e.num_off .. e.num_off + e.num_len];
        }
        return "";
    }

    pub fn padTypeAt(idx: usize): []const u8 {
        if (e := _.items.get(idx)) {
            const s = _.text.asSlice();
            return s[e.type_off .. e.type_off + e.type_len];
        }
        return "";
    }

    pub fn entryAt(idx: usize): PadEntry? {
        return _.items.get(idx);
    }

    ~init() {
        _.items.~init();
        _.text.~init();
    }
}

pub struct SymbolSummary {
    pub name: OwnedBytes,
    pub reference: OwnedBytes,
    pub value: OwnedBytes,
    pub footprint: OwnedBytes,
    pub datasheet: OwnedBytes,
    pub description: OwnedBytes,
    pub pin_count: u32,

    ~init() {
        _.name.~init();
        _.reference.~init();
        _.value.~init();
        _.footprint.~init();
        _.datasheet.~init();
        _.description.~init();
    }
}

pub struct FootprintSummary {
    pub name: OwnedBytes,
    pub layer: OwnedBytes,
    pub attr: OwnedBytes,
    pub description: OwnedBytes,
    pub pad_count: u32,
    pub has_antenna_keepout: bool,

    ~init() {
        _.name.~init();
        _.layer.~init();
        _.attr.~init();
        _.description.~init();
    }
}

fn isWhitespace(c: u8): bool {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r';
}

fn isAtomBreak(c: u8): bool {
    return isWhitespace(c) || c == '(' || c == ')' || c == '"' || c == ';';
}

fn needsQuoting(text: []const u8): bool {
    if (text.len == 0) return true;
    let i: usize = 0;
    while (i < text.len) : (i += 1) {
        const c = text[i];
        if (isAtomBreak(c) || c == '\\') return true;
    }
    return false;
}

fn containsSubstr(haystack: []const u8, needle: []const u8): bool {
    if (needle.len == 0) return true;
    if (needle.len > haystack.len) return false;
    let i: usize = 0;
    const limit = haystack.len - needle.len + 1;
    while (i < limit) : (i += 1) {
        if (std.mem.eql(u8, haystack[i .. i + needle.len], needle)) {
            return true;
        }
    }
    return false;
}

fn parseFloatOrZero(text: []const u8): f64 {
    return std.fmt.parseFloat(f64, text) catch 0.0;
}

/// Flat-arena S-Expression document with deterministic RAII cleanup.
pub struct SexpDoc {
    pub alloc: std.mem.Allocator,
    pub nodes: ManagedVec<SexpNode>,
    pub text_pool: OwnedBytes,
    pub root: u32,

    pub static fn init(alloc: std.mem.Allocator): SexpDoc {
        return SexpDoc{
            alloc: alloc,
            nodes: ManagedVec<SexpNode>.init(alloc),
            text_pool: OwnedBytes.init(alloc),
            root: INVALID_NODE,
        };
    }

    pub fn nodeCount(): usize {
        return _.nodes.length();
    }

    fn allocNode(*_, kind: SexpKind, parent: u32, text_off: u32, text_len: u32): u32!SexpError {
        const id: u32 = @intCast(_.nodes.length());
        _.nodes.push(SexpNode{
            kind: kind,
            parent: parent,
            first_child: INVALID_NODE,
            last_child: INVALID_NODE,
            next_sibling: INVALID_NODE,
            child_count: 0,
            text_off: text_off,
            text_len: text_len,
        }) catch return SexpError.OutOfMemory;

        if (parent != INVALID_NODE) {
            if (p := _.nodes.atMut(parent)) {
                if (p.first_child == INVALID_NODE) {
                    p.first_child = id;
                    p.last_child = id;
                } else {
                    const prev_last = p.last_child;
                    if (prev := _.nodes.atMut(prev_last)) {
                        prev.next_sibling = id;
                    }
                    p.last_child = id;
                }
                p.child_count += 1;
            }
        } else if (_.root == INVALID_NODE) {
            _.root = id;
        }
        return id;
    }

    pub fn addList(*_, parent: u32): u32!SexpError {
        return _.allocNode(SexpKind.List, parent, 0, 0);
    }

    pub fn addAtom(*_, parent: u32, text: []const u8): u32!SexpError {
        const off: u32 = @intCast(_.text_pool.length());
        _.text_pool.appendSlice(text) catch return SexpError.OutOfMemory;
        return _.allocNode(SexpKind.Atom, parent, off, @intCast(text.len));
    }

    pub fn addString(*_, parent: u32, text: []const u8): u32!SexpError {
        const off: u32 = @intCast(_.text_pool.length());
        _.text_pool.appendSlice(text) catch return SexpError.OutOfMemory;
        return _.allocNode(SexpKind.String, parent, off, @intCast(text.len));
    }

    pub fn addInt(*_, parent: u32, val: i64): u32!SexpError {
        let buf: [32]u8 = undefined;
        const s = std.fmt.bufPrint(&buf, "{d}", .{val}) catch return SexpError.OutOfMemory;
        return _.addAtom(parent, s);
    }

    pub fn addFloat(*_, parent: u32, val: f64): u32!SexpError {
        let buf: [48]u8 = undefined;
        const s = std.fmt.bufPrint(&buf, "{d:.4}", .{val}) catch return SexpError.OutOfMemory;
        // Trim trailing zeros after decimal point for clean KiCad output
        let end: usize = s.len;
        let has_dot = false;
        let k: usize = 0;
        while (k < s.len) : (k += 1) {
            if (s[k] == '.') {
                has_dot = true;
                break;
            }
        }
        if (has_dot) {
            while (end > 1 && s[end - 1] == '0') {
                end -= 1;
            }
            if (end > 1 && s[end - 1] == '.') {
                end -= 1;
            }
        }
        return _.addAtom(parent, s[0..end]);
    }

    /// Creates a tagged list `(tag ...)` under `parent` and returns the new list's node ID.
    pub fn addTaggedList(*_, parent: u32, tag: []const u8): u32!SexpError {
        const list_id = _.addList(parent)?;
        * = _.addAtom(list_id, tag)?;
        return list_id;
    }

    pub fn getNode(id: u32): SexpNode? {
        if (id == INVALID_NODE) return null;
        return _.nodes.get(id);
    }

    pub fn nodeText(id: u32): []const u8 {
        if (n := _.getNode(id)) {
            if (n.text_len == 0) return "";
            const start: usize = n.text_off;
            const end: usize = start + n.text_len;
            const pool = _.text_pool.asSlice();
            if (end <= pool.len) {
                return pool[start..end];
            }
        }
        return "";
    }

    /// Returns the first child's text if `id` is a List whose first child is Atom/String.
    pub fn nodeTag(id: u32): []const u8 {
        if (n := _.getNode(id)) {
            if (n.kind == SexpKind.List && n.first_child != INVALID_NODE) {
                return _.nodeText(n.first_child);
            }
        }
        return "";
    }

    pub fn childAt(parent: u32, index: u32): u32 {
        if (p := _.getNode(parent)) {
            let cur = p.first_child;
            let i: u32 = 0;
            while (cur != INVALID_NODE) {
                if (i == index) return cur;
                if (cn := _.getNode(cur)) {
                    cur = cn.next_sibling;
                } else {
                    break;
                }
                i += 1;
            }
        }
        return INVALID_NODE;
    }

    /// Finds the first direct child List of `parent` whose tag equals `tag`.
    pub fn findChild(parent: u32, tag: []const u8): u32 {
        if (p := _.getNode(parent)) {
            let cur = p.first_child;
            while (cur != INVALID_NODE) {
                if (cn := _.getNode(cur)) {
                    if (cn.kind == SexpKind.List) {
                        if (std.mem.eql(u8, _.nodeTag(cur), tag)) {
                            return cur;
                        }
                    }
                    cur = cn.next_sibling;
                } else {
                    break;
                }
            }
        }
        return INVALID_NODE;
    }

    /// Parses a complete KiCad S-Expression string iteratively (zero recursion).
    pub static fn parse(alloc: std.mem.Allocator, input: []const u8): SexpDoc!SexpError {
        let doc = SexpDoc.init(alloc);
        let stack = ManagedVec<u32>.init(alloc);
        let i: usize = 0;

        // Pre-reserve roughly to reduce reallocations on large .kicad_sym / .kicad_pcb files
        const est_nodes = if (input.len > 1024) input.len / 24 else 32;
        doc.nodes.reserve(est_nodes) catch return SexpError.OutOfMemory;
        doc.text_pool.reserve(if (input.len > 1024) input.len / 3 else 128) catch return SexpError.OutOfMemory;

        while (i < input.len) {
            // Skip whitespace and ';' line comments
            while (i < input.len) {
                const c = input[i];
                if (isWhitespace(c)) {
                    i += 1;
                } else if (c == ';') {
                    while (i < input.len && input[i] != '\n') : (i += 1) {}
                } else {
                    break;
                }
            }
            if (i >= input.len) break;

            const c = input[i];
            const cur_parent: u32 = if (stack.length() > 0) (stack.get(stack.length() - 1) ?? INVALID_NODE) else INVALID_NODE;

            if (c == '(') {
                if (stack.length() >= MAX_NESTING_DEPTH) {
                    return SexpError.NestingTooDeep;
                }
                const list_id = doc.addList(cur_parent)?;
                stack.push(list_id) catch return SexpError.OutOfMemory;
                i += 1;
            } else if (c == ')') {
                if (stack.length() == 0) {
                    return SexpError.UnexpectedCloseParen;
                }
                * = stack.pop();
                i += 1;
            } else if (c == '"') {
                i += 1; // skip opening quote
                const off: u32 = @intCast(doc.text_pool.length());
                let closed = false;
                while (i < input.len) {
                    const ch = input[i];
                    if (ch == '"') {
                        i += 1;
                        closed = true;
                        break;
                    } else if (ch == '\\') {
                        i += 1;
                        if (i >= input.len) return SexpError.UnterminatedString;
                        const esc = input[i];
                        const decoded: u8 = switch (esc) {
                            'n' => '\n',
                            'r' => '\r',
                            't' => '\t',
                            '"' => '"',
                            '\\' => '\\',
                            else => esc,
                        };
                        doc.text_pool.appendByte(decoded) catch return SexpError.OutOfMemory;
                        i += 1;
                    } else {
                        doc.text_pool.appendByte(ch) catch return SexpError.OutOfMemory;
                        i += 1;
                    }
                }
                if (!closed) return SexpError.UnterminatedString;
                const end_off: u32 = @intCast(doc.text_pool.length());
                * = doc.allocNode(SexpKind.String, cur_parent, off, end_off - off)?;
            } else {
                const start = i;
                while (i < input.len && !isAtomBreak(input[i])) : (i += 1) {}
                const atom_slice = input[start..i];
                * = doc.addAtom(cur_parent, atom_slice)?;
            }
        }

        if (stack.length() != 0) {
            return SexpError.UnexpectedEof;
        }
        return doc;
    }

    static fn writeQuoted(out: *OwnedBytes, text: []const u8): void!SexpError {
        out.appendByte('"') catch return SexpError.OutOfMemory;
        let i: usize = 0;
        while (i < text.len) : (i += 1) {
            const c = text[i];
            if (c == '"' || c == '\\') {
                out.appendByte('\\') catch return SexpError.OutOfMemory;
                out.appendByte(c) catch return SexpError.OutOfMemory;
            } else if (c == '\n') {
                out.appendSlice("\\n") catch return SexpError.OutOfMemory;
            } else if (c == '\r') {
                out.appendSlice("\\r") catch return SexpError.OutOfMemory;
            } else if (c == '\t') {
                out.appendSlice("\\t") catch return SexpError.OutOfMemory;
            } else {
                out.appendByte(c) catch return SexpError.OutOfMemory;
            }
        }
        out.appendByte('"') catch return SexpError.OutOfMemory;
    }

    fn hasListChild(list_id: u32): bool {
        if (n := _.getNode(list_id)) {
            let cur = n.first_child;
            while (cur != INVALID_NODE) {
                if (cn := _.getNode(cur)) {
                    if (cn.kind == SexpKind.List) return true;
                    cur = cn.next_sibling;
                } else {
                    break;
                }
            }
        }
        return false;
    }

    /// Serializes the S-Expression document back to KiCad text format (compact or pretty-printed).
    pub fn serialize(alloc: std.mem.Allocator, pretty: bool): OwnedBytes!SexpError {
        let out = OwnedBytes.init(alloc);
        if (_.root == INVALID_NODE) return out;

        // Iterative explicit frame stack to avoid recursion limits
        let node_stack = ManagedVec<u32>.init(alloc);
        let next_stack = ManagedVec<u32>.init(alloc);
        let depth_stack = ManagedVec<u32>.init(alloc);
        let multi_stack = ManagedVec<u8>.init(alloc);

        _.emitNodeOrPush(&out, _.root, 0, pretty, &node_stack, &next_stack, &depth_stack, &multi_stack)?;

        while (node_stack.length() > 0) {
            const top_idx = node_stack.length() - 1;
            const cur_child = next_stack.get(top_idx) ?? INVALID_NODE;
            const depth = depth_stack.get(top_idx) ?? 0;
            const is_multi = (multi_stack.get(top_idx) ?? 0) != 0;

            if (cur_child == INVALID_NODE) {
                if (pretty && is_multi) {
                    out.appendByte('\n') catch return SexpError.OutOfMemory;
                    let d: u32 = 0;
                    while (d < depth) : (d += 1) {
                        out.appendSlice("  ") catch return SexpError.OutOfMemory;
                    }
                }
                out.appendByte(')') catch return SexpError.OutOfMemory;
                * = node_stack.pop();
                * = next_stack.pop();
                * = depth_stack.pop();
                * = multi_stack.pop();
            } else {
                const parent_id = node_stack.get(top_idx) ?? INVALID_NODE;
                const parent_first = if (pn := _.getNode(parent_id)) pn.first_child else INVALID_NODE;
                const is_first = (cur_child == parent_first);
                const child_is_list = if (cn := _.getNode(cur_child)) (cn.kind == SexpKind.List) else false;

                if (!is_first) {
                    if (pretty && is_multi && child_is_list) {
                        out.appendByte('\n') catch return SexpError.OutOfMemory;
                        let d: u32 = 0;
                        while (d < depth + 1) : (d += 1) {
                            out.appendSlice("  ") catch return SexpError.OutOfMemory;
                        }
                    } else {
                        out.appendByte(' ') catch return SexpError.OutOfMemory;
                    }
                }

                // Advance sibling pointer on stack before descending
                const next_sib = if (cn := _.getNode(cur_child)) cn.next_sibling else INVALID_NODE;
                if (slot := next_stack.atMut(top_idx)) {
                    slot.* = next_sib;
                }

                _.emitNodeOrPush(&out, cur_child, depth + 1, pretty, &node_stack, &next_stack, &depth_stack, &multi_stack)?;
            }
        }

        if (pretty) {
            out.appendByte('\n') catch return SexpError.OutOfMemory;
        }
        return out;
    }

    ~init() {
        _.nodes.~init();
        _.text_pool.~init();
        _.root = INVALID_NODE;
    }

    fn emitNodeOrPush(
        out: *OwnedBytes,
        id: u32,
        depth: u32,
        pretty: bool,
        node_stack: *ManagedVec<u32>,
        next_stack: *ManagedVec<u32>,
        depth_stack: *ManagedVec<u32>,
        multi_stack: *ManagedVec<u8>,
    ): void!SexpError {
        if (n := _.getNode(id)) {
            if (n.kind == SexpKind.List) {
                out.appendByte('(') catch return SexpError.OutOfMemory;
                const multi: u8 = if (pretty && _.hasListChild(id)) 1 else 0;
                node_stack.push(id) catch return SexpError.OutOfMemory;
                next_stack.push(n.first_child) catch return SexpError.OutOfMemory;
                depth_stack.push(depth) catch return SexpError.OutOfMemory;
                multi_stack.push(multi) catch return SexpError.OutOfMemory;
            } else if (n.kind == SexpKind.String) {
                SexpDoc.writeQuoted(out, _.nodeText(id))?;
            } else {
                const txt = _.nodeText(id);
                if (needsQuoting(txt)) {
                    SexpDoc.writeQuoted(out, txt)?;
                } else {
                    out.appendSlice(txt) catch return SexpError.OutOfMemory;
                }
            }
        }
    }
}

/// Extracts pins from a symbol sub-unit list `(symbol "NAME_1_1" (pin ...) ...)` into `pins_out`.
fn collectPinsFromUnit(doc: &SexpDoc, unit_id: u32, pins_out: *PinList): void!SexpError {
    if (unit := doc.getNode(unit_id)) {
        let cur = unit.first_child;
        while (cur != INVALID_NODE) {
            if (cn := doc.getNode(cur)) {
                if (cn.kind == SexpKind.List && std.mem.eql(u8, doc.nodeTag(cur), "pin")) {
                    const elec_id = doc.childAt(cur, 1);
                    const style_id = doc.childAt(cur, 2);
                    const at_id = doc.findChild(cur, "at");
                    const len_id = doc.findChild(cur, "length");
                    const name_id = doc.findChild(cur, "name");
                    const num_id = doc.findChild(cur, "number");

                    const x_mm = if (at_id != INVALID_NODE) parseFloatOrZero(doc.nodeText(doc.childAt(at_id, 1))) else 0.0;
                    const y_mm = if (at_id != INVALID_NODE) parseFloatOrZero(doc.nodeText(doc.childAt(at_id, 2))) else 0.0;
                    const angle_deg = if (at_id != INVALID_NODE) parseFloatOrZero(doc.nodeText(doc.childAt(at_id, 3))) else 0.0;
                    const length_mm = if (len_id != INVALID_NODE) parseFloatOrZero(doc.nodeText(doc.childAt(len_id, 1))) else 2.54;
                    const pin_name = if (name_id != INVALID_NODE) doc.nodeText(doc.childAt(name_id, 1)) else "";
                    const pin_num = if (num_id != INVALID_NODE) doc.nodeText(doc.childAt(num_id, 1)) else "";

                    pins_out.pushPin(
                        pin_num,
                        pin_name,
                        doc.nodeText(elec_id),
                        doc.nodeText(style_id),
                        x_mm,
                        y_mm,
                        angle_deg,
                        length_mm,
                    )?;
                }
                cur = cn.next_sibling;
            } else {
                break;
            }
        }
    }
}

/// Extracts metadata and all verified pins of `target_symbol` from a `.kicad_sym` document.
pub fn extractSymbolSummary(
    doc: &SexpDoc,
    target_symbol: []const u8,
    alloc: std.mem.Allocator,
    pins_out: *PinList,
): SymbolSummary!SexpError {
    if (doc.root == INVALID_NODE) return SexpError.SymbolNotFound;
    const root_node = doc.getNode(doc.root) ?? return SexpError.SymbolNotFound;

    let sym_id: u32 = INVALID_NODE;
    if (std.mem.eql(u8, doc.nodeTag(doc.root), "symbol")) {
        if (std.mem.eql(u8, doc.nodeText(doc.childAt(doc.root, 1)), target_symbol)) {
            sym_id = doc.root;
        }
    } else {
        let cur = root_node.first_child;
        while (cur != INVALID_NODE) {
            if (cn := doc.getNode(cur)) {
                if (cn.kind == SexpKind.List && std.mem.eql(u8, doc.nodeTag(cur), "symbol")) {
                    const nm = doc.nodeText(doc.childAt(cur, 1));
                    if (std.mem.eql(u8, nm, target_symbol)) {
                        sym_id = cur;
                        break;
                    }
                }
                cur = cn.next_sibling;
            } else {
                break;
            }
        }
    }

    if (sym_id == INVALID_NODE) return SexpError.SymbolNotFound;

    let ref_val: []const u8 = "U";
    let val_str: []const u8 = target_symbol;
    let fp_str: []const u8 = "";
    let ds_str: []const u8 = "";
    let desc_str: []const u8 = "";

    const start_pins = pins_out.length();
    if (sn := doc.getNode(sym_id)) {
        let cur = sn.first_child;
        while (cur != INVALID_NODE) {
            if (cn := doc.getNode(cur)) {
                if (cn.kind == SexpKind.List) {
                    const tag = doc.nodeTag(cur);
                    if (std.mem.eql(u8, tag, "property")) {
                        const k = doc.nodeText(doc.childAt(cur, 1));
                        const v = doc.nodeText(doc.childAt(cur, 2));
                        if (std.mem.eql(u8, k, "Reference")) {
                            ref_val = v;
                        } else if (std.mem.eql(u8, k, "Value")) {
                            val_str = v;
                        } else if (std.mem.eql(u8, k, "Footprint")) {
                            fp_str = v;
                        } else if (std.mem.eql(u8, k, "Datasheet")) {
                            ds_str = v;
                        } else if (std.mem.eql(u8, k, "Description")) {
                            desc_str = v;
                        }
                    } else if (std.mem.eql(u8, tag, "symbol")) {
                        collectPinsFromUnit(doc, cur, pins_out)?;
                    }
                }
                cur = cn.next_sibling;
            } else {
                break;
            }
        }
    }

    const added_pins: u32 = @intCast(pins_out.length() - start_pins);
    return SymbolSummary{
        name: OwnedBytes.fromSlice(alloc, target_symbol) catch return SexpError.OutOfMemory,
        reference: OwnedBytes.fromSlice(alloc, ref_val) catch return SexpError.OutOfMemory,
        value: OwnedBytes.fromSlice(alloc, val_str) catch return SexpError.OutOfMemory,
        footprint: OwnedBytes.fromSlice(alloc, fp_str) catch return SexpError.OutOfMemory,
        datasheet: OwnedBytes.fromSlice(alloc, ds_str) catch return SexpError.OutOfMemory,
        description: OwnedBytes.fromSlice(alloc, desc_str) catch return SexpError.OutOfMemory,
        pin_count: added_pins,
    };
}

/// Extracts footprint metadata, all pads, and antenna keepout indicator from a `.kicad_mod` document.
pub fn extractFootprintSummary(
    doc: &SexpDoc,
    alloc: std.mem.Allocator,
    pads_out: *PadList,
): FootprintSummary!SexpError {
    if (doc.root == INVALID_NODE) return SexpError.InvalidNodeId;
    const root_tag = doc.nodeTag(doc.root);
    if (!std.mem.eql(u8, root_tag, "footprint") && !std.mem.eql(u8, root_tag, "module")) {
        return SexpError.InvalidNodeId;
    }

    const fp_name = doc.nodeText(doc.childAt(doc.root, 1));
    let layer_str: []const u8 = "F.Cu";
    let attr_str: []const u8 = "";
    let desc_str: []const u8 = "";
    let has_antenna = false;
    const start_pads = pads_out.length();

    if (rn := doc.getNode(doc.root)) {
        let cur = rn.first_child;
        while (cur != INVALID_NODE) {
            if (cn := doc.getNode(cur)) {
                if (cn.kind == SexpKind.List) {
                    const tag = doc.nodeTag(cur);
                    if (std.mem.eql(u8, tag, "layer")) {
                        layer_str = doc.nodeText(doc.childAt(cur, 1));
                    } else if (std.mem.eql(u8, tag, "attr")) {
                        attr_str = doc.nodeText(doc.childAt(cur, 1));
                    } else if (std.mem.eql(u8, tag, "descr")) {
                        desc_str = doc.nodeText(doc.childAt(cur, 1));
                    } else if (std.mem.eql(u8, tag, "fp_text")) {
                        const txt = doc.nodeText(doc.childAt(cur, 2));
                        if (containsSubstr(txt, "Antenna") || containsSubstr(txt, "ANTENNA") || containsSubstr(txt, "Keepout")) {
                            has_antenna = true;
                        }
                    } else if (std.mem.eql(u8, tag, "zone")) {
                        if (doc.findChild(cur, "keepout") != INVALID_NODE) {
                            has_antenna = true;
                        }
                    } else if (std.mem.eql(u8, tag, "pad")) {
                        const pad_num = doc.nodeText(doc.childAt(cur, 1));
                        const pad_type = doc.nodeText(doc.childAt(cur, 2));
                        const pad_shape = doc.nodeText(doc.childAt(cur, 3));
                        const at_id = doc.findChild(cur, "at");
                        const size_id = doc.findChild(cur, "size");

                        const x_mm = if (at_id != INVALID_NODE) parseFloatOrZero(doc.nodeText(doc.childAt(at_id, 1))) else 0.0;
                        const y_mm = if (at_id != INVALID_NODE) parseFloatOrZero(doc.nodeText(doc.childAt(at_id, 2))) else 0.0;
                        const angle_deg = if (at_id != INVALID_NODE) parseFloatOrZero(doc.nodeText(doc.childAt(at_id, 3))) else 0.0;
                        const w_mm = if (size_id != INVALID_NODE) parseFloatOrZero(doc.nodeText(doc.childAt(size_id, 1))) else 0.0;
                        const h_mm = if (size_id != INVALID_NODE) parseFloatOrZero(doc.nodeText(doc.childAt(size_id, 2))) else 0.0;

                        pads_out.pushPad(pad_num, pad_type, pad_shape, x_mm, y_mm, angle_deg, w_mm, h_mm)?;
                    }
                }
                cur = cn.next_sibling;
            } else {
                break;
            }
        }
    }

    return FootprintSummary{
        name: OwnedBytes.fromSlice(alloc, fp_name) catch return SexpError.OutOfMemory,
        layer: OwnedBytes.fromSlice(alloc, layer_str) catch return SexpError.OutOfMemory,
        attr: OwnedBytes.fromSlice(alloc, attr_str) catch return SexpError.OutOfMemory,
        description: OwnedBytes.fromSlice(alloc, desc_str) catch return SexpError.OutOfMemory,
        pad_count: @intCast(pads_out.length() - start_pads),
        has_antenna_keepout: has_antenna,
    };
}
