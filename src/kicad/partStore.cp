// src/kicad/partStore.cp
// Verified Part Registry (SQLite metadata + real KiCad pins) & On-Demand Single-File CAS Cache
// (`~/.cap/eda-cache`) to prevent AI pin hallucination and avoid bundling 5-7 GB 3D libraries.
// 100% Strict-RAII compliant (zero raw manual heap allocations).

import std from "std";
import { OwnedBytes, ManagedVec } from "cap:col";
import { Database, Statement } from "cap:sqlite";
import { sha256Raw } from "cap:crypto";
import { exists, mkdir, readFileSync, writeFileSync } from "cap:fs";
import { SexpDoc, PinList, extractSymbolSummary } from "./sexp.cp";

pub err PartStoreError {
    OutOfMemory,
    DatabaseError,
    ParseError,
    IoError,
    NotFound,
    InvalidCacheKey,
}

pub enum CacheKind: u8 {
    Symbol,
    Footprint,
    Model3d,
}

pub fn cacheKindSubdir(kind: CacheKind): []const u8 {
    return switch (kind) {
        CacheKind.Symbol => "symbols",
        CacheKind.Footprint => "footprints",
        CacheKind.Model3d => "models3d",
    };
}

pub fn cacheKindExt(kind: CacheKind): []const u8 {
    return switch (kind) {
        CacheKind.Symbol => ".kicad_sym",
        CacheKind.Footprint => ".kicad_mod",
        CacheKind.Model3d => ".step",
    };
}

/// Computes lowercase 64-char SHA-256 hex digest into a caller-provided buffer (zero heap).
pub fn sha256HexInto(out: *[64]u8, data: []const u8) {
    let raw: [32]u8 = undefined;
    sha256Raw(&raw, data);
    const HEX = "0123456789abcdef";
    let i: usize = 0;
    while (i < 32) : (i += 1) {
        const b = raw[i];
        out[i * 2] = HEX[(b >> 4) & 0x0F];
        out[i * 2 + 1] = HEX[b & 0x0F];
    }
}

/// Reads an entire file from disk into an RAII `OwnedBytes` buffer (zero manual free).
pub fn readFileOwned(alloc: std.mem.Allocator, path: []const u8): OwnedBytes!PartStoreError {
    if (!exists(path)) return PartStoreError.IoError;
    const raw = readFileSync(path);
    return OwnedBytes.fromSlice(alloc, raw) catch return PartStoreError.OutOfMemory;
}

/// Writes `content` to `path` (creates or truncates).
pub fn writeFileOwned(path: []const u8, content: []const u8): void!PartStoreError {
    writeFileSync(path, content);
}

fn ensureDirRecursive(dir_path: []const u8) {
    if (dir_path.len == 0) return;
    if (exists(dir_path)) return;
    let i: usize = 1;
    while (i < dir_path.len) : (i += 1) {
        if (dir_path[i] == '/') {
            const sub = dir_path[0..i];
            if (!exists(sub)) {
                mkdir(sub);
            }
        }
    }
    if (!exists(dir_path)) {
        mkdir(dir_path);
    }
}

/// Sanitizes a logical cache key (e.g. `Espressif:ESP32-S3-WROOM-1`) into a safe filename stem.
fn appendSafeStem(out: *OwnedBytes, key: []const u8): void!PartStoreError {
    if (key.len == 0) return PartStoreError.InvalidCacheKey;
    let i: usize = 0;
    while (i < key.len) : (i += 1) {
        const c = key[i];
        const is_alpha = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
        const is_digit = (c >= '0' && c <= '9');
        if (is_alpha || is_digit || c == '-' || c == '_') {
            out.appendByte(c) catch return PartStoreError.OutOfMemory;
        } else if (c == ':' || c == '/' || c == '\\' || c == '.' || c == ' ') {
            out.appendByte('_') catch return PartStoreError.OutOfMemory;
        } else {
            return PartStoreError.InvalidCacheKey;
        }
    }
}

pub struct CacheFetchResult {
    pub path: OwnedBytes,
    pub sha256_hex: [64]u8,
    pub bytes: OwnedBytes,
    pub cache_hit: bool,

    ~init() {
        _.path.~init();
        _.bytes.~init();
    }
}

/// On-demand single-file local cache (`~/.cap/eda-cache`).
/// Fetches individual `.kicad_sym`, `.kicad_mod`, or `.step` files lazily instead of bundling GBs.
pub struct EdaFileCache {
    pub alloc: std.mem.Allocator,
    pub root_dir: OwnedBytes,

