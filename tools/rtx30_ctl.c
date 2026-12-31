/*
 * rtx30_ctl - minimal user-space client for RTX30MetalDriver IOUserClient.
 *
 * Build (macOS):
 *   clang -Wall -Wextra -O2 -framework IOKit -framework CoreFoundation \
 *     -o build/rtx30_ctl tools/rtx30_ctl.c
 *
 * Usage:
 *   ./build/rtx30_ctl status
 *   ./build/rtx30_ctl info
 *   ./build/rtx30_ctl bars
 *   ./build/rtx30_ctl chip
 *   ./build/rtx30_ctl vbios <file>
 *   ./build/rtx30_ctl read <hex_offset>
 *   (run with sudo: the driver accepts administrators only)
 *
 * write, vram-test and dma-test need boot-arg rtx30_write=1. A wrong MMIO
 * write can hang the GPU or panic the machine.
 */

#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/IOKitLib.h>
#include <mach/mach.h>
#include <mach/mach_error.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <stdlib.h>

#include "../driver/RTX30UserClientShared.h"

static void usage(const char *argv0) {
    fprintf(stderr,
            "Usage: %s <status|info|bars|chip|vbios|read|write|vram-test|dma-test|cfg32|gsp-boot|channel-create|channel-submit|channel-wait|channel-destroy|gpu-reset|read-thermal|gr-init> [args]\n"
            "\n"
            "Commands:\n"
            "  chip          Chipset, VRAM size, timer, VBIOS\n"
            "  vbios <file>  Dump VBIOS to a file\n"
            "  status        Show driver status\n"
            "  info          Show PCI device identity\n"
            "  bars          Show BAR descriptors (0-%d)\n"
            "  read <off>    Read allowlisted BAR0 register (hex offset, e.g. 0x0)\n"
            "  cfg32 <off>   Read PCI config dword (4-byte aligned, 0x00-0xFC)\n"
            "  gsp-boot <ms> Boot GSP-RM firmware (timeout in ms)\n"
            "  channel-create <engine>  Create a command channel on engine\n"
            "  channel-submit <chan> <gp_get> <pushbuf_va> <dwords>  Submit pushbuffer\n"
            "  channel-wait <chan> <ms> Wait for channel idle\n"
            "  channel-destroy <chan>  Destroy a command channel\n"
            "  gpu-reset <mask> <assert>  Reset GPU engine (assert=0/1)\n"
            "  read-thermal  Read GPU thermal sensor\n"
            "  gr-init       Initialize GR/compute engine\n"
            "\n"
            "write, vram-test and dma-test need boot-arg rtx30_write=1. A wrong MMIO\n"
            "write can hang the GPU or panic the machine.\n",
            argv0, RTX30_MAX_BARS - 1);
}

static io_connect_t open_driver(void) {
    io_service_t service = IOServiceGetMatchingService(kIOMainPortDefault,
                                                       IOServiceMatching(RTX30_DRIVER_NAME));
    if (service == IO_OBJECT_NULL) {
        fprintf(stderr, "error: service '%s' not found (driver not loaded or no matching device)\n",
                RTX30_DRIVER_NAME);
        return IO_OBJECT_NULL;
    }

    io_connect_t conn = IO_OBJECT_NULL;
    kern_return_t kr = IOServiceOpen(service, mach_task_self(), 0, &conn);
    IOObjectRelease(service);

    if (kr != KERN_SUCCESS) {
        fprintf(stderr, "error: IOServiceOpen failed: 0x%x (%s)\n", kr, mach_error_string(kr));
        return IO_OBJECT_NULL;
    }
    return conn;
}

static int call_out(io_connect_t conn, uint32_t sel, const uint64_t *scalar,
                    void *out, size_t size) {
    size_t outSize = size;
    kern_return_t kr = IOConnectCallMethod(conn, sel, scalar, scalar ? 1 : 0,
                                           NULL, 0, NULL, NULL, out, &outSize);
    if (kr != KERN_SUCCESS) {
        fprintf(stderr, "error: method %u failed: 0x%x (%s)\n", sel, kr, mach_error_string(kr));
        return 1;
    }
    return 0;
}

static int cmd_status(io_connect_t conn) {
    RTX30DriverStatus st;
    if (call_out(conn, kRTX30UCGetStatus, NULL, &st, sizeof(st))) return 1;
    printf("version %s, abi %u, BAR0 0x%llx, clients %u, write %u, gfw %u\n", st.version, st.abi_version,
           (unsigned long long)st.bar0_length, st.num_clients, st.write_enabled, st.gfw_ready);
    return 0;
}

static int cmd_info(io_connect_t conn) {
    RTX30DeviceInfo i;
    if (call_out(conn, kRTX30UCGetDeviceInfo, NULL, &i, sizeof(i))) return 1;
    printf("%s\n%04x:%04x subsystem %04x:%04x rev %02x at %02x:%02x.%x\n", i.name,
           i.vendor_id, i.device_id, i.subsystem_vendor_id, i.subsystem_device_id,
           i.revision_id, i.bus, i.device, i.function);
    return 0;
}

static int cmd_bars(io_connect_t conn) {
    for (uint64_t n = 0; n < RTX30_MAX_BARS; n++) {
        RTX30BarInfo bar;
        if (call_out(conn, kRTX30UCGetBarInfo, &n, &bar, sizeof(bar))) return 1;
        if (bar.present)
            printf("BAR%u: base=0x%llx size=0x%llx\n", bar.index,
                   (unsigned long long)bar.base, (unsigned long long)bar.size);
    }
    return 0;
}

static int cmd_chip(io_connect_t conn) {
    RTX30ChipInfo c;
    if (call_out(conn, kRTX30UCGetChipInfo, NULL, &c, sizeof(c))) return 1;
    printf("%s (0x%03x) rev %02x, BOOT_0 %08x\n", c.chip_name, c.chipset, c.revision, c.boot0);
    printf("VRAM   %llu MB\n", (unsigned long long)(c.vram_bytes >> 20));
    printf("PTIMER %llu ns\n", (unsigned long long)c.ptimer_ns);
    printf("VBIOS  %u bytes, %u images\n", c.vbios_size, c.vbios_images);
    return 0;
}

static int cmd_vbios(io_connect_t conn, const char *path) {
    if (!path) { fprintf(stderr, "error: vbios requires an output file\n"); return 2; }
    RTX30VbiosChunk chunk;
    uint64_t offset = 0;
    FILE *f = NULL;
    do {
        if (call_out(conn, kRTX30UCReadVbios, &offset, &chunk, sizeof(chunk)) ||
            !chunk.length || chunk.length > RTX30_VBIOS_CHUNK) goto fail;
        if (!f && !(f = fopen(path, "wb"))) { perror(path); return 1; }
        if (fwrite(chunk.data, 1, chunk.length, f) != chunk.length) goto fail;
        offset += chunk.length;
    } while (offset < chunk.total);
    if (fclose(f)) { perror(path); return 1; }
    printf("saved %llu bytes to %s\n", (unsigned long long)offset, path);
    return 0;
fail:
    if (f) fclose(f);
    fprintf(stderr, "error: VBIOS dump failed\n");
    return 1;
}

static int cmd_write(io_connect_t conn, const char *off, const char *val) {
    if (!off || !val) { fprintf(stderr, "error: write <offset> <value>\n"); return 2; }
    char *e1 = NULL, *e2 = NULL;
    unsigned long long o = strtoull(off, &e1, 0), v = strtoull(val, &e2, 0);
    if (!*off || !*val || *e1 || *e2 || o > 0xffffffffULL || v > 0xffffffffULL) {
        fprintf(stderr, "error: invalid number\n");
        return 2;
    }
    RTX30RegValue in = { (uint32_t)o, (uint32_t)v };
    kern_return_t kr = IOConnectCallStructMethod(conn, kRTX30UCWriteReg32,
                                                 &in, sizeof(in), NULL, NULL);
    if (kr != KERN_SUCCESS) {
        fprintf(stderr, "error: write failed: 0x%x (%s)\n", kr, mach_error_string(kr));
        return 1;
    }
    return 0;
}

