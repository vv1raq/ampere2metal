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
 *   ./build/rtx30_ctl read <hex_offset>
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
            "Usage: %s <status|info|bars|read|cfg32> [hex_offset]\n"
            "\n"
            "Commands:\n"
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

static int cmd_status(io_connect_t conn) {
    RTX30DriverStatus st;
    memset(&st, 0, sizeof(st));
    size_t outSize = sizeof(st);

    kern_return_t kr = IOConnectCallStructMethod(conn, kRTX30UCMethodGetStatus,
                                                 NULL, 0, &st, &outSize);
    if (kr != KERN_SUCCESS) {
        fprintf(stderr, "error: GetStatus failed: 0x%x (%s)\n", kr, mach_error_string(kr));
        return 1;
    }

    printf("RTX30 driver status\n");
    printf("  version:     %s\n", st.version);
    printf("  attached:    %u\n", st.attached);
    printf("  pci_open:    %u\n", st.pci_open);
    printf("  bar0_mapped: %u\n", st.bar0_mapped);
    printf("  bar0_length: 0x%llx (%llu bytes)\n",
           (unsigned long long)st.bar0_length, (unsigned long long)st.bar0_length);
    printf("  clients:     %u\n", st.num_clients);
    return 0;
}

static int cmd_info(io_connect_t conn) {
    RTX30DeviceInfo info;
    memset(&info, 0, sizeof(info));
    size_t outSize = sizeof(info);

    kern_return_t kr = IOConnectCallStructMethod(conn, kRTX30UCMethodGetDeviceInfo,
                                                 NULL, 0, &info, &outSize);
    if (kr != KERN_SUCCESS) {
        fprintf(stderr, "error: GetDeviceInfo failed: 0x%x (%s)\n", kr, mach_error_string(kr));
        return 1;
    }

    printf("RTX30 device info\n");
    printf("  name:              %s\n", info.name[0] ? info.name : "(unknown)");
    printf("  vendor:device:     %04x:%04x\n", info.vendor_id, info.device_id);
    printf("  subsystem:         %04x:%04x\n", info.subsystem_vendor_id, info.subsystem_device_id);
    printf("  revision:          0x%02x\n", info.revision_id);
    printf("  bus:dev.fn:        %02x:%02x.%x\n", info.bus, info.device, info.function);
    printf("  bar_count:         %u\n", info.bar_count);
    printf("  largest_bar_size:  0x%llx (%llu MB)\n",
           (unsigned long long)info.vram_bar_size,
           (unsigned long long)(info.vram_bar_size / (1024ULL * 1024ULL)));
    return 0;
}

static int cmd_bars(io_connect_t conn) {
    printf("RTX30 BARs\n");
    for (uint32_t i = 0; i < RTX30_MAX_BARS; i++) {
        RTX30BarInfo bar;
        memset(&bar, 0, sizeof(bar));
        size_t outSize = sizeof(bar);
        uint64_t input = i;

        kern_return_t kr = IOConnectCallMethod(conn, kRTX30UCMethodGetBarInfo,
                                               &input, 1,
                                               NULL, 0,
                                               NULL, NULL,
                                               &bar, &outSize);
        if (kr != KERN_SUCCESS) {
            fprintf(stderr, "  BAR%u: error 0x%x (%s)\n", i, kr, mach_error_string(kr));
            continue;
        }

        if (bar.size == 0) {
            printf("  BAR%u: (not present)\n", i);
        } else {
            printf("  BAR%u: base=0x%llx size=0x%llx (%llu MB) io=%u 64bit=%u\n",
                   i,
                   (unsigned long long)bar.base,
                   (unsigned long long)bar.size,
                   (unsigned long long)(bar.size / (1024ULL * 1024ULL)),
                   bar.is_io,
                   bar.is_64bit);
        }
    }
    return 0;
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

    RTX30ReadReg32In in;
    RTX30ReadReg32Out out;
    memset(&in, 0, sizeof(in));
    memset(&out, 0, sizeof(out));
    in.offset = (uint32_t)offset;
    size_t outSize = sizeof(out);

    kern_return_t kr = IOConnectCallStructMethod(conn, kRTX30UCMethodReadReg32,
                                                 &in, sizeof(in), &out, &outSize);
    if (kr != KERN_SUCCESS) {
        fprintf(stderr, "error: ReadReg32(0x%08x) failed: 0x%x (%s)\n",
                in.offset, kr, mach_error_string(kr));
        fprintf(stderr, "note: only allowlisted registers can be read (BOOT_0, PMC_ENABLE, PMC_DEVICE_ENABLE, PTIMER_TIME_0/1)\n");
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

    RTX30ReadPciConfig32In in;
    RTX30ReadPciConfig32Out out;
    memset(&in, 0, sizeof(in));
    memset(&out, 0, sizeof(out));
    in.offset = (uint32_t)offset;
    size_t outSize = sizeof(out);

    kern_return_t kr = IOConnectCallStructMethod(conn, kRTX30UCMethodReadPciConfig32,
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
