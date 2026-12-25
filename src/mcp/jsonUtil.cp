// src/mcp/jsonUtil.cp
// Zero-dependency Strict-RAII JSON-RPC 2.0 helper utilities shared by CapEDA MCP server & tool modules.
// 100% Strict-RAII compliant (zero raw manual heap allocations).

import std from "std";
import { OwnedBytes } from "cap:col";

pub err McpError {
    OutOfMemory,
}

/// Extracts raw JSON-RPC `id` token (either integer `123` or quoted `"req-1"`).
pub fn extractJsonId(req: []const u8): []const u8 {
    const key = "\"id\":";
    const pos = std.mem.indexOf(u8, req, key) ?? return "null";
    let i = pos + key.len;
    while (i < req.len && (req[i] == ' ' || req[i] == '\t')) : (i += 1) {}
    if (i >= req.len) return "null";
    if (req[i] == '"') {
        const start = i;
        i += 1;
        while (i < req.len && req[i] != '"') : (i += 1) {
            if (req[i] == '\\' && i + 1 < req.len) i += 1;
        }
        if (i < req.len) return req[start .. i + 1];
        return "null";
    }
    const start = i;
    while (i < req.len && ((req[i] >= '0' && req[i] <= '9') || req[i] == '-')) : (i += 1) {}
    if (i > start) return req[start..i];
    return "null";
}

/// Extracts and unescapes a JSON string value for `"key": "..."` into an OwnedBytes buffer.
pub fn extractJsonString(alloc: std.mem.Allocator, req: []const u8, key_name: []const u8): OwnedBytes? {
    let pat = OwnedBytes.init(alloc);
    defer pat.~init();
    pat.appendFmt("\"{s}\"", .{key_name}) catch return null;
    const pos = std.mem.indexOf(u8, req, pat.asSlice()) ?? return null;
    let i = pos + pat.length();
    while (i < req.len && (req[i] == ' ' || req[i] == '\t' || req[i] == ':')) : (i += 1) {}
    if (i >= req.len || req[i] != '"') return null;
    i += 1;
    let val = OwnedBytes.init(alloc);
    while (i < req.len && req[i] != '"') : (i += 1) {
        if (req[i] == '\\' && i + 1 < req.len) {
            i += 1;
            const esc = req[i];
            const ch: u8 = switch (esc) {
                'n' => '\n',
                'r' => '\r',
                't' => '\t',
                '"' => '"',
                '\\' => '\\',
                else => esc,
            };
            val.appendByte(ch) catch {
                val.~init();
                return null;
            };
        } else {
            val.appendByte(req[i]) catch {
                val.~init();
                return null;
            };
        }
    }
    return val;
}

pub fn appendJsonEscaped(out: *OwnedBytes, raw: []const u8): void!McpError {
    let i: usize = 0;
    while (i < raw.len) : (i += 1) {
        const c = raw[i];
        if (c == '"') {
            out.appendSlice("\\\"") catch return McpError.OutOfMemory;
        } else if (c == '\\') {
            out.appendSlice("\\\\") catch return McpError.OutOfMemory;
        } else if (c == '\n') {
            out.appendSlice("\\n") catch return McpError.OutOfMemory;
        } else if (c == '\r') {
            out.appendSlice("\\r") catch return McpError.OutOfMemory;
        } else if (c == '\t') {
            out.appendSlice("\\t") catch return McpError.OutOfMemory;
        } else {
            out.appendByte(c) catch return McpError.OutOfMemory;
        }
    }
}

pub fn wrapToolTextResult(alloc: std.mem.Allocator, id_tok: []const u8, text_body: []const u8, is_error: bool): OwnedBytes!McpError {
    let out = OwnedBytes.init(alloc);
    const err_flag: []const u8 = if (is_error) "true" else "false";
    out.appendFmt(
        "{{\"jsonrpc\":\"2.0\",\"id\":{s},\"result\":{{\"isError\":{s},\"content\":[{{\"type\":\"text\",\"text\":\"",
        .{ id_tok, err_flag },
    ) catch return McpError.OutOfMemory;
    appendJsonEscaped(&out, text_body)?;
    out.appendSlice("\"}]}}") catch return McpError.OutOfMemory;
    return out;
}