static int cmd_vramtest(io_connect_t conn) {
    uint64_t size = 0x10000, addr = 0;
    uint32_t count = 1;
    kern_return_t kr = IOConnectCallScalarMethod(conn, kRTX30UCVramAlloc, &size, 1, &addr, &count);
    if (kr != KERN_SUCCESS) {
        fprintf(stderr, "error: VRAM alloc: %s\n", mach_error_string(kr));
        return 1;
    }
    int bad = 0;
    for (uint64_t off = 0; off < size && !bad; off += RTX30_VRAM_CHUNK) {
        RTX30VramChunk w, r;
        memset(&w, 0, sizeof(w));
        w.address = addr;
        w.offset = off;
        w.length = RTX30_VRAM_CHUNK;
        for (uint32_t i = 0; i < RTX30_VRAM_CHUNK; i++)
            w.data[i] = (uint8_t)((off + i) * 31 + 7);
        size_t n = sizeof(r);
        bad = IOConnectCallStructMethod(conn, kRTX30UCVramWrite, &w, sizeof(w), NULL, NULL) != KERN_SUCCESS ||
              IOConnectCallStructMethod(conn, kRTX30UCVramRead, &w, sizeof(w), &r, &n) != KERN_SUCCESS ||
              memcmp(w.data, r.data, RTX30_VRAM_CHUNK) != 0;
    }
    IOConnectCallScalarMethod(conn, kRTX30UCVramFree, &addr, 1, NULL, NULL);
    printf("VRAM 64 KiB at 0x%llx: %s\n", (unsigned long long)addr, bad ? "FAIL" : "OK");
    return bad;
}

static int cmd_dmatest(io_connect_t conn) {
    uint64_t size = 0x4000, out[2] = {0, 0};
    uint32_t count = 2;
    kern_return_t kr = IOConnectCallScalarMethod(conn, kRTX30UCDmaAlloc, &size, 1, out, &count);
    if (kr != KERN_SUCCESS) {
        fprintf(stderr, "error: DMA alloc: %s\n", mach_error_string(kr));
        return 1;
    }
    mach_vm_address_t ptr = 0;
    mach_vm_size_t len = 0;
    int bad = 1;
    kr = IOConnectMapMemory64(conn, (uint32_t)out[0], mach_task_self(), &ptr, &len, kIOMapAnywhere);
    if (kr == KERN_SUCCESS && len >= size) {
        volatile uint32_t *p = (volatile uint32_t *)(uintptr_t)ptr;
        p[0] = 0x12345678;
        bad = p[0] != 0x12345678;
        IOConnectUnmapMemory64(conn, (uint32_t)out[0], mach_task_self(), ptr);
    }
    IOConnectCallScalarMethod(conn, kRTX30UCDmaFree, &out[0], 1, NULL, NULL);
    printf("DMA 16 KiB, bus address 0x%llx: %s\n", (unsigned long long)out[1], bad ? "FAIL" : "OK");
    return bad;
}

static int cmd_read(io_connect_t conn, const char *offsetStr) {
    if (!offsetStr) {
        fprintf(stderr, "error: read requires a hex offset (e.g. 0x0)\n");
        return 2;
    }

    char *end = NULL;
    unsigned long offset = strtoul(offsetStr, &end, 0);
    if (!end || *end != '\0') {
        fprintf(stderr, "error: invalid offset '%s'\n", offsetStr);
        return 2;
    }

    RTX30RegValue in;
    RTX30RegValue out;
    memset(&in, 0, sizeof(in));
    memset(&out, 0, sizeof(out));
    in.offset = (uint32_t)offset;
    size_t outSize = sizeof(out);

    kern_return_t kr = IOConnectCallStructMethod(conn, kRTX30UCReadReg32,
                                                 &in, sizeof(in), &out, &outSize);
    if (kr != KERN_SUCCESS) {
        fprintf(stderr, "error: ReadReg32(0x%08x) failed: 0x%x (%s)\n",
                in.offset, kr, mach_error_string(kr));
        fprintf(stderr, "note: only allowlisted registers can be read\n");
        return 1;
    }

    printf("RTX30 reg[0x%08x] = 0x%08x\n", out.offset, out.value);
    return 0;
}

static int cmd_cfg32(io_connect_t conn, const char *offsetStr) {
    if (!offsetStr) {
        fprintf(stderr, "error: cfg32 requires a hex offset (e.g. 0x0)\n");
        return 2;
    }

    char *end = NULL;
    unsigned long offset = strtoul(offsetStr, &end, 0);
    if (!end || *end != '\0') {
        fprintf(stderr, "error: invalid offset '%s'\n", offsetStr);
        return 2;
    }

    RTX30RegValue in;
    RTX30RegValue out;
    memset(&in, 0, sizeof(in));
    memset(&out, 0, sizeof(out));
    in.offset = (uint32_t)offset;
    size_t outSize = sizeof(out);

    kern_return_t kr = IOConnectCallStructMethod(conn, kRTX30UCReadPciConfig32,
                                                 &in, sizeof(in), &out, &outSize);
    if (kr != KERN_SUCCESS) {
        fprintf(stderr, "error: ReadPciConfig32(0x%08x) failed: 0x%x (%s)\n",
                in.offset, kr, mach_error_string(kr));
        return 1;
    }

    printf("RTX30 cfg32[0x%08x] = 0x%08x\n", out.offset, out.value);
    return 0;
}

static int cmd_gsp_boot(io_connect_t conn, const char *timeoutStr) {
    if (!timeoutStr) {
        fprintf(stderr, "error: gsp-boot requires a timeout in ms\n");
        return 2;
    }
    char *end = NULL;
    unsigned long ms = strtoul(timeoutStr, &end, 0);
    if (!end || *end != '\0') {
        fprintf(stderr, "error: invalid timeout '%s'\n", timeoutStr);
        return 2;
    }
    uint64_t out = 0;
    uint32_t count = 1;
    kern_return_t kr = IOConnectCallScalarMethod(conn, kRTX30UCGspBoot,
                                                 &ms, 1, &out, &count);
    if (kr != KERN_SUCCESS) {
        fprintf(stderr, "error: gsp-boot failed: 0x%x (%s)\n", kr, mach_error_string(kr));
        return 1;
    }
    printf("GSP boot result: %llu\n", (unsigned long long)out);
    return 0;
}

static int cmd_channel_create(io_connect_t conn, const char *engineStr) {
    if (!engineStr) {
        fprintf(stderr, "error: channel-create requires an engine index\n");
        return 2;
    }
    char *end = NULL;
    unsigned long engine = strtoul(engineStr, &end, 0);
    if (!end || *end != '\0') {
        fprintf(stderr, "error: invalid engine '%s'\n", engineStr);
        return 2;
    }
    uint64_t out = 0;
    uint32_t count = 1;
    kern_return_t kr = IOConnectCallScalarMethod(conn, kRTX30UCChannelCreate,
                                                 &engine, 1, &out, &count);
    if (kr != KERN_SUCCESS) {
        fprintf(stderr, "error: channel-create failed: 0x%x (%s)\n", kr, mach_error_string(kr));
        return 1;
    }
    printf("Channel created: id=%llu\n", (unsigned long long)out);
    return 0;
}

static int cmd_channel_submit(io_connect_t conn,
                              const char *chanStr, const char *gpStr,
                              const char *vaStr, const char *dwordsStr) {
    if (!chanStr || !gpStr || !vaStr || !dwordsStr) {
        fprintf(stderr, "error: channel-submit requires <chan> <gp_get> <pushbuf_va> <dwords>\n");
        return 2;
    }
    char *end = NULL;
    uint32_t channel_id = (uint32_t)strtoul(chanStr, &end, 0);
    if (!end || *end != '\0') { fprintf(stderr, "error: invalid channel\n"); return 2; }
    uint64_t gp_get = strtoull(gpStr, &end, 0);
    if (!end || *end != '\0') { fprintf(stderr, "error: invalid gp_get\n"); return 2; }
    uint64_t pushbuf_va = strtoull(vaStr, &end, 0);
    if (!end || *end != '\0') { fprintf(stderr, "error: invalid pushbuf_va\n"); return 2; }
    uint32_t dwords = (uint32_t)strtoul(dwordsStr, &end, 0);
    if (!end || *end != '\0') { fprintf(stderr, "error: invalid dwords\n"); return 2; }

    RTX30ChannelSubmit sub = { channel_id, gp_get, pushbuf_va, dwords };
    uint32_t result = 0;
    kern_return_t kr = IOConnectCallStructMethod(conn, kRTX30UCChannelSubmit,
                                                 &sub, sizeof(sub), &result, &count);
    if (kr != KERN_SUCCESS) {
        fprintf(stderr, "error: channel-submit failed: 0x%x (%s)\n", kr, mach_error_string(kr));
        return 1;
    }
    printf("Channel submit result: %u\n", result);
    return 0;
}

static int cmd_channel_wait(io_connect_t conn,
                            const char *chanStr, const char *msStr) {
    if (!chanStr || !msStr) {
        fprintf(stderr, "error: channel-wait requires <chan> <ms>\n");
        return 2;
    }
    char *end = NULL;
    uint32_t channel_id = (uint32_t)strtoul(chanStr, &end, 0);
    if (!end || *end != '\0') { fprintf(stderr, "error: invalid channel\n"); return 2; }
    uint32_t ms = (uint32_t)strtoul(msStr, &end, 0);
    if (!end || *end != '\0') { fprintf(stderr, "error: invalid ms\n"); return 2; }

    uint64_t scalars[2] = { channel_id, ms };
    uint64_t out = 0;
    uint32_t count = 1;
    kern_return_t kr = IOConnectCallScalarMethod(conn, kRTX30UCChannelWaitIdle,
                                                 scalars, 2, &out, &count);
    if (kr != KERN_SUCCESS) {
        fprintf(stderr, "error: channel-wait failed: 0x%x (%s)\n", kr, mach_error_string(kr));
        return 1;
    }
    printf("Channel wait result: %llu\n", (unsigned long long)out);
    return 0;
}

static int cmd_channel_destroy(io_connect_t conn, const char *chanStr) {
    if (!chanStr) {
        fprintf(stderr, "error: channel-destroy requires a channel id\n");
        return 2;
    }
    char *end = NULL;
    uint32_t channel_id = (uint32_t)strtoul(chanStr, &end, 0);
    if (!end || *end != '\0') { fprintf(stderr, "error: invalid channel\n"); return 2; }

    uint64_t out = 0;
    uint32_t count = 1;
    kern_return_t kr = IOConnectCallScalarMethod(conn, kRTX30UCChannelDestroy,
                                                 &channel_id, 1, &out, &count);
    if (kr != KERN_SUCCESS) {
        fprintf(stderr, "error: channel-destroy failed: 0x%x (%s)\n", kr, mach_error_string(kr));
        return 1;
    }
    printf("Channel destroy result: %llu\n", (unsigned long long)out);
    return 0;
}

static int cmd_gpu_reset(io_connect_t conn,
                         const char *maskStr, const char *assertStr) {
    if (!maskStr || !assertStr) {
        fprintf(stderr, "error: gpu-reset requires <mask> <assert>\n");
        return 2;
    }
    char *end = NULL;
    uint32_t mask = (uint32_t)strtoul(maskStr, &end, 0);
    if (!end || *end != '\0') { fprintf(stderr, "error: invalid mask\n"); return 2; }
    uint32_t assert = (uint32_t)strtoul(assertStr, &end, 0);
    if (!end || *end != '\0') { fprintf(stderr, "error: invalid assert\n"); return 2; }

    uint64_t scalars[2] = { mask, assert };
    uint64_t out = 0;
    uint32_t count = 1;
    kern_return_t kr = IOConnectCallScalarMethod(conn, kRTX30UCGpuReset,
                                                 scalars, 2, &out, &count);
    if (kr != KERN_SUCCESS) {
        fprintf(stderr, "error: gpu-reset failed: 0x%x (%s)\n", kr, mach_error_string(kr));
        return 1;
    }
    printf("GPU reset result: %llu\n", (unsigned long long)out);
    return 0;
}

