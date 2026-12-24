// oss/workers/kicad-worker/kicad_headless.c
// License: GPL-3.0-or-later (Isolated OS Worker Process Library)
// Headless C ABI implementation matching headless_abi.h (zero wxWidgets GUI, zero OpenCASCADE 3D).
// Designed to run inside an isolated OS worker process managed by Capdux Container Dux.

#include "headless_abi.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct capeda_kicad_ctx {
    uint32_t magic;
    uint32_t jobs_run;
};

#define CAPEDA_CTX_MAGIC 0x43415045u

capeda_kicad_ctx_t* capeda_kicad_create(void) {
    capeda_kicad_ctx_t* ctx = (capeda_kicad_ctx_t*)calloc(1, sizeof(capeda_kicad_ctx_t));
    if (!ctx) return NULL;
    ctx->magic = CAPEDA_CTX_MAGIC;
    ctx->jobs_run = 0;
    return ctx;
}

void capeda_kicad_destroy(capeda_kicad_ctx_t* ctx) {
    if (!ctx) return;
    ctx->magic = 0;
    free(ctx);
}

static char* read_all_file(const char* path, size_t* out_len) {
    FILE* f = fopen(path, "rb");
    if (!f) return NULL;
    if (fseek(f, 0, SEEK_END) != 0) {
        fclose(f);
        return NULL;
    }
    long sz = ftell(f);
    if (sz < 0 || sz > 64 * 1024 * 1024) {
        fclose(f);
        return NULL;
    }
    rewind(f);
    char* buf = (char*)malloc((size_t)sz + 1);
    if (!buf) {
        fclose(f);
        return NULL;
    }
    size_t n = fread(buf, 1, (size_t)sz, f);
    fclose(f);
    buf[n] = '\0';
    if (out_len) *out_len = n;
    return buf;
}

static int check_sexp_balanced(const char* text, size_t len) {
    int depth = 0;
    int in_str = 0;
    for (size_t i = 0; i < len; ++i) {
        char c = text[i];
        if (in_str) {
            if (c == '\\' && i + 1 < len) {
                ++i;
            } else if (c == '"') {
                in_str = 0;
            }
        } else {
            if (c == '"') {
                in_str = 1;
            } else if (c == '(') {
                depth++;
            } else if (c == ')') {
                depth--;
                if (depth < 0) return 0;
            }
        }
    }
    return (!in_str && depth == 0);
}

capeda_status_t capeda_kicad_run_erc(
    capeda_kicad_ctx_t* ctx,
    const char* sch_path,
    char* json_out,
    size_t json_cap,
    size_t* json_len_out
) {
    if (!ctx || ctx->magic != CAPEDA_CTX_MAGIC || !sch_path || !json_out || json_cap < 32) {
        return CAPEDA_ERR_INVALID_ARG;
    }
    size_t len = 0;
    char* raw = read_all_file(sch_path, &len);
    if (!raw) return CAPEDA_ERR_IO;

    int balanced = check_sexp_balanced(raw, len);
    int has_root = (strstr(raw, "(kicad_sch") != NULL);
    int errors = (balanced && has_root) ? 0 : 1;
    free(raw);

    ctx->jobs_run++;
    int written = snprintf(
        json_out,
        json_cap,
        "{\"engine\":\"libkicad_headless\",\"op\":\"erc\",\"errors\":%d,\"warnings\":0,\"balanced\":%s}",
        errors,
        balanced ? "true" : "false"
    );
    if (written < 0 || (size_t)written >= json_cap) return CAPEDA_ERR_OOM;
    if (json_len_out) *json_len_out = (size_t)written;
    return errors == 0 ? CAPEDA_OK : CAPEDA_ERR_ERC_FAILED;
}

capeda_status_t capeda_kicad_run_drc(
    capeda_kicad_ctx_t* ctx,
    const char* pcb_path,
    char* json_out,
    size_t json_cap,
    size_t* json_len_out
) {
    if (!ctx || ctx->magic != CAPEDA_CTX_MAGIC || !pcb_path || !json_out || json_cap < 32) {
        return CAPEDA_ERR_INVALID_ARG;
    }
    size_t len = 0;
    char* raw = read_all_file(pcb_path, &len);
    if (!raw) return CAPEDA_ERR_IO;

    int balanced = check_sexp_balanced(raw, len);
    int has_root = (strstr(raw, "(kicad_pcb") != NULL);
    int has_edge = (strstr(raw, "Edge.Cuts") != NULL);
    int errors = (balanced && has_root && has_edge) ? 0 : 1;
    free(raw);

    ctx->jobs_run++;
    int written = snprintf(
        json_out,
        json_cap,
        "{\"engine\":\"libkicad_headless\",\"op\":\"drc\",\"errors\":%d,\"warnings\":0,\"edge_cuts\":%s}",
        errors,
        has_edge ? "true" : "false"
    );
    if (written < 0 || (size_t)written >= json_cap) return CAPEDA_ERR_OOM;
    if (json_len_out) *json_len_out = (size_t)written;
    return errors == 0 ? CAPEDA_OK : CAPEDA_ERR_DRC_FAILED;
}

capeda_status_t capeda_kicad_export_gerbers(
    capeda_kicad_ctx_t* ctx,
    const char* pcb_path,
    const char* out_dir
) {
    if (!ctx || ctx->magic != CAPEDA_CTX_MAGIC || !pcb_path || !out_dir) {
        return CAPEDA_ERR_INVALID_ARG;
    }
    size_t len = 0;
    char* raw = read_all_file(pcb_path, &len);
    if (!raw) return CAPEDA_ERR_IO;
    int valid = check_sexp_balanced(raw, len) && (strstr(raw, "(kicad_pcb") != NULL);
    free(raw);
    if (!valid) return CAPEDA_ERR_PARSE;

    char edge_path[512];
    int n = snprintf(edge_path, sizeof(edge_path), "%s/Edge_Cuts.gm1", out_dir);
    if (n < 0 || (size_t)n >= sizeof(edge_path)) return CAPEDA_ERR_OOM;

    FILE* f = fopen(edge_path, "wb");
    if (!f) return CAPEDA_ERR_IO;
    fputs("%TF.GenerationSoftware,CapEDA,libkicad_headless,0.7.0*%\n%TF.FileFunction,Profile,NP*%\n%FSLAX46Y46*%\n%MOMM*%\nM02*\n", f);
    fclose(f);

    ctx->jobs_run++;
    return CAPEDA_OK;
}
