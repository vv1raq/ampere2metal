/*
 * Linux facilities that macOS does not have. Each returns the truthful
 * "not present" answer; nothing here pretends to succeed.
 */
extern "C" {
#include <os-interface.h>
}

extern "C" {

NvU32 NV_API_CALL os_cgroup_implementation(void) { return OS_CGROUP_IMPL_NONE; }
void *NV_API_CALL os_cgroup_for_pid(int, void *, int) { return nullptr; }
void *NV_API_CALL os_cgroup_get_from_fd(NvU32) { return nullptr; }
void *NV_API_CALL os_cgroup_parent(void *) { return nullptr; }
void NV_API_CALL os_cgroup_get(void *) {}
void NV_API_CALL os_cgroup_put(void *) {}

NvBool NV_API_CALL os_is_vgx_hyper(void) { return NV_FALSE; }
NvBool NV_API_CALL os_is_grid_supported(void) { return NV_FALSE; }
NvU32 NV_API_CALL os_get_grid_csp_support(void) { return 0; }
NvBool NV_API_CALL os_is_nvswitch_present(void) { return NV_FALSE; }
NvS32 NV_API_CALL os_imex_channel_count(void) { return 0; }

NV_STATUS NV_API_CALL os_get_tegra_platform(NvU32 *) { return NV_ERR_NOT_SUPPORTED; }
NV_STATUS NV_API_CALL os_numa_memblock_size(NvU64 *) { return NV_ERR_NOT_SUPPORTED; }
NV_STATUS NV_API_CALL os_numa_add_gpu_memory(void *, NvU64, NvU64, NvU32 *) { return NV_ERR_NOT_SUPPORTED; }
NV_STATUS NV_API_CALL os_numa_remove_gpu_memory(void *, NvU64, NvU64, NvU32) { return NV_ERR_NOT_SUPPORTED; }
NV_STATUS NV_API_CALL os_iommu_sva_bind(void *, void **, NvU32 *) { return NV_ERR_NOT_SUPPORTED; }
void NV_API_CALL os_iommu_sva_unbind(void *) {}

} /* extern "C" */