static int cmd_read_thermal(io_connect_t conn) {
    uint64_t out = 0;
    uint32_t count = 1;
    kern_return_t kr = IOConnectCallScalarMethod(conn, kRTX30UCReadThermal,
                                                 NULL, 0, &out, &count);
    if (kr != KERN_SUCCESS) {
        fprintf(stderr, "error: read-thermal failed: 0x%x (%s)\n", kr, mach_error_string(kr));
        return 1;
    }
    printf("Thermal: %lld millic\n", (long long)(int32_t)out);
    return 0;
}

static int cmd_gr_init(io_connect_t conn) {
    uint64_t out = 0;
    uint32_t count = 1;
    kern_return_t kr = IOConnectCallScalarMethod(conn, kRTX30UCGrInit,
                                                 NULL, 0, &out, &count);
    if (kr != KERN_SUCCESS) {
        fprintf(stderr, "error: gr-init failed: 0x%x (%s)\n", kr, mach_error_string(kr));
        return 1;
    }
    printf("GR init result: %llu\n", (unsigned long long)out);
    return 0;
}

int main(int argc, char **argv) {
    if (argc < 2) {
        usage(argv[0]);
        return 2;
    }

    const char *cmd = argv[1];
    io_connect_t conn = open_driver();
    if (conn == IO_OBJECT_NULL) {
        return 1;
    }

    int rc = 0;
    if (strcmp(cmd, "status") == 0) {
        rc = cmd_status(conn);
    } else if (strcmp(cmd, "info") == 0) {
        rc = cmd_info(conn);
    } else if (strcmp(cmd, "bars") == 0) {
        rc = cmd_bars(conn);
    } else if (strcmp(cmd, "chip") == 0) {
        rc = cmd_chip(conn);
    } else if (strcmp(cmd, "vbios") == 0) {
        rc = cmd_vbios(conn, argc >= 3 ? argv[2] : NULL);
    } else if (strcmp(cmd, "write") == 0) {
        rc = cmd_write(conn, argc >= 3 ? argv[2] : NULL, argc >= 4 ? argv[3] : NULL);
    } else if (strcmp(cmd, "vram-test") == 0) {
        rc = cmd_vramtest(conn);
    } else if (strcmp(cmd, "dma-test") == 0) {
        rc = cmd_dmatest(conn);
    } else if (strcmp(cmd, "read") == 0) {
        rc = cmd_read(conn, argc >= 3 ? argv[2] : NULL);
    } else if (strcmp(cmd, "cfg32") == 0) {
        rc = cmd_cfg32(conn, argc >= 3 ? argv[2] : NULL);
    } else if (strcmp(cmd, "gsp-boot") == 0) {
        rc = cmd_gsp_boot(conn, argc >= 3 ? argv[2] : NULL);
    } else if (strcmp(cmd, "channel-create") == 0) {
        rc = cmd_channel_create(conn, argc >= 3 ? argv[2] : NULL);
    } else if (strcmp(cmd, "channel-submit") == 0) {
        rc = cmd_channel_submit(conn, argc >= 3 ? argv[2] : NULL,
                                argc >= 4 ? argv[3] : NULL,
                                argc >= 5 ? argv[4] : NULL,
                                argc >= 6 ? argv[5] : NULL);
    } else if (strcmp(cmd, "channel-wait") == 0) {
        rc = cmd_channel_wait(conn, argc >= 3 ? argv[2] : NULL,
                              argc >= 4 ? argv[3] : NULL);
    } else if (strcmp(cmd, "channel-destroy") == 0) {
        rc = cmd_channel_destroy(conn, argc >= 3 ? argv[2] : NULL);
    } else if (strcmp(cmd, "gpu-reset") == 0) {
        rc = cmd_gpu_reset(conn, argc >= 3 ? argv[2] : NULL,
                           argc >= 4 ? argv[3] : NULL);
    } else if (strcmp(cmd, "read-thermal") == 0) {
        rc = cmd_read_thermal(conn);
    } else if (strcmp(cmd, "gr-init") == 0) {
        rc = cmd_gr_init(conn);
    } else {
        usage(argv[0]);
        rc = 2;
    }

    IOServiceClose(conn);
    return rc;
}
