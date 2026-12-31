#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../gpu/rtx30_pushbuf.h"

int main(void)
{
    /* Test QMD encoding */
    rtx30_qmd qmd = {
        .grid_dim_x = 16,
        .grid_dim_y = 1,
        .grid_dim_z = 1,
        .block_dim_x = 256,
        .block_dim_y = 1,
        .block_dim_z = 1,
        .reserved0 = {0, 0},
        .shader_addr = 0x100000000ull,  /* 4GB GPU VA */
        .param_addr = 0x200000000ull,   /* 8GB GPU VA */
        .param_size = 256,
        .shared_mem_size = 4096,
        .local_mem_size = 512,
        .flags = RTX30_QMD_FLAG_PROFILE
    };

    uint32_t dwords[RTX30_QMD_SIZE_DWORDS];
    assert(rtx30_qmd_encode(&qmd, dwords) == 0);

    assert(dwords[0] == 16);    /* grid_dim_x */
    assert(dwords[1] == 1);     /* grid_dim_y */
    assert(dwords[2] == 1);     /* grid_dim_z */
    assert(dwords[3] == 256);   /* block_dim_x */
    assert(dwords[4] == 1);     /* block_dim_y */
    assert(dwords[5] == 1);     /* block_dim_z */
    assert(dwords[6] == 0);     /* reserved */
    assert(dwords[7] == 0);     /* reserved */
    assert(dwords[8] == 0x00000000);  /* shader_addr low */
    assert(dwords[9] == 0x00000001);  /* shader_addr high */
    assert(dwords[10] == 0x00000000); /* param_addr low */
    assert(dwords[11] == 0x00000002); /* param_addr high */
    assert(dwords[12] == 256);        /* param_size */
    assert(dwords[13] == 4096);       /* shared_mem_size */
    assert(dwords[14] == 512);        /* local_mem_size */
    assert(dwords[15] == RTX30_QMD_FLAG_PROFILE); /* flags */

    /* Test push_compute_preamble */
    uint32_t words[64];
    rtx30_pushbuf pb = { words, 64, 0 };
    assert(rtx30_push_compute_preamble(&pb, 5) == 0);

    /* Verify SET_OBJECT (method 0x0, subch 0, 1 dword) */
    assert((words[0] & 0xE0000000) == 0x20000000); /* SEC_OP_INC_METHOD */
    assert((words[0] >> 16 & 0x1FFF) == 1);        /* n = 1 */
    assert((words[0] >> 13 & 0x7) == 0);           /* subchannel = 0 */
    assert((words[0] & 0x1FFF) == 0);              /* method >> 2 = 0 */
    assert(words[1] == RTX30_CLASS_COMPUTE_A);     /* class C6C0 */

    /* Verify BIND_CHANNEL (method 0x208, subch 0, 2 dwords) */
    assert((words[2] & 0xE0000000) == 0x20000000); /* SEC_OP_INC_METHOD */
    assert((words[2] >> 16 & 0x1FFF) == 2);        /* n = 2 */
    assert((words[2] >> 13 & 0x7) == 0);           /* subchannel = 0 */
    assert((words[2] & 0x1FFF) == 0x208 >> 2);     /* method = 0x208 */
    assert(words[3] == 5);                         /* runlist_id */
    assert(words[4] == 0);                         /* reserved */

    /* Verify SET_RESOURCE_BINDINGS (method 0x310, subch 0, 1 dword) */
    assert((words[5] & 0xE0000000) == 0x20000000); /* SEC_OP_INC_METHOD */
    assert((words[5] >> 16 & 0x1FFF) == 1);        /* n = 1 */
    assert((words[5] >> 13 & 0x7) == 0);           /* subchannel = 0 */
    assert((words[5] & 0x1FFF) == 0x310 >> 2);     /* method = 0x310 */
    assert(words[6] == 0);                         /* binding table addr = 0 */

    printf("QMD tests: OK\n");
    return 0;
}