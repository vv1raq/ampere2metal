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
 * SAFETY: read-only. The driver only accepts allowlisted MMIO register offsets.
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
            "Usage: %s <status|info|bars|chip|vbios|read|cfg32> [arg]\n"
            "\n"
            "Commands:\n"
            "  chip          Chipset, VRAM size, timer, VBIOS\n"
            "  vbios <file>  Dump VBIOS to a file\n"
            "  status        Show driver status\n"
            "  info          Show PCI device identity\n"
            "  bars          Show BAR descriptors (0-%d)\n"
            "  read <off>    Read allowlisted BAR0 register (hex offset, e.g. 0x0)\n"
            "  cfg32 <off>   Read PCI config dword (4-byte aligned, 0x00-0xFC)\n",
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
    printf("version %s, abi %u, BAR0 0x%llx, clients %u\n", st.version, st.abi_version,
           (unsigned long long)st.bar0_length, st.num_clients);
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
    } else if (strcmp(cmd, "read") == 0) {
        rc = cmd_read(conn, argc >= 3 ? argv[2] : NULL);
    } else if (strcmp(cmd, "cfg32") == 0) {
        rc = cmd_cfg32(conn, argc >= 3 ? argv[2] : NULL);
    } else {
        usage(argv[0]);
        rc = 2;
    }

    IOServiceClose(conn);
    return rc;
}
