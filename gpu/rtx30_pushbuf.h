#ifndef RTX30_PUSHBUF_H
#define RTX30_PUSHBUF_H

/*
 * Ampere command stream encoding (channel class C56F).
 * Field layout follows clc56f.h from NVIDIA/open-gpu-kernel-modules.
 * Encoding only: nothing here talks to hardware.
 */
#include <stddef.h>
#include <stdint.h>

#define RTX30_CLASS_COMPUTE_A 0xC6C0u /* AMPERE_COMPUTE_A */

typedef struct rtx30_pushbuf {
    uint32_t *words;
    size_t capacity, count;
} rtx30_pushbuf;

/* All functions return 0 on success, -1 on bad arguments or lack of space. */
int rtx30_push_methods(rtx30_pushbuf *pb, uint32_t subchannel, uint32_t method,
                       const uint32_t *data, uint32_t n);
int rtx30_push_set_object(rtx30_pushbuf *pb, uint32_t subchannel, uint16_t cls);
/* GPU writes a 32-bit payload to gpu_va once preceding work is idle. */
int rtx30_push_sem_release(rtx30_pushbuf *pb, uint64_t gpu_va, uint32_t payload);

/* ------------------------------------------------------------------ */
/* QMD (Queue Method Descriptor) - Compute launch descriptor          */
/* ------------------------------------------------------------------ */
/* QMD format for AMPERE_COMPUTE_A (class C6C0).
 * Submitted via METHOD_QMD (0x2c0) on subchannel 0.
 * The QMD is 64 bytes (16 dwords) passed as inline data. */
#define RTX30_QMD_SIZE_DWORDS        16u
#define RTX30_METHOD_QMD             0x2c0u

/* QMD dword layout (from clc56f.h / open-gpu-kernel-modules) */
typedef struct rtx30_qmd {
    uint32_t grid_dim_x;       /* DW0: gridDim.x */
    uint32_t grid_dim_y;       /* DW1: gridDim.y */
    uint32_t grid_dim_z;       /* DW2: gridDim.z */
    uint32_t block_dim_x;      /* DW3: blockDim.x */
    uint32_t block_dim_y;      /* DW4: blockDim.y */
    uint32_t block_dim_z;      /* DW5: blockDim.z */
    uint32_t reserved0[2];     /* DW6-7: reserved */
    uint64_t shader_addr;      /* DW8-9: kernel entry point (GPU VA) */
    uint64_t param_addr;       /* DW10-11: parameter buffer (GPU VA) */
    uint32_t param_size;       /* DW12: parameter size in bytes */
    uint32_t shared_mem_size;  /* DW13: dynamic shared memory per block (bytes) */
    uint32_t local_mem_size;   /* DW14: local memory per thread (bytes) */
    uint32_t flags;            /* DW15: launch flags */
} rtx30_qmd;

/* QMD flags (DW15) */
#define RTX30_QMD_FLAG_COOPERATIVE   (1u << 0)  /* cooperative launch */
#define RTX30_QMD_FLAG_PROFILE       (1u << 1)  /* enable profiling */
#define RTX30_QMD_FLAG_DEBUG         (1u << 2)  /* debug mode */

/* Encode a QMD into 16 dwords for inline method submission. */
int rtx30_qmd_encode(const rtx30_qmd *qmd, uint32_t *out_dwords);

/* Push a compute launch QMD to the pushbuffer (subchannel 0, METHOD_QMD). */
int rtx30_push_compute_launch(rtx30_pushbuf *pb, const rtx30_qmd *qmd);

/* ------------------------------------------------------------------ */
/* Prebuilt preamble for compute channel setup                        */
/* ------------------------------------------------------------------ */
/* Standard preamble dwords for a compute channel:
 * 1. SET_OBJECT (subch 0, class AMPERE_COMPUTE_A)
 * 2. BIND_CHANNEL (subch 0, method 0x208) - bind to runlist
 * 3. SET_RESOURCE_BINDINGS (subch 0, method 0x310) - optional
 *
 * These can be pushed as a block to initialize a fresh channel. */
int rtx30_push_compute_preamble(rtx30_pushbuf *pb, uint32_t runlist_id);

/* ------------------------------------------------------------------ */
/* GPFIFO ring of 8-byte entries, each pointing at a pushbuffer segment. */
/* ------------------------------------------------------------------ */
typedef struct rtx30_gpfifo {
    uint64_t *entries;
    uint32_t size;            /* power of two */
    uint32_t put;
} rtx30_gpfifo;

/* gp_get is the consumer index last reported by the GPU. */
int rtx30_gpfifo_push(rtx30_gpfifo *q, uint32_t gp_get,
                      uint64_t pushbuf_va, uint32_t dwords);
#endif