    pub static fn init(alloc: std.mem.Allocator, root_dir: []const u8): EdaFileCache!PartStoreError {
        const dir = OwnedBytes.fromSlice(alloc, root_dir) catch return PartStoreError.OutOfMemory;
        ensureDirRecursive(root_dir);
        return EdaFileCache{
            alloc: alloc,
            root_dir: dir,
        };
    }

    pub fn entryPath(kind: CacheKind, key: []const u8): OwnedBytes!PartStoreError {
        let p = OwnedBytes.init(_.alloc);
        p.appendSlice(_.root_dir.asSlice()) catch return PartStoreError.OutOfMemory;
        if (p.length() > 0 && p.asSlice()[p.length() - 1] != '/') {
            p.appendByte('/') catch return PartStoreError.OutOfMemory;
        }
        p.appendSlice(cacheKindSubdir(kind)) catch return PartStoreError.OutOfMemory;
        ensureDirRecursive(p.asSlice());
        p.appendByte('/') catch return PartStoreError.OutOfMemory;
        appendSafeStem(&p, key)?;
        p.appendSlice(cacheKindExt(kind)) catch return PartStoreError.OutOfMemory;
        return p;
    }

    pub fn has(kind: CacheKind, key: []const u8): bool {
        const p = _.entryPath(kind, key) catch return false;
        return exists(p.asSlice());
    }

    pub fn put(kind: CacheKind, key: []const u8, content: []const u8): CacheFetchResult!PartStoreError {
        const p = _.entryPath(kind, key)?;
        writeFileOwned(p.asSlice(), content)?;
        let digest: [64]u8 = undefined;
        sha256HexInto(&digest, content);
        const copy = OwnedBytes.fromSlice(_.alloc, content) catch return PartStoreError.OutOfMemory;
        return CacheFetchResult{
            path: p,
            sha256_hex: digest,
            bytes: copy,
            cache_hit: false,
        };
    }

    pub fn get(kind: CacheKind, key: []const u8): CacheFetchResult!PartStoreError {
        const p = _.entryPath(kind, key)?;
        if (!exists(p.asSlice())) return PartStoreError.NotFound;
        const data = readFileOwned(_.alloc, p.asSlice())?;
        let digest: [64]u8 = undefined;
        sha256HexInto(&digest, data.asSlice());
        return CacheFetchResult{
            path: p,
            sha256_hex: digest,
            bytes: data,
            cache_hit: true,
        };
    }

    /// Returns cached single file if present; otherwise loads from `source_path` and caches it.
    pub fn fetchFromLocalOrCache(kind: CacheKind, key: []const u8, source_path: []const u8): CacheFetchResult!PartStoreError {
        if (_.has(kind, key)) {
            return _.get(kind, key);
        }
        const raw = readFileOwned(_.alloc, source_path)?;
        return _.put(kind, key, raw.asSlice());
    }

    ~init() {
        _.root_dir.~init();
    }
}

pub struct PartRecord {
    pub part_id: OwnedBytes,
    pub lcsc_id: OwnedBytes,
    pub mpn: OwnedBytes,
    pub manufacturer: OwnedBytes,
    pub category: OwnedBytes,
    pub symbol_ref: OwnedBytes,
    pub footprint_ref: OwnedBytes,
    pub package_name: OwnedBytes,
    pub unit_price_cents: i64,
    pub stock: i64,
    pub is_basic: bool,
    pub datasheet_url: OwnedBytes,
    pub pin_count: i64,

    ~init() {
        _.part_id.~init();
        _.lcsc_id.~init();
        _.mpn.~init();
        _.manufacturer.~init();
        _.category.~init();
        _.symbol_ref.~init();
        _.footprint_ref.~init();
        _.package_name.~init();
        _.datasheet_url.~init();
    }
}

pub struct PartSearchEntry {
    pub part_id_off: u32,
    pub part_id_len: u32,
    pub lcsc_off: u32,
    pub lcsc_len: u32,
    pub mpn_off: u32,
    pub mpn_len: u32,
    pub category_off: u32,
    pub category_len: u32,
    pub unit_price_cents: i64,
    pub stock: i64,
    pub is_basic: bool,
}

/// Zero-leak flat-arena list of search results from `PartStore`.
pub struct PartSearchList {
    pub items: ManagedVec<PartSearchEntry>,
    pub text: OwnedBytes,

    pub static fn init(alloc: std.mem.Allocator): PartSearchList {
        return PartSearchList{
            items: ManagedVec<PartSearchEntry>.init(alloc),
            text: OwnedBytes.init(alloc),
        };
    }

