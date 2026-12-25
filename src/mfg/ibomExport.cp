// src/mfg/ibomExport.cp
// Zero-Dependency Pure-CP Interactive HTML BOM (iBOM) & Live SVG Placement Assistant.
// Emits a single self-contained offline `ibom.html` file with:
//   - Searchable / filterable JLCPCB BOM table (RefDes, Value, Footprint, LCSC SKU, Basic/Ext, Price)
//   - Persistent localStorage soldering checklist & completion progress bar for lab hand-assembly / rework
//   - Interactive dark-solder-mask SVG PCB canvas (exact circular / chamfered / rectangular outline)
//   - Bi-directional hover/click highlighting between BOM rows and physical (X, Y, Rot) PCB footprints.
// 100% Strict-RAII compliant (zero raw manual heap allocations).

import std from "std";
import { OwnedBytes } from "cap:col";
import { CircuitDesign, parseCircuitDsl } from "../dsl/circuit.cp";

pub err IbomError {
    OutOfMemory,
    DslError,
}

pub struct IbomReport {
    pub board_name: OwnedBytes,
    pub html: OwnedBytes,
    pub component_count: u32,
    pub basic_count: u32,
    pub extended_count: u32,
    pub total_cost_cny_cents: u32,
    pub width_mm: f64,
    pub height_mm: f64,
    pub is_circular: bool,

    ~init() {
        _.board_name.~init();
        _.html.~init();
    }

    pub fn toJson(alloc: std.mem.Allocator): OwnedBytes!IbomError {
        let out = OwnedBytes.init(alloc);
        errdefer out.~init();
        const circ_s: []const u8 = if (_.is_circular) "true" else "false";
        out.appendFmt(
            "{{\"ok\":true,\"board\":\"{s}\",\"components\":{d},\"basic_parts\":{d},\"extended_parts\":{d},\"bom_cost_cny\":{d:.2},\"width_mm\":{d:.1},\"height_mm\":{d:.1},\"is_circular\":{s},\"html_bytes\":{d}}}",
            .{
                _.board_name.asSlice(),
                _.component_count,
                _.basic_count,
                _.extended_count,
                @as(f64, @floatFromInt(_.total_cost_cny_cents)) / 100.0,
                _.width_mm,
                _.height_mm,
                circ_s,
                _.html.length(),
            },
        ) catch return IbomError.OutOfMemory;
        return out;
    }
}

fn hasText(hay: []const u8, needle: []const u8): bool {
    return std.mem.indexOf(u8, hay, needle) != null;
}

fn estimatePkgW(fp: []const u8, val: []const u8): f64 {
    if (hasText(fp, "WROOM") || hasText(val, "ESP32")) return 18.0;
    if (hasText(fp, "SOM") || hasText(fp, "B2B_80") || hasText(val, "RK3576")) return 28.0;
    if (hasText(fp, "M2") || hasText(fp, "NGFF") || hasText(val, "NVMe")) return 20.0;
    if (hasText(fp, "AP6275") || hasText(fp, "RTL8852") || hasText(val, "RTL8852")) return 12.0;
    if (hasText(fp, "USB") || hasText(fp, "TypeC") || hasText(fp, "HDMI")) return 9.2;
    if (hasText(fp, "FPC") || hasText(fp, "Header")) return 8.6;
    if (hasText(fp, "QFN") || hasText(fp, "QFP") || hasText(fp, "ES7210") || hasText(fp, "ES8311")) return 5.2;
    if (hasText(fp, "SOIC") || hasText(fp, "SOP") || hasText(fp, "MSOP")) return 5.0;
    if (hasText(fp, "MEMS") || hasText(fp, "MIC") || hasText(fp, "INMP") || hasText(fp, "WS2812")) return 3.8;
    if (hasText(fp, "SOT") || hasText(fp, "SOD") || hasText(fp, "SC-70")) return 2.9;
    if (hasText(fp, "1206") || hasText(fp, "1210") || hasText(fp, "Inductor") || hasText(fp, "SWPA")) return 3.6;
    if (hasText(fp, "0805")) return 2.2;
    if (hasText(fp, "0603")) return 1.8;
    if (hasText(fp, "0402")) return 1.3;
    return 3.0;
}

