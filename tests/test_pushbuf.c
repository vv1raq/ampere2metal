#include <assert.h>
#include <stdio.h>
#include "../gpu/rtx30_pushbuf.h"

int main(void)
{
    uint32_t words[8];
    uint64_t ring[4];
    rtx30_pushbuf pb = { words, 8, 0 };
    rtx30_gpfifo q = { ring, 4, 0 };

    assert(!rtx30_push_set_object(&pb, 1, RTX30_CLASS_COMPUTE_A));
    assert(words[0] == 0x20012000u && words[1] == 0xC6C0u);
    assert(!rtx30_push_sem_release(&pb, 0x1234567890ull, 42));
    assert(words[2] == 0x20050017u && words[3] == 0x34567890u && words[4] == 0x12u);
    assert(words[5] == 42 && words[6] == 0 && words[7] == 0x00100001u);
    assert(rtx30_push_set_object(&pb, 1, 1) == -1 && pb.count == 8);
    assert(rtx30_push_sem_release(&pb, 2, 0) == -1);

    assert(!rtx30_gpfifo_push(&q, 0, 0x1234567890ull, 8));
    assert(ring[0] == ((0x2012ull << 32) | 0x34567890u));
    assert(!rtx30_gpfifo_push(&q, 0, 0x1000, 1));
    assert(!rtx30_gpfifo_push(&q, 0, 0x1000, 1));
    assert(rtx30_gpfifo_push(&q, 0, 0x1000, 1) == -1);
    assert(!rtx30_gpfifo_push(&q, 1, 0x1000, 1) && q.put == 0);

    puts("pushbuf tests: OK");
    return 0;
}