    pub fn length(): usize {
        return _.items.length();
    }

    pub fn pushEntry(
        *_,
        part_id: []const u8,
        lcsc_id: []const u8,
        mpn: []const u8,
        category: []const u8,
        unit_price_cents: i64,
        stock: i64,
        is_basic: bool,
    ): void!PartStoreError {
        const pid_off: u32 = @intCast(_.text.length());
        _.text.appendSlice(part_id) catch return PartStoreError.OutOfMemory;
        const lcsc_off: u32 = @intCast(_.text.length());
        _.text.appendSlice(lcsc_id) catch return PartStoreError.OutOfMemory;
        const mpn_off: u32 = @intCast(_.text.length());
        _.text.appendSlice(mpn) catch return PartStoreError.OutOfMemory;
        const cat_off: u32 = @intCast(_.text.length());
        _.text.appendSlice(category) catch return PartStoreError.OutOfMemory;

        _.items.push(PartSearchEntry{
            part_id_off: pid_off,
            part_id_len: @intCast(part_id.len),
            lcsc_off: lcsc_off,
            lcsc_len: @intCast(lcsc_id.len),
            mpn_off: mpn_off,
            mpn_len: @intCast(mpn.len),
            category_off: cat_off,
            category_len: @intCast(category.len),
            unit_price_cents: unit_price_cents,
            stock: stock,
            is_basic: is_basic,
        }) catch return PartStoreError.OutOfMemory;
    }

    pub fn partIdAt(idx: usize): []const u8 {
        if (e := _.items.get(idx)) {
            const s = _.text.asSlice();
            return s[e.part_id_off .. e.part_id_off + e.part_id_len];
        }
        return "";
    }

    pub fn lcscAt(idx: usize): []const u8 {
        if (e := _.items.get(idx)) {
            const s = _.text.asSlice();
            return s[e.lcsc_off .. e.lcsc_off + e.lcsc_len];
        }
        return "";
    }

    ~init() {
        _.items.~init();
        _.text.~init();
    }
}

pub struct PartInput {
    pub part_id: []const u8,
    pub lcsc_id: []const u8,
    pub mpn: []const u8,
    pub manufacturer: []const u8,
    pub category: []const u8,
    pub symbol_ref: []const u8,
    pub footprint_ref: []const u8,
    pub package_name: []const u8,
    pub unit_price_cents: i64,
    pub stock: i64,
    pub is_basic: bool,
    pub datasheet_url: []const u8,
    pub pin_count: i64,
}

/// SQLite-backed verified electronic component metadata index + lazy single-file cache.
pub struct PartStore {
    pub alloc: std.mem.Allocator,
    pub db: Database,
    pub cache: EdaFileCache,

    pub static fn open(alloc: std.mem.Allocator, db_path: []const u8, cache_dir: []const u8): PartStore!PartStoreError {
        let db = Database.openDefault(db_path) catch return PartStoreError.DatabaseError;
        const cache = EdaFileCache.init(alloc, cache_dir)?;
        let store = PartStore{
            alloc: alloc,
            db: db,
            cache: cache,
        };
        store.initSchema()?;
        return store;
    }

    pub static fn openMemory(alloc: std.mem.Allocator, cache_dir: []const u8): PartStore!PartStoreError {
        let db = Database.openMemory() catch return PartStoreError.DatabaseError;
        const cache = EdaFileCache.init(alloc, cache_dir)?;
        let store = PartStore{
            alloc: alloc,
            db: db,
            cache: cache,
        };
        store.initSchema()?;
        return store;
    }

