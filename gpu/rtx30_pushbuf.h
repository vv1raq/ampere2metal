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

/* GPFIFO ring of 8-byte entries, each pointing at a pushbuffer segment. */
typedef struct rtx30_gpfifo {
    uint64_t *entries;
    uint32_t size;            /* power of two */
    uint32_t put;
} rtx30_gpfifo;

/* gp_get is the consumer index last reported by the GPU. */
int rtx30_gpfifo_push(rtx30_gpfifo *q, uint32_t gp_get,
                      uint64_t pushbuf_va, uint32_t dwords);
#endif
