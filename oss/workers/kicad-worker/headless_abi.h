// oss/workers/kicad-worker/headless_abi.h
// License: GPL-3.0-or-later (Isolated OS Worker Process Boundary)
// C ABI contract between the standalone CapEDA KiCad Headless Worker process
// and the stripped libkicad_headless.so (NO wxWidgets GUI, NO OpenCASCADE 3D).
// Managed by Capdux Container Dux supervisor over Unix Domain Socket IPC.

#ifndef CAPEDA_KICAD_HEADLESS_ABI_H
#define CAPEDA_KICAD_HEADLESS_ABI_H

#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct capeda_kicad_ctx capeda_kicad_ctx_t;

typedef enum {
    CAPEDA_OK = 0,
    CAPEDA_ERR_INVALID_ARG = -1,
    CAPEDA_ERR_IO = -2,
    CAPEDA_ERR_PARSE = -3,
    CAPEDA_ERR_ERC_FAILED = -4,
    CAPEDA_ERR_DRC_FAILED = -5,
    CAPEDA_ERR_OOM = -6
} capeda_status_t;

capeda_kicad_ctx_t* capeda_kicad_create(void);
void capeda_kicad_destroy(capeda_kicad_ctx_t* ctx);

capeda_status_t capeda_kicad_run_erc(
    capeda_kicad_ctx_t* ctx,
    const char* sch_path,
    char* json_out,
    size_t json_cap,
    size_t* json_len_out
);

capeda_status_t capeda_kicad_run_drc(
    capeda_kicad_ctx_t* ctx,
    const char* pcb_path,
    char* json_out,
    size_t json_cap,
    size_t* json_len_out
);

capeda_status_t capeda_kicad_export_gerbers(
    capeda_kicad_ctx_t* ctx,
    const char* pcb_path,
    const char* out_dir
);

#ifdef __cplusplus
}
#endif

#endif // CAPEDA_KICAD_HEADLESS_ABI_H