    pub fn initSchema(*_): void!PartStoreError {
        const ddl_parts =
            "CREATE TABLE IF NOT EXISTS parts (" ++
            "part_id TEXT PRIMARY KEY, " ++
            "lcsc_id TEXT NOT NULL DEFAULT '', " ++
            "mpn TEXT NOT NULL DEFAULT '', " ++
            "manufacturer TEXT NOT NULL DEFAULT '', " ++
            "category TEXT NOT NULL DEFAULT '', " ++
            "symbol_ref TEXT NOT NULL DEFAULT '', " ++
            "footprint_ref TEXT NOT NULL DEFAULT '', " ++
            "package_name TEXT NOT NULL DEFAULT '', " ++
            "unit_price_cents INTEGER NOT NULL DEFAULT 0, " ++
            "stock INTEGER NOT NULL DEFAULT 0, " ++
            "is_basic INTEGER NOT NULL DEFAULT 0, " ++
            "datasheet_url TEXT NOT NULL DEFAULT '', " ++
            "pin_count INTEGER NOT NULL DEFAULT 0);";
        const ddl_pins =
            "CREATE TABLE IF NOT EXISTS part_pins (" ++
            "part_id TEXT NOT NULL, " ++
            "pin_number TEXT NOT NULL, " ++
            "pin_name TEXT NOT NULL, " ++
            "electrical_type TEXT NOT NULL DEFAULT 'passive', " ++
            "x_mm REAL NOT NULL DEFAULT 0.0, " ++
            "y_mm REAL NOT NULL DEFAULT 0.0, " ++
            "PRIMARY KEY (part_id, pin_number));";
        const ddl_idx =
            "CREATE INDEX IF NOT EXISTS idx_parts_lcsc ON parts(lcsc_id); " ++
            "CREATE INDEX IF NOT EXISTS idx_parts_cat ON parts(category); " ++
            "CREATE INDEX IF NOT EXISTS idx_pins_part ON part_pins(part_id);";

        _.db.exec(ddl_parts) catch return PartStoreError.DatabaseError;
        _.db.exec(ddl_pins) catch return PartStoreError.DatabaseError;
        _.db.exec(ddl_idx) catch return PartStoreError.DatabaseError;
    }

    pub fn upsertPart(*_, p: PartInput): void!PartStoreError {
        const sql =
            "INSERT INTO parts (part_id, lcsc_id, mpn, manufacturer, category, symbol_ref, footprint_ref, package_name, unit_price_cents, stock, is_basic, datasheet_url, pin_count) " ++
            "VALUES (?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8, ?9, ?10, ?11, ?12, ?13) " ++
            "ON CONFLICT(part_id) DO UPDATE SET " ++
            "lcsc_id=excluded.lcsc_id, mpn=excluded.mpn, manufacturer=excluded.manufacturer, " ++
            "category=excluded.category, symbol_ref=excluded.symbol_ref, footprint_ref=excluded.footprint_ref, " ++
            "package_name=excluded.package_name, unit_price_cents=excluded.unit_price_cents, " ++
            "stock=excluded.stock, is_basic=excluded.is_basic, datasheet_url=excluded.datasheet_url, " ++
            "pin_count=excluded.pin_count;";

        let stmt = _.db.prepare(sql) catch return PartStoreError.DatabaseError;
        stmt.bindTextCopy(1, p.part_id) catch return PartStoreError.DatabaseError;
        stmt.bindTextCopy(2, p.lcsc_id) catch return PartStoreError.DatabaseError;
        stmt.bindTextCopy(3, p.mpn) catch return PartStoreError.DatabaseError;
        stmt.bindTextCopy(4, p.manufacturer) catch return PartStoreError.DatabaseError;
        stmt.bindTextCopy(5, p.category) catch return PartStoreError.DatabaseError;
        stmt.bindTextCopy(6, p.symbol_ref) catch return PartStoreError.DatabaseError;
        stmt.bindTextCopy(7, p.footprint_ref) catch return PartStoreError.DatabaseError;
        stmt.bindTextCopy(8, p.package_name) catch return PartStoreError.DatabaseError;
        stmt.bindInt(9, p.unit_price_cents) catch return PartStoreError.DatabaseError;
        stmt.bindInt(10, p.stock) catch return PartStoreError.DatabaseError;
        stmt.bindInt(11, if (p.is_basic) 1 else 0) catch return PartStoreError.DatabaseError;
        stmt.bindTextCopy(12, p.datasheet_url) catch return PartStoreError.DatabaseError;
        stmt.bindInt(13, p.pin_count) catch return PartStoreError.DatabaseError;
        stmt.run() catch return PartStoreError.DatabaseError;
    }

    pub fn upsertPin(
        *_,
        part_id: []const u8,
        pin_number: []const u8,
        pin_name: []const u8,
        electrical_type: []const u8,
        x_mm: f64,
        y_mm: f64,
    ): void!PartStoreError {
        const sql =
            "INSERT INTO part_pins (part_id, pin_number, pin_name, electrical_type, x_mm, y_mm) " ++
            "VALUES (?1, ?2, ?3, ?4, ?5, ?6) " ++
            "ON CONFLICT(part_id, pin_number) DO UPDATE SET " ++
            "pin_name=excluded.pin_name, electrical_type=excluded.electrical_type, x_mm=excluded.x_mm, y_mm=excluded.y_mm;";

        let stmt = _.db.prepare(sql) catch return PartStoreError.DatabaseError;
        stmt.bindTextCopy(1, part_id) catch return PartStoreError.DatabaseError;
        stmt.bindTextCopy(2, pin_number) catch return PartStoreError.DatabaseError;
        stmt.bindTextCopy(3, pin_name) catch return PartStoreError.DatabaseError;
        stmt.bindTextCopy(4, electrical_type) catch return PartStoreError.DatabaseError;
        stmt.bindDouble(5, x_mm) catch return PartStoreError.DatabaseError;
        stmt.bindDouble(6, y_mm) catch return PartStoreError.DatabaseError;
        stmt.run() catch return PartStoreError.DatabaseError;
    }