fn estimatePkgH(fp: []const u8, val: []const u8): f64 {
    if (hasText(fp, "WROOM") || hasText(val, "ESP32")) return 22.0;
    if (hasText(fp, "SOM") || hasText(fp, "B2B_80") || hasText(val, "RK3576")) return 10.0;
    if (hasText(fp, "M2") || hasText(fp, "NGFF") || hasText(val, "NVMe")) return 7.5;
    if (hasText(fp, "AP6275") || hasText(fp, "RTL8852") || hasText(val, "RTL8852")) return 12.0;
    if (hasText(fp, "USB") || hasText(fp, "TypeC") || hasText(fp, "HDMI")) return 7.2;
    if (hasText(fp, "FPC") || hasText(fp, "Header")) return 4.2;
    if (hasText(fp, "QFN") || hasText(fp, "QFP") || hasText(fp, "ES7210") || hasText(fp, "ES8311")) return 5.2;
    if (hasText(fp, "SOIC") || hasText(fp, "SOP") || hasText(fp, "MSOP")) return 4.4;
    if (hasText(fp, "MEMS") || hasText(fp, "MIC") || hasText(fp, "INMP") || hasText(fp, "WS2812")) return 3.0;
    if (hasText(fp, "SOT") || hasText(fp, "SOD") || hasText(fp, "SC-70")) return 2.2;
    if (hasText(fp, "1206") || hasText(fp, "1210") || hasText(fp, "Inductor") || hasText(fp, "SWPA")) return 3.2;
    if (hasText(fp, "0805")) return 1.4;
    if (hasText(fp, "0603")) return 1.0;
    if (hasText(fp, "0402")) return 0.75;
    return 2.2;
}

fn appendEscapedHtml(out: *OwnedBytes, s: []const u8): void!IbomError {
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        const ch = s[i];
        if (ch == '&') {
            out.appendSlice("&amp;") catch return IbomError.OutOfMemory;
        } else if (ch == '<') {
            out.appendSlice("&lt;") catch return IbomError.OutOfMemory;
        } else if (ch == '>') {
            out.appendSlice("&gt;") catch return IbomError.OutOfMemory;
        } else if (ch == '"') {
            out.appendSlice("&quot;") catch return IbomError.OutOfMemory;
        } else {
            out.appendByte(ch) catch return IbomError.OutOfMemory;
        }
    }
}

