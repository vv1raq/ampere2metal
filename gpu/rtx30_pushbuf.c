#include "rtx30_pushbuf.h"

#define SEC_OP_INC_METHOD 1u
#define METHOD_SEM_ADDR_LO 0x5cu /* followed by ADDR_HI, PAYLOAD_LO/HI, EXECUTE */
#define SEM_RELEASE        0x1u
#define SEM_RELEASE_WFI    (1u << 20)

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
    return rtx30_push_methods(pb, subchannel, 0, &data, 1);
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