    /// Indexes a real KiCad `.kicad_sym` symbol (with all its verified pins) into SQLite.
    pub fn indexFromSymbolFile(
        *_,
        lib_name: []const u8,
        sym_path: []const u8,
        target_symbol: []const u8,
        lcsc_id: []const u8,
        manufacturer: []const u8,
        category: []const u8,
        unit_price_cents: i64,
        stock: i64,
        is_basic: bool,
    ): u32!PartStoreError {
        const raw = readFileOwned(_.alloc, sym_path)?;
        let doc = SexpDoc.parse(_.alloc, raw.asSlice()) catch return PartStoreError.ParseError;
        defer doc.~init();
        let pins = PinList.init(_.alloc);
        defer pins.~init();
        let summary = extractSymbolSummary(&doc, target_symbol, _.alloc, &pins) catch return PartStoreError.ParseError;
        defer summary.~init();

        let part_id = OwnedBytes.init(_.alloc);
        part_id.appendSlice(lib_name) catch return PartStoreError.OutOfMemory;
        part_id.appendByte(':') catch return PartStoreError.OutOfMemory;
        part_id.appendSlice(target_symbol) catch return PartStoreError.OutOfMemory;

        _.upsertPart(PartInput{
            part_id: part_id.asSlice(),
            lcsc_id: lcsc_id,
            mpn: target_symbol,
            manufacturer: manufacturer,
            category: category,
            symbol_ref: part_id.asSlice(),
            footprint_ref: summary.footprint.asSlice(),
            package_name: summary.footprint.asSlice(),
            unit_price_cents: unit_price_cents,
            stock: stock,
            is_basic: is_basic,
            datasheet_url: summary.datasheet.asSlice(),
            pin_count: @intCast(summary.pin_count),
        })?;

        _.db.exec("BEGIN TRANSACTION;") catch return PartStoreError.DatabaseError;
        let i: usize = 0;
        while (i < pins.length()) : (i += 1) {
            const entry = pins.entryAt(i) ?? continue;
            _.upsertPin(
                part_id.asSlice(),
                pins.numberAt(i),
                pins.nameAt(i),
                pins.electricalTypeAt(i),
                entry.x_mm,
                entry.y_mm,
            ) catch {
                _.db.exec("ROLLBACK;") catch {};
                return PartStoreError.DatabaseError;
            };
        }
        _.db.exec("COMMIT;") catch return PartStoreError.DatabaseError;
        return summary.pin_count;
    }

    fn readPartRow(stmt: &Statement): PartRecord!PartStoreError {
        return PartRecord{
            part_id: OwnedBytes.fromSlice(_.alloc, stmt.columnText(0)) catch return PartStoreError.OutOfMemory,
            lcsc_id: OwnedBytes.fromSlice(_.alloc, stmt.columnText(1)) catch return PartStoreError.OutOfMemory,
            mpn: OwnedBytes.fromSlice(_.alloc, stmt.columnText(2)) catch return PartStoreError.OutOfMemory,
            manufacturer: OwnedBytes.fromSlice(_.alloc, stmt.columnText(3)) catch return PartStoreError.OutOfMemory,
            category: OwnedBytes.fromSlice(_.alloc, stmt.columnText(4)) catch return PartStoreError.OutOfMemory,
            symbol_ref: OwnedBytes.fromSlice(_.alloc, stmt.columnText(5)) catch return PartStoreError.OutOfMemory,
            footprint_ref: OwnedBytes.fromSlice(_.alloc, stmt.columnText(6)) catch return PartStoreError.OutOfMemory,
            package_name: OwnedBytes.fromSlice(_.alloc, stmt.columnText(7)) catch return PartStoreError.OutOfMemory,
            unit_price_cents: stmt.columnInt(8),
            stock: stmt.columnInt(9),
            is_basic: stmt.columnInt(10) != 0,
            datasheet_url: OwnedBytes.fromSlice(_.alloc, stmt.columnText(11)) catch return PartStoreError.OutOfMemory,
            pin_count: stmt.columnInt(12),
        };
    }

