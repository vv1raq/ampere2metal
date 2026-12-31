#include "rtx30_pushbuf.h"

#define SEC_OP_INC_METHOD 1u
#define METHOD_SEM_ADDR_LO 0x5cu /* followed by ADDR_HI, PAYLOAD_LO/HI, EXECUTE */
#define SEM_RELEASE        0x1u
#define SEM_RELEASE_WFI    (1u << 20)

/* Method addresses for AMPERE_COMPUTE_A (class C6C0) */
#define METHOD_SET_OBJECT          0x000u  /* SET_OBJECT on subchannel */
#define METHOD_QMD                 0x2c0u  /* Queue Method Descriptor (compute launch) */
#define METHOD_BIND_CHANNEL        0x208u  /* Bind channel to runlist */
#define METHOD_SET_RESOURCE_BINDINGS 0x310u /* Set resource bindings */

int rtx30_push_methods(rtx30_pushbuf *pb, uint32_t subchannel, uint32_t method,
                       const uint32_t *data, uint32_t n)
{
    uint32_t i;
    if (!pb || !data || !n || n > 0x1fffu || subchannel > 7u ||
        (method & 3u) || (method >> 2) > 0xfffu || ((method >> 2) + n - 1u) > 0xfffu)
        return -1;
    if (pb->count > pb->capacity || (size_t)n + 1u > pb->capacity - pb->count)
        return -1;
    pb->words[pb->count++] = (SEC_OP_INC_METHOD << 29) | (n << 16) |
                             (subchannel << 13) | (method >> 2);
    for (i = 0; i < n; i++)
        pb->words[pb->count++] = data[i];
    return 0;
}

int rtx30_push_set_object(rtx30_pushbuf *pb, uint32_t subchannel, uint16_t cls)
{
    uint32_t data = cls;
    return rtx30_push_methods(pb, subchannel, METHOD_SET_OBJECT, &data, 1);
}

int rtx30_push_sem_release(rtx30_pushbuf *pb, uint64_t gpu_va, uint32_t payload)
{
    uint32_t d[5];
    if ((gpu_va & 3u) || (gpu_va >> 40))
        return -1;
    d[0] = (uint32_t)gpu_va;
    d[1] = (uint32_t)(gpu_va >> 32);
    d[2] = payload;
    d[3] = 0;
    d[4] = SEM_RELEASE | SEM_RELEASE_WFI;
    return rtx30_push_methods(pb, 0, METHOD_SEM_ADDR_LO, d, 5);
}

/* ------------------------------------------------------------------ */
/* QMD Encoding                                                       */
/* ------------------------------------------------------------------ */

int rtx30_qmd_encode(const rtx30_qmd *qmd, uint32_t *out_dwords)
{
    if (!qmd || !out_dwords)
        return -1;

    /* QMD is 16 dwords (64 bytes) */
    out_dwords[0]  = qmd->grid_dim_x;
    out_dwords[1]  = qmd->grid_dim_y;
    out_dwords[2]  = qmd->grid_dim_z;
    out_dwords[3]  = qmd->block_dim_x;
    out_dwords[4]  = qmd->block_dim_y;
    out_dwords[5]  = qmd->block_dim_z;
    out_dwords[6]  = qmd->reserved0[0];
    out_dwords[7]  = qmd->reserved0[1];
    out_dwords[8]  = (uint32_t)qmd->shader_addr;
    out_dwords[9]  = (uint32_t)(qmd->shader_addr >> 32);
    out_dwords[10] = (uint32_t)qmd->param_addr;
    out_dwords[11] = (uint32_t)(qmd->param_addr >> 32);
    out_dwords[12] = qmd->param_size;
    out_dwords[13] = qmd->shared_mem_size;
    out_dwords[14] = qmd->local_mem_size;
    out_dwords[15] = qmd->flags;
    return 0;
}

int rtx30_push_compute_launch(rtx30_pushbuf *pb, const rtx30_qmd *qmd)
{
    uint32_t qmd_dwords[RTX30_QMD_SIZE_DWORDS];
    int rc;

    if (!pb || !qmd)
        return -1;

    rc = rtx30_qmd_encode(qmd, qmd_dwords);
    if (rc)
        return rc;

    /* Submit QMD via METHOD_QMD on subchannel 0 */
    return rtx30_push_methods(pb, 0, METHOD_QMD, qmd_dwords, RTX30_QMD_SIZE_DWORDS);
}

/* ------------------------------------------------------------------ */
/* Prebuilt compute channel preamble                                  */
/* ------------------------------------------------------------------ */

int rtx30_push_compute_preamble(rtx30_pushbuf *pb, uint32_t runlist_id)
{
    uint32_t bind_data[2];
    int rc;

    if (!pb)
        return -1;

    /* 1. SET_OBJECT on subchannel 0: bind AMPERE_COMPUTE_A class */
    rc = rtx30_push_set_object(pb, 0, RTX30_CLASS_COMPUTE_A);
    if (rc)
        return rc;

    /* 2. BIND_CHANNEL on subchannel 0: associate with runlist
     * Method 0x208 takes 2 dwords: [runlist_id, reserved] */
    bind_data[0] = runlist_id;
    bind_data[1] = 0;
    rc = rtx30_push_methods(pb, 0, METHOD_BIND_CHANNEL, bind_data, 2);
    if (rc)
        return rc;

    /* 3. SET_RESOURCE_BINDINGS on subchannel 0 (optional, typically 0 for compute)
     * Method 0x310 takes 1 dword: binding table address (0 = none) */
    return rtx30_push_methods(pb, 0, METHOD_SET_RESOURCE_BINDINGS, &(uint32_t){0}, 1);
}

/* ------------------------------------------------------------------ */
/* GPFIFO ring                                                        */
/* ------------------------------------------------------------------ */

int rtx30_gpfifo_push(rtx30_gpfifo *q, uint32_t gp_get,
                      uint64_t pushbuf_va, uint32_t dwords)
{
    uint32_t next;
    if (!q || !q->entries || q->size < 2u || (q->size & (q->size - 1u)) ||
        q->put >= q->size || gp_get >= q->size ||
        (pushbuf_va & 3u) || (pushbuf_va >> 40) || !dwords || dwords > 0x1fffffu)
        return -1;
    next = (q->put + 1u) & (q->size - 1u);
    if (next == gp_get)
        return -1; /* full */
    q->entries[q->put] = (uint64_t)(uint32_t)pushbuf_va |
        ((uint64_t)((uint32_t)(pushbuf_va >> 32) | (dwords << 10)) << 32);
    q->put = next;
    return 0;
}