/// Generates a zero-dependency single-file Interactive HTML BOM (`ibom.html`) from any parsed CircuitDesign.
pub fn generateDesignIbom(alloc: std.mem.Allocator, design: &CircuitDesign): IbomReport!IbomError {
    let bname = OwnedBytes.fromSlice(alloc, design.name.asSlice()) catch return IbomError.OutOfMemory;
    errdefer bname.~init();
    let html = OwnedBytes.init(alloc);
    errdefer html.~init();

    const w = if (design.width_mm > 5.0) design.width_mm else 68.0;
    const h = if (design.height_mm > 5.0) design.height_mm else 68.0;
    const pad: f64 = 6.0;
    const vx = -pad;
    const vy = -pad;
    const vw = w + pad * 2.0;
    const vh = h + pad * 2.0;

    let basic_cnt: u32 = 0;
    let ext_cnt: u32 = 0;
    let total_cents: u32 = 0;
    let ci: usize = 0;
    while (ci < design.components.length()) : (ci += 1) {
        if (c := design.components.get(ci)) {
            if (c.is_basic) basic_cnt += 1 else ext_cnt += 1;
            total_cents += c.unit_price_cents;
        }
    }

    html.appendSlice(
        "<!DOCTYPE html><html lang=\"en\"><head><meta charset=\"utf-8\">" ++
            "<meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">" ++
            "<title>CapEDA iBOM — ",
    ) catch return IbomError.OutOfMemory;
    appendEscapedHtml(&html, design.name.asSlice())?;
    html.appendSlice(
        "</title><style>" ++
            ":root{--bg:#0b1120;--panel:#111827;--border:#1f2937;--text:#e5e7eb;--muted:#9ca3af;--accent:#f59e0b;--ok:#10b981;--pcb:#064e3b;--gold:#fbbf24}" ++
            "*{box-sizing:border-box}body{margin:0;background:var(--bg);color:var(--text);font:13px/1.45 ui-sans-serif,system-ui,sans-serif;height:100vh;display:flex;flex-direction:column}" ++
            "header{display:flex;flex-wrap:wrap;gap:12px;align-items:center;justify-content:space-between;padding:10px 16px;background:var(--panel);border-bottom:1px solid var(--border)}" ++
            ".brand{font-weight:700;font-size:15px;color:#fff}.meta{color:var(--muted);font-size:12px}" ++
            ".prog{display:flex;align-items:center;gap:8px}.bar{width:140px;height:8px;background:#1f2937;border-radius:99px;overflow:hidden}.bar>i{display:block;height:100%;background:var(--ok);width:0%;transition:.2s}" ++
            "main{flex:1;min-height:0;display:grid;grid-template-columns:minmax(360px,46%) 1fr}" ++
            "@media(max-width:900px){main{grid-template-columns:1fr;grid-template-rows:1fr 1fr}}" ++
            ".left{display:flex;flex-direction:column;border-right:1px solid var(--border);min-height:0}" ++
            ".toolbar{display:flex;gap:6px;padding:8px 10px;border-bottom:1px solid var(--border);background:#0f172a}" ++
            ".toolbar input{flex:1;background:#1e293b;border:1px solid #334155;color:#fff;padding:6px 9px;border-radius:6px;font-size:12px}" ++
            ".btn{background:#1e293b;border:1px solid #334155;color:var(--text);padding:5px 9px;border-radius:6px;cursor:pointer;font-size:12px}.btn.on{background:var(--accent);color:#111;border-color:var(--accent);font-weight:600}" ++
            ".tbl-wrap{flex:1;overflow:auto}table{width:100%;border-collapse:collapse}th,td{padding:6px 8px;border-bottom:1px solid var(--border);text-align:left;white-space:nowrap}" ++
            "th{position:sticky;top:0;background:#0f172a;color:var(--muted);font-size:11px;text-transform:uppercase;z-index:2}" ++
            "tr.row{cursor:pointer}tr.row:hover,tr.row.sel{background:#1e293b}tr.row.done{opacity:.55}tr.row.done td.ref{text-decoration:line-through;color:var(--ok)}" ++
            ".tag{padding:1px 6px;border-radius:99px;font-size:10px;font-weight:600}.tag.b{background:#064e3b;color:#6ee7b7}.tag.e{background:#78350f;color:#fde68a}" ++
            "a.lcsc{color:#38bdf8;text-decoration:none}a.lcsc:hover{text-decoration:underline}" ++
            ".right{position:relative;display:flex;flex-direction:column;background:#070c17;min-height:0}" ++
            ".hud{padding:8px 14px;border-bottom:1px solid var(--border);background:#0f172a;font-family:ui-monospace,monospace;font-size:12px;color:#cbd5e1}" ++
            ".svg-box{flex:1;display:flex;align-items:center;justify-content:center;padding:14px;overflow:hidden}" ++
            "svg{width:100%;height:100%;max-height:100%;user-select:none}" ++
            ".part{cursor:pointer}.part rect{fill:#1e293b;stroke:var(--gold);stroke-width:.25;transition:.12s}.part text{fill:#f8fafc;font-size:1.5px;font-family:ui-monospace,monospace;pointer-events:none}" ++
            ".part.done rect{fill:#065f46;stroke:#34d399;opacity:.65}.part.sel rect,.part:hover rect{fill:#b45309;stroke:#fde047;stroke-width:.6}" ++
            "</style></head><body><header>",
    ) catch return IbomError.OutOfMemory;

    html.appendFmt(
        "<div><div class=\"brand\">CapEDA Interactive BOM — {s}</div>" ++
            "<div class=\"meta\">{d:.1}×{d:.1} mm · {d}L · {d} parts ({d} Basic / {d} Ext) · Est. BOM ¥{d:.2}</div></div>" ++
            "<div class=\"prog\"><span id=\"ptxt\">0 / {d} placed</span><div class=\"bar\"><i id=\"pbar\"></i></div>" ++
            "<button class=\"btn\" onclick=\"resetAll()\">Reset</button></div></header>",
        .{
            design.name.asSlice(),
            w,
            h,
            design.layers,
            design.components.length(),
            basic_cnt,
            ext_cnt,
            @as(f64, @floatFromInt(total_cents)) / 100.0,
            design.components.length(),
        },
    ) catch return IbomError.OutOfMemory;

    html.appendSlice(
        "<main><section class=\"left\"><div class=\"toolbar\">" ++
            "<input id=\"q\" placeholder=\"Search RefDes, Value, LCSC, Footprint...\" oninput=\"applyFilter()\">" ++
            "<button class=\"btn on\" data-f=\"all\" onclick=\"setF('all',this)\">All</button>" ++
            "<button class=\"btn\" data-f=\"rem\" onclick=\"setF('rem',this)\">Todo</button>" ++
            "<button class=\"btn\" data-f=\"ext\" onclick=\"setF('ext',this)\">Ext</button></div>" ++
            "<div class=\"tbl-wrap\"><table><thead><tr><th>✓</th><th>Ref</th><th>Value</th><th>Footprint</th><th>LCSC</th><th>Tier</th><th>XY (mm)</th></tr></thead><tbody id=\"tb\">",
    ) catch return IbomError.OutOfMemory;

    // Emit BOM rows
    ci = 0;
    while (ci < design.components.length()) : (ci += 1) {
        if (c := design.components.get(ci)) {
            const rf = design.compRefAt(ci);
            const val = design.compValueAt(ci);
            const fp = design.compFootprintAt(ci);
            const lcsc = design.compLcscAt(ci);
            const tier_cls: []const u8 = if (c.is_basic) "b" else "e";
            const tier_txt: []const u8 = if (c.is_basic) "Basic" else "Ext";
            const tier_key: []const u8 = if (c.is_basic) "basic" else "ext";
            html.appendFmt(
                "<tr class=\"row\" id=\"r-{s}\" data-ref=\"{s}\" data-tier=\"{s}\" data-x=\"{d:.2}\" data-y=\"{d:.2}\" data-rot=\"{d:.0}\" data-lcsc=\"{s}\" onclick=\"sel('{s}')\" onmouseenter=\"hi('{s}')\">",
                .{ rf, rf, tier_key, c.x_mm, c.y_mm, c.rot_deg, lcsc, rf, rf },
            ) catch return IbomError.OutOfMemory;
            html.appendFmt(
                "<td><input type=\"checkbox\" onclick=\"event.stopPropagation();tog('{s}',this.checked)\"></td>" ++
                    "<td class=\"ref\"><b>{s}</b></td><td>",
                .{ rf, rf },
            ) catch return IbomError.OutOfMemory;
            appendEscapedHtml(&html, val)?;
            html.appendSlice("</td><td>") catch return IbomError.OutOfMemory;
            appendEscapedHtml(&html, fp)?;
            html.appendFmt(
                "</td><td><a class=\"lcsc\" target=\"_blank\" rel=\"noopener\" href=\"https://item.szlcsc.com/search.html?k={s}\" onclick=\"event.stopPropagation()\">{s}</a></td>" ++
                    "<td><span class=\"tag {s}\">{s}</span></td><td>{d:.1},{d:.1}</td></tr>",
                .{ lcsc, lcsc, tier_cls, tier_txt, c.x_mm, c.y_mm },
            ) catch return IbomError.OutOfMemory;
        }
    }

    html.appendFmt(
        "</tbody></table></div></section>" ++
            "<section class=\"right\"><div class=\"hud\" id=\"hud\">Hover or click any BOM row or PCB footprint to inspect exact (X, Y, Rot) &amp; LCSC SKU.</div>" ++
            "<div class=\"svg-box\"><svg id=\"pcb\" viewBox=\"{d:.2} {d:.2} {d:.2} {d:.2}\">" ++
            "<rect x=\"{d:.2}\" y=\"{d:.2}\" width=\"{d:.2}\" height=\"{d:.2}\" fill=\"#070c17\"/>",
        .{ vx, vy, vw, vh, vx, vy, vw, vh },
    ) catch return IbomError.OutOfMemory;

    // Emit board outline
    if (design.is_circular) {
        const cx = w / 2.0;
        const cy = h / 2.0;
        const r = if (w < h) w / 2.0 else h / 2.0;
        html.appendFmt(
            "<circle cx=\"{d:.2}\" cy=\"{d:.2}\" r=\"{d:.2}\" fill=\"#064e3b\" stroke=\"#fbbf24\" stroke-width=\"0.45\"/>",
            .{ cx, cy, r },
        ) catch return IbomError.OutOfMemory;
    } else if (design.corner_chamfer_mm > 0.1) {
        const ch = design.corner_chamfer_mm;
        html.appendFmt(
            "<polygon points=\"{d:.2},0 {d:.2},0 {d:.2},{d:.2} {d:.2},{d:.2} {d:.2},{d:.2} {d:.2},{d:.2} 0,{d:.2} 0,{d:.2}\" fill=\"#064e3b\" stroke=\"#fbbf24\" stroke-width=\"0.45\"/>",
            .{ ch, w - ch, w, ch, w, h - ch, w - ch, h, ch, h, h - ch, ch },
        ) catch return IbomError.OutOfMemory;
    } else {
        html.appendFmt(
            "<rect x=\"0\" y=\"0\" width=\"{d:.2}\" height=\"{d:.2}\" rx=\"1.5\" fill=\"#064e3b\" stroke=\"#fbbf24\" stroke-width=\"0.45\"/>",
            .{ w, h },
        ) catch return IbomError.OutOfMemory;
    }

    // Emit interactive PCB component shapes
    ci = 0;
    while (ci < design.components.length()) : (ci += 1) {
        if (c := design.components.get(ci)) {
            const rf = design.compRefAt(ci);
            const val = design.compValueAt(ci);
            const fp = design.compFootprintAt(ci);
            const bw = estimatePkgW(fp, val);
            const bh = estimatePkgH(fp, val);
            html.appendFmt(
                "<g class=\"part\" id=\"p-{s}\" transform=\"translate({d:.2},{d:.2}) rotate({d:.0})\" onclick=\"sel('{s}',true)\" onmouseenter=\"hi('{s}')\">" ++
                    "<rect x=\"{d:.2}\" y=\"{d:.2}\" width=\"{d:.2}\" height=\"{d:.2}\" rx=\"0.25\"/>" ++
                    "<text x=\"0\" y=\"0.5\" text-anchor=\"middle\">{s}</text></g>",
                .{ rf, c.x_mm, c.y_mm, c.rot_deg, rf, rf, -bw / 2.0, -bh / 2.0, bw, bh, rf },
            ) catch return IbomError.OutOfMemory;
        }
    }

    html.appendSlice(
        "<g id=\"ret\" style=\"display:none;pointer-events:none\">" ++
            "<circle id=\"rc\" cx=\"0\" cy=\"0\" r=\"3.2\" fill=\"none\" stroke=\"#fde047\" stroke-width=\"0.45\" stroke-dasharray=\"1,0.7\"/>" ++
            "<line id=\"rx\" x1=\"-5\" y1=\"0\" x2=\"5\" y2=\"0\" stroke=\"#fde047\" stroke-width=\"0.25\"/>" ++
            "<line id=\"ry\" x1=\"0\" y1=\"-5\" x2=\"0\" y2=\"5\" stroke=\"#fde047\" stroke-width=\"0.25\"/>" ++
            "</g></svg></div></section></main><script>" ++
            "const KEY='capeda_ibom_'+document.title;let F='all',done=new Set(JSON.parse(localStorage.getItem(KEY)||'[]'));" ++
            "function sync(){const rows=[...document.querySelectorAll('tr.row')];rows.forEach(r=>{const k=r.dataset.ref,d=done.has(k);r.classList.toggle('done',d);r.querySelector('input').checked=d;const p=document.getElementById('p-'+k);if(p)p.classList.toggle('done',d);});" ++
            "const n=rows.length,c=done.size;document.getElementById('ptxt').textContent=c+' / '+n+' placed';document.getElementById('pbar').style.width=(n?Math.round(c*100/n):0)+'%';localStorage.setItem(KEY,JSON.stringify([...done]));applyFilter();}" ++
            "function tog(k,v){if(v)done.add(k);else done.delete(k);sync();}" ++
            "function resetAll(){done.clear();sync();}" ++
            "function setF(f,el){F=f;document.querySelectorAll('.toolbar .btn').forEach(b=>b.classList.toggle('on',b===el));applyFilter();}" ++
            "function applyFilter(){const q=(document.getElementById('q').value||'').toLowerCase();document.querySelectorAll('tr.row').forEach(r=>{const okQ=!q||r.textContent.toLowerCase().includes(q);const okF=F==='all'||(F==='rem'&&!done.has(r.dataset.ref))||(F==='ext'&&r.dataset.tier==='ext');r.style.display=(okQ&&okF)?'':'none';});}" ++
            "function hi(k){document.querySelectorAll('.sel').forEach(e=>e.classList.remove('sel'));const r=document.getElementById('r-'+k),p=document.getElementById('p-'+k);if(r)r.classList.add('sel');if(p)p.classList.add('sel');" ++
            "if(r){const x=+r.dataset.x,y=+r.dataset.y,g=document.getElementById('ret');g.style.display='';g.setAttribute('transform','translate('+x+','+y+')');" ++
            "document.getElementById('hud').textContent='Selected: '+k+' | LCSC '+r.dataset.lcsc+' | Pos ('+x.toFixed(2)+', '+y.toFixed(2)+') mm | Rot '+r.dataset.rot+' deg | '+(done.has(k)?'PLACED':'TODO');}}" ++
            "function sel(k,scrollRow){hi(k);if(scrollRow){const r=document.getElementById('r-'+k);if(r)r.scrollIntoView({block:'center',behavior:'smooth'});}}" ++
            "sync();</script></body></html>",
    ) catch return IbomError.OutOfMemory;

    return IbomReport{
        board_name: bname,
        html: html,
        component_count: @intCast(design.components.length()),
        basic_count: basic_cnt,
        extended_count: ext_cnt,
        total_cost_cny_cents: total_cents,
        width_mm: w,
        height_mm: h,
        is_circular: design.is_circular,
    };
}

pub fn generateCedaIbom(alloc: std.mem.Allocator, dsl_text: []const u8): IbomReport!IbomError {
    let design = parseCircuitDsl(alloc, dsl_text) catch return IbomError.DslError;
    defer design.~init();
    return generateDesignIbom(alloc, &design);
}