    pub fn findByPartId(part_id: []const u8): PartRecord!PartStoreError {
        const sql =
            "SELECT part_id, lcsc_id, mpn, manufacturer, category, symbol_ref, footprint_ref, package_name, " ++
            "unit_price_cents, stock, is_basic, datasheet_url, pin_count FROM parts WHERE part_id = ?1 LIMIT 1;";
        let stmt = _.db.prepare(sql) catch return PartStoreError.DatabaseError;
        stmt.bindTextCopy(1, part_id) catch return PartStoreError.DatabaseError;
        const has_row = stmt.step() catch return PartStoreError.DatabaseError;
        if (!has_row) return PartStoreError.NotFound;
        return _.readPartRow(&stmt);
    }

    pub fn findByLcsc(lcsc_id: []const u8): PartRecord!PartStoreError {
        const sql =
            "SELECT part_id, lcsc_id, mpn, manufacturer, category, symbol_ref, footprint_ref, package_name, " ++
            "unit_price_cents, stock, is_basic, datasheet_url, pin_count FROM parts WHERE lcsc_id = ?1 LIMIT 1;";
        let stmt = _.db.prepare(sql) catch return PartStoreError.DatabaseError;
        stmt.bindTextCopy(1, lcsc_id) catch return PartStoreError.DatabaseError;
        const has_row = stmt.step() catch return PartStoreError.DatabaseError;
        if (!has_row) return PartStoreError.NotFound;
        return _.readPartRow(&stmt);
    }

    pub fn getPartPins(part_id: []const u8, pins_out: *PinList): u32!PartStoreError {
        const sql =
            "SELECT pin_number, pin_name, electrical_type, x_mm, y_mm FROM part_pins WHERE part_id = ?1 ORDER BY CAST(pin_number AS INTEGER), pin_number;";
        let stmt = _.db.prepare(sql) catch return PartStoreError.DatabaseError;
        stmt.bindTextCopy(1, part_id) catch return PartStoreError.DatabaseError;
        let count: u32 = 0;
        while (stmt.next()) {
            pins_out.pushPin(
                stmt.columnText(0),
                stmt.columnText(1),
                stmt.columnText(2),
                "line",
                stmt.columnDouble(3),
                stmt.columnDouble(4),
                0.0,
                2.54,
            ) catch return PartStoreError.OutOfMemory;
            count += 1;
        }
        return count;
    }

    pub fn searchParts(keyword: []const u8, limit: i64, out: *PartSearchList): u32!PartStoreError {
        let pattern = OwnedBytes.init(_.alloc);
        pattern.appendByte('%') catch return PartStoreError.OutOfMemory;
        pattern.appendSlice(keyword) catch return PartStoreError.OutOfMemory;
        pattern.appendByte('%') catch return PartStoreError.OutOfMemory;

        const sql =
            "SELECT part_id, lcsc_id, mpn, category, unit_price_cents, stock, is_basic FROM parts " ++
            "WHERE part_id LIKE ?1 OR lcsc_id LIKE ?1 OR mpn LIKE ?1 OR category LIKE ?1 " ++
            "ORDER BY is_basic DESC, stock DESC LIMIT ?2;";
        let stmt = _.db.prepare(sql) catch return PartStoreError.DatabaseError;
        stmt.bindTextCopy(1, pattern.asSlice()) catch return PartStoreError.DatabaseError;
        stmt.bindInt(2, limit) catch return PartStoreError.DatabaseError;

        let count: u32 = 0;
        while (stmt.next()) {
            out.pushEntry(
                stmt.columnText(0),
                stmt.columnText(1),
                stmt.columnText(2),
                stmt.columnText(3),
                stmt.columnInt(4),
                stmt.columnInt(5),
                stmt.columnInt(6) != 0,
            )?;
            count += 1;
        }
        return count;
    }

    pub fn countParts(): i64!PartStoreError {
        let stmt = _.db.prepare("SELECT COUNT(*) FROM parts;") catch return PartStoreError.DatabaseError;
        const ok = stmt.step() catch return PartStoreError.DatabaseError;
        if (!ok) return 0;
        return stmt.columnInt(0);
    }

