#ifndef NVPORT_H
#define NVPORT_H
/* Hooks the macOS kext calls around NVIDIA's core. */
#ifdef __cplusplus
extern "C" {
#endif
int  nvport_init(void);
void nvport_exit(void);
void nvport_set_pci_device(void *iopcidevice);
#ifdef __cplusplus
}
#endif
#endif