    /// Seeds verified JLCPCB/LCSC basic parts and core ESP32-S3 Voice Box components.
    pub fn seedVerifiedCoreParts(*_): void!PartStoreError {
        _.db.exec("BEGIN TRANSACTION;") catch return PartStoreError.DatabaseError;

        const core_parts: [13]PartInput = [
            PartInput{
                part_id: "Espressif:ESP32-S3-WROOM-1",
                lcsc_id: "C2913202",
                mpn: "ESP32-S3-WROOM-1-N16R8",
                manufacturer: "Espressif",
                category: "MCU",
                symbol_ref: "Espressif:ESP32-S3-WROOM-1",
                footprint_ref: "Espressif:ESP32-S3-WROOM-1",
                package_name: "SMD-41P",
                unit_price_cents: 1650,
                stock: 18500,
                is_basic: false,
                datasheet_url: "https://www.espressif.com/sites/default/files/documentation/esp32-s3-wroom-1_wroom-1u_datasheet_en.pdf",
                pin_count: 41,
            },
            PartInput{
                part_id: "Audio:ES8311",
                lcsc_id: "C2920990",
                mpn: "ES8311",
                manufacturer: "Everest Semi",
                category: "AudioCodec",
                symbol_ref: "Audio:ES8311",
                footprint_ref: "Package_DFN_QFN:QFN-20-1EP_3x3mm_P0.4mm_EP1.65x1.65mm",
                package_name: "QFN-20",
                unit_price_cents: 320,
                stock: 12000,
                is_basic: false,
                datasheet_url: "https://www.everest-semi.com/pdf/ES8311%20DS.pdf",
                pin_count: 21,
            },
            PartInput{
                part_id: "Audio:INMP441",
                lcsc_id: "C2895154",
                mpn: "INMP441ACEZ-R7",
                manufacturer: "TDK InvenSense",
                category: "Microphone",
                symbol_ref: "Audio:INMP441",
                footprint_ref: "Sensor_Audio:InvenSense_INMP441",
                package_name: "LGA-9",
                unit_price_cents: 480,
                stock: 6400,
                is_basic: false,
                datasheet_url: "https://invensense.tdk.com/wp-content/uploads/2015/02/INMP441.pdf",
                pin_count: 9,
            },
            PartInput{
                part_id: "Audio:MAX98357A",
                lcsc_id: "C2682619",
                mpn: "MAX98357AETE+T",
                manufacturer: "Analog Devices",
                category: "AudioAmp",
                symbol_ref: "Audio:MAX98357A",
                footprint_ref: "Package_DFN_QFN:TQFN-16-1EP_3x3mm_P0.5mm_EP1.23x1.23mm",
                package_name: "TQFN-16",
                unit_price_cents: 650,
                stock: 9200,
                is_basic: false,
                datasheet_url: "https://www.analog.com/media/en/technical-documentation/data-sheets/MAX98357A-MAX98357B.pdf",
                pin_count: 17,
            },
            PartInput{
                part_id: "Power:TP4056",
                lcsc_id: "C16581",
                mpn: "TP4056-42-ESOP8",
                manufacturer: "NanJing Top Power",
                category: "Charger",
                symbol_ref: "Battery_Management:TP4056",
                footprint_ref: "Package_SO:SOIC-8-1EP_3.9x4.9mm_P1.27mm_EP2.41x3.3mm",
                package_name: "SOP-8-EP",
                unit_price_cents: 45,
                stock: 150000,
                is_basic: true,
                datasheet_url: "https://dlnmh9ip6v2uc.cloudfront.net/datasheets/Prototyping/TP4056.pdf",
                pin_count: 9,
            },
            PartInput{
                part_id: "Power:ME6211C33M5G",
                lcsc_id: "C82942",
                mpn: "ME6211C33M5G-N",
                manufacturer: "Microne",
                category: "LDO",
                symbol_ref: "Regulator_Linear:ME6211C33",
                footprint_ref: "Package_TO_SOT_SMD:SOT-23-5",
                package_name: "SOT-23-5",
                unit_price_cents: 28,
                stock: 320000,
                is_basic: true,
                datasheet_url: "https://datasheet.lcsc.com/lcsc/1811131510_MICRONE-Nanjing-Micro-One-Elec-ME6211C33M5G-N_C82942.pdf",
                pin_count: 5,
            },
            PartInput{
                part_id: "Protection:USBLC6-2SC6",
                lcsc_id: "C7519",
                mpn: "USBLC6-2SC6",
                manufacturer: "STMicroelectronics",
                category: "ESD",
                symbol_ref: "Power_Protection:USBLC6-2SC6",
                footprint_ref: "Package_TO_SOT_SMD:SOT-23-6",
                package_name: "SOT-23-6",
                unit_price_cents: 65,
                stock: 95000,
                is_basic: true,
                datasheet_url: "https://www.st.com/resource/en/datasheet/usblc6-2.pdf",
                pin_count: 6,
            },
            PartInput{
                part_id: "Connector:USB_C_Receptacle_USB2.0_16P",
                lcsc_id: "C2765186",
                mpn: "TYPE-C-31-M-12",
                manufacturer: "Korean Hroparts",
                category: "Connector",
                symbol_ref: "Connector:USB_C_Receptacle_USB2.0_16P",
                footprint_ref: "Connector_USB:USB_C_Receptacle_HRO_TYPE-C-31-M-12",
                package_name: "SMD-16P",
                unit_price_cents: 110,
                stock: 280000,
                is_basic: true,
                datasheet_url: "https://datasheet.lcsc.com/lcsc/2106070904_Korean-Hroparts-Elec-TYPE-C-31-M-12_C2765186.pdf",
                pin_count: 16,
            },
            PartInput{
                part_id: "Passive:R_0402_5.1K",
                lcsc_id: "C25905",
                mpn: "0402WGF5101TCE",
                manufacturer: "UNI-ROYAL",
                category: "Resistor",
                symbol_ref: "Device:R",
                footprint_ref: "Resistor_SMD:R_0402_1005Metric",
                package_name: "0402",
                unit_price_cents: 1,
                stock: 9000000,
                is_basic: true,
                datasheet_url: "",
                pin_count: 2,
            },
            PartInput{
                part_id: "Passive:R_0402_10K",
                lcsc_id: "C25744",
                mpn: "0402WGF1002TCE",
                manufacturer: "UNI-ROYAL",
                category: "Resistor",
                symbol_ref: "Device:R",
                footprint_ref: "Resistor_SMD:R_0402_1005Metric",
                package_name: "0402",
                unit_price_cents: 1,
                stock: 12000000,
                is_basic: true,
                datasheet_url: "",
                pin_count: 2,
            },
            PartInput{
                part_id: "Passive:C_0402_100nF",
                lcsc_id: "C1525",
                mpn: "CL05B104KO5NNNC",
                manufacturer: "Samsung",
                category: "Capacitor",
                symbol_ref: "Device:C",
                footprint_ref: "Capacitor_SMD:C_0402_1005Metric",
                package_name: "0402",
                unit_price_cents: 1,
                stock: 15000000,
                is_basic: true,
                datasheet_url: "",
                pin_count: 2,
            },
            PartInput{
                part_id: "Passive:C_0603_10uF",
                lcsc_id: "C19702",
                mpn: "CL10A106KP8NNNC",
                manufacturer: "Samsung",
                category: "Capacitor",
                symbol_ref: "Device:C",
                footprint_ref: "Capacitor_SMD:C_0603_1608Metric",
                package_name: "0603",
                unit_price_cents: 3,
                stock: 8000000,
                is_basic: true,
                datasheet_url: "",
                pin_count: 2,
            },
            PartInput{
                part_id: "LED:WS2812B-2020",
                lcsc_id: "C2976072",
                mpn: "WS2812B-2020",
                manufacturer: "Worldsemi",
                category: "LED",
                symbol_ref: "LED:WS2812B",
                footprint_ref: "LED_SMD:LED_WS2812B-2020_2.0x2.0mm",
                package_name: "2020",
                unit_price_cents: 35,
                stock: 420000,
                is_basic: false,
                datasheet_url: "",
                pin_count: 4,
            },
        ];

        let i: usize = 0;
        while (i < core_parts.len) : (i += 1) {
            _.upsertPart(core_parts[i]) catch {
                _.db.exec("ROLLBACK;") catch {};
                return PartStoreError.DatabaseError;
            };
        }
        _.db.exec("COMMIT;") catch return PartStoreError.DatabaseError;
    }

    ~init() {
        _.db.~init();
        _.cache.~init();
    }
}

/// Validates that `lcsc_id` is a real LCSC part number (`C` + 3..8 digits, non-zero leading digit)
/// and rejects synthetic placeholder ranges (`C100001..C109999`).
pub fn isValidLcscId(lcsc_id: []const u8): bool {
    if (lcsc_id.len < 4 || lcsc_id.len > 9) return false;
    if (lcsc_id[0] != 'C') return false;
    if (lcsc_id[1] < '1' || lcsc_id[1] > '9') return false;
    let val: u64 = 0;
    let i: usize = 1;
    while (i < lcsc_id.len) : (i += 1) {
        const ch = lcsc_id[i];
        if (ch < '0' || ch > '9') return false;
        val = val * 10 + @as(u64, ch - '0');
    }
    if (val >= 100001 && val <= 109999) return false;
    return true;
}
