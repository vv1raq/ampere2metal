use crate::device::DeviceInfo;
use crate::regs;

use std::os::raw::c_void;

#[cfg(target_os = "macos")]
use std::ffi::CString;

#[cfg(target_os = "macos")]
use std::process::Command;

/// Opaque IOKit types (available on all platforms; only meaningful on macOS).
pub type io_object_t = u32;
pub type io_service_t = io_object_t;
pub type io_connect_t = u32;
pub type mach_port_t = u32;
pub type kern_return_t = i32;

pub const KERN_SUCCESS: kern_return_t = 0;
pub const IO_OBJECT_NULL: io_object_t = 0;
pub const KIOMainPortDefault: mach_port_t = 0;

/// Driver bundle identifier (must match driver/Info.plist CFBundleIdentifier).
pub const RTX30_DRIVER_NAME: &str = "RTX30MetalDriver";

/// UserClient method selectors (must match driver/RTX30UserClientShared.h).
pub const kRTX30UCGetStatus: u32 = 0;
pub const kRTX30UCGetDeviceInfo: u32 = 1;
pub const kRTX30UCGetBarInfo: u32 = 2;
pub const kRTX30UCReadReg32: u32 = 3;
pub const kRTX30UCReadPciConfig32: u32 = 4;
pub const kRTX30UCGetChipInfo: u32 = 5;
pub const kRTX30UCReadVbios: u32 = 6;
pub const kRTX30UCWriteReg32: u32 = 7;
pub const kRTX30UCVramAlloc: u32 = 8;
pub const kRTX30UCVramFree: u32 = 9;
pub const kRTX30UCVramRead: u32 = 10;
pub const kRTX30UCVramWrite: u32 = 11;
pub const kRTX30UCDmaAlloc: u32 = 12;
pub const kRTX30UCDmaFree: u32 = 13;
pub const kRTX30UCReadVramBar1: u32 = 14;
pub const kRTX30UCWriteVramBar1: u32 = 15;
pub const kRTX30UCDmaGetSegments: u32 = 16;
pub const kRTX30UCGetInterruptInfo: u32 = 17;
pub const kRTX30UCEnableInterrupt: u32 = 18;
pub const kRTX30UCDisableInterrupt: u32 = 19;
pub const kRTX30UCGspBoot: u32 = 20;
pub const kRTX30UCGspRpc: u32 = 21;
pub const kRTX30UCChannelCreate: u32 = 22;
pub const kRTX30UCChannelSubmit: u32 = 23;
pub const kRTX30UCChannelWaitIdle: u32 = 24;
pub const kRTX30UCChannelDestroy: u32 = 25;
pub const kRTX30UCGpuReset: u32 = 26;
pub const kRTX30UCReadThermal: u32 = 27;
pub const kRTX30UCGrInit: u32 = 28;
/// Page table management (new driver APIs)
pub const kRTX30UCMmuAlloc: u32 = 29;
pub const kRTX30UCMmuMap: u32 = 30;
pub const kRTX30UCMmuUnmap: u32 = 31;
pub const kRTX30UCMmuMapRange: u32 = 32;
pub const kRTX30UCMmuUnmapRange: u32 = 33;

/// Shared structs (must match driver/RTX30UserClientShared.h layout).
#[repr(C)]
#[derive(Debug, Clone, Copy)]
pub struct RTX30RegValue {
    pub offset: u32,
    pub value: u32,
}

#[repr(C)]
#[derive(Debug, Clone, Copy)]
pub struct RTX30DriverStatus {
    pub abi_version: u32,
    pub num_clients: u32,
    pub write_enabled: u32,
    pub gfw_ready: u32,
    pub gsp_ready: u32,
    pub bar0_length: u64,
    pub version: [u8; 16],
}

#[repr(C)]
#[derive(Debug, Clone, Copy)]
pub struct RTX30DeviceInfo {
    pub vendor_id: u16,
    pub device_id: u16,
    pub subsystem_vendor_id: u16,
    pub subsystem_device_id: u16,
    pub revision_id: u8,
    pub bus: u8,
    pub device: u8,
    pub function: u8,
    pub name: [u8; 64],
}

#[repr(C)]
#[derive(Debug, Clone, Copy)]
pub struct RTX30BarInfo {
    pub index: u32,
    pub present: u32,
    pub base: u64,
    pub size: u64,
}

#[repr(C)]
#[derive(Debug, Clone, Copy)]
pub struct RTX30ChipInfo {
    pub boot0: u32,
    pub chipset: u32,
    pub revision: u32,
    pub device_id: u16,
    pub vbios_size: u32,
    pub vbios_images: u32,
    pub reserved: u32,
    pub vram_bytes: u64,
    pub ptimer_ns: u64,
    pub chip_name: [u8; 8],
}

#[repr(C)]
#[derive(Debug, Clone, Copy)]
pub struct RTX30VbiosChunk {
    pub offset: u32,
    pub length: u32,
    pub total: u32,
    pub reserved: u32,
    pub data: [u8; 1024],
}

#[repr(C)]
#[derive(Debug, Clone, Copy)]
pub struct RTX30VramChunk {
    pub address: u64,
    pub offset: u64,
    pub length: u32,
    pub reserved: u32,
    pub data: [u8; 1024],
}

#[repr(C)]
#[derive(Debug, Clone, Copy)]
pub struct RTX30VramBar1Value {
    pub offset: u64,
    pub value: u32,
    pub reserved: u32,
}

#[repr(C)]
#[derive(Debug, Clone, Copy)]
pub struct RTX30DmaSegment {
    pub bus_address: u64,
    pub length: u64,
}

#[repr(C)]
#[derive(Debug, Clone, Copy)]
pub struct RTX30DmaSegmentList {
    pub count: u32,
    pub reserved: u32,
    pub segments: [RTX30DmaSegment; 16],
}

#[repr(C)]
#[derive(Debug, Clone, Copy)]
pub struct RTX30InterruptInfo {
    pub msi_x_enabled: u32,
    pub msi_enabled: u32,
    pub interrupt_index: u32,
    pub pmc_intr_status: u32,
    pub pmc_intr_enable: u32,
    pub fault_intr_status: u32,
    pub engine_intr_status: u32,
}

#[repr(C)]
#[derive(Debug, Clone, Copy)]
pub struct RTX30GspRpc {
    pub cmd: u32,
    pub arg0: u32,
    pub arg1: u32,
    pub out: u32,
}

#[repr(C)]
#[derive(Debug, Clone, Copy)]
pub struct RTX30ChannelSubmit {
    pub channel_id: u32,
    pub gp_get: u64,
    pub pushbuf_va: u64,
    pub dwords: u32,
}

#[repr(C)]
#[derive(Debug, Clone, Copy)]
pub struct RTX30ThermalInfo {
    pub millic: i32,
}

/// Page table allocation output (must match driver).
#[repr(C)]
#[derive(Debug, Clone, Copy)]
pub struct RTX30MmuAlloc {
    pub pgt_base: u64,
    pub reserved: u32,
    pub reserved2: u32,
}

/// Page table map/unmap single page (must match driver RTX30MmuMapPage).
#[repr(C)]
#[derive(Debug, Clone, Copy)]
pub struct RTX30MmuMapPage {
    pub pgt_base: u64,
    pub gpu_va: u64,
    pub bus_address: u64,
    pub flags: u32,
    pub reserved: u32,
}

/// Page table map/unmap range (must match driver RTX30MmuMapRange).
#[repr(C)]
#[derive(Debug, Clone, Copy)]
pub struct RTX30MmuMapRange {
    pub pgt_base: u64,
    pub gpu_va: u64,
    pub bus_address: u64,
    pub size: u64,
    pub flags: u32,
    pub reserved: u32,
}

/// MMU flags.
pub const RTX30_MMU_FLAG_READ: u32 = 1 << 0;
pub const RTX30_MMU_FLAG_WRITE: u32 = 1 << 1;
pub const RTX30_MMU_FLAG_EXEC: u32 = 1 << 2;
pub const RTX30_MMU_FLAG_COHERENT: u32 = 1 << 3;
pub const RTX30_MMU_FLAG_COMPRESSIBLE: u32 = 1 << 4;

/// ------------------------------------------------------------------
/// IOKit FFI (macOS only)
/// ------------------------------------------------------------------

#[cfg(target_os = "macos")]
#[link(name = "IOKit", kind = "framework")]
extern "C" {
    pub fn IOServiceGetMatchingService(
        master_port: mach_port_t,
        matching: *const c_void,
    ) -> io_service_t;
    pub fn IOServiceMatching(name: *const i8) -> *mut c_void;
    pub fn IOServiceOpen(
        service: io_service_t,
        task: mach_port_t,
        r#type: u32,
        conn: *mut io_connect_t,
    ) -> kern_return_t;
    pub fn IOServiceClose(conn: io_connect_t) -> kern_return_t;
    pub fn IOObjectRelease(object: io_object_t) -> kern_return_t;
    pub fn IOConnectCallMethod(
        conn: io_connect_t,
        selector: u32,
        scalar_input: *const u64,
        scalar_input_count: u32,
        struct_input: *const c_void,
        struct_input_size: usize,
        struct_output: *mut c_void,
        struct_output_size: *mut usize,
        scalar_output: *mut u64,
        scalar_output_count: *mut u32,
    ) -> kern_return_t;
    pub fn IOConnectCallStructMethod(
        conn: io_connect_t,
        selector: u32,
        struct_input: *const c_void,
        struct_input_size: usize,
        struct_output: *mut c_void,
        struct_output_size: *mut usize,
    ) -> kern_return_t;
    pub fn IOConnectCallScalarMethod(
        conn: io_connect_t,
        selector: u32,
        scalar_input: *const u64,
        scalar_input_count: u32,
        scalar_output: *mut u64,
        scalar_output_count: *mut u32,
    ) -> kern_return_t;
    pub fn IOConnectMapMemory64(
        conn: io_connect_t,
        memory_type: u32,
        task: mach_port_t,
        address: *mut usize,
        size: *mut usize,
        flags: u32,
    ) -> kern_return_t;
    pub fn IOConnectUnmapMemory64(
        conn: io_connect_t,
        memory_type: u32,
        task: mach_port_t,
        address: usize,
        size: usize,
    ) -> kern_return_t;
    pub fn mach_task_self() -> mach_port_t;
}

/// Connect to the RTX30MetalDriver IOUserClient.
#[cfg(target_os = "macos")]
pub fn open_driver() -> Result<io_connect_t, crate::error::Rtx30Error> {
    let name = CString::new(RTX30_DRIVER_NAME)
        .map_err(|_| crate::error::Rtx30Error::InvalidArgument)?;
    unsafe {
        let matching = IOServiceMatching(name.as_ptr());
        if matching.is_null() {
            return Err(crate::error::Rtx30Error::IoKit(
                "IOServiceMatching returned null".into(),
            ));
        }

        let service = IOServiceGetMatchingService(KIOMainPortDefault, matching);
        IOObjectRelease(matching as io_object_t);
        if service == IO_OBJECT_NULL {
            return Err(crate::error::Rtx30Error::NoDevice);
        }

        let mut conn: io_connect_t = 0;
        let kr = IOServiceOpen(service, mach_task_self(), 0, &mut conn);
        IOObjectRelease(service);
        if kr != KERN_SUCCESS {
            return Err(crate::error::Rtx30Error::IoKit(format!(
                "IOServiceOpen failed: 0x{kr:x}"
            )));
        }

        Ok(conn)
    }
}

/// Connect to the RTX30MetalDriver IOUserClient (non-macOS stub).
#[cfg(not(target_os = "macos"))]
pub fn open_driver() -> Result<io_connect_t, crate::error::Rtx30Error> {
    Err(crate::error::Rtx30Error::NotImplemented)
}

/// Close a driver connection.
#[cfg(target_os = "macos")]
pub fn close_driver(conn: io_connect_t) {
    unsafe {
        let _ = IOServiceClose(conn);
    }
}

/// Close a driver connection (non-macOS stub).
#[cfg(not(target_os = "macos"))]
pub fn close_driver(_conn: io_connect_t) {}

/// Read a single allowlisted BAR0 register via the IOUserClient.
#[cfg(target_os = "macos")]
pub fn read_reg(
    conn: io_connect_t,
    offset: u32,
) -> Result<u32, crate::error::Rtx30Error> {
    let in_val = RTX30RegValue { offset, value: 0 };
    let mut out_val = RTX30RegValue { offset, value: 0 };
    let mut out_size = std::mem::size_of::<RTX30RegValue>();

    unsafe {
        let kr = IOConnectCallStructMethod(
            conn,
            kRTX30UCReadReg32,
            &in_val as *const _ as *const c_void,
            std::mem::size_of::<RTX30RegValue>(),
            &mut out_val as *mut _ as *mut c_void,
            &mut out_size,
        );
        if kr != KERN_SUCCESS {
            return Err(crate::error::Rtx30Error::IoKit(format!(
                "read_reg(0x{offset:x}) failed: 0x{kr:x}"
            )));
        }
    }

    Ok(out_val.value)
}

/// Read a single allowlisted BAR0 register (non-macOS stub).
#[cfg(not(target_os = "macos"))]
pub fn read_reg(
    _conn: io_connect_t,
    _offset: u32,
) -> Result<u32, crate::error::Rtx30Error> {
    Err(crate::error::Rtx30Error::NotImplemented)
}

/// Write a single allowlisted BAR0 register via the IOUserClient.
#[cfg(target_os = "macos")]
pub fn write_reg(
    conn: io_connect_t,
    offset: u32,
    value: u32,
) -> Result<(), crate::error::Rtx30Error> {
    let in_val = RTX30RegValue { offset, value };

    unsafe {
        let kr = IOConnectCallStructMethod(
            conn,
            kRTX30UCWriteReg32,
            &in_val as *const _ as *const c_void,
            std::mem::size_of::<RTX30RegValue>(),
            std::ptr::null_mut(),
            std::ptr::null_mut(),
        );
        if kr != KERN_SUCCESS {
            return Err(crate::error::Rtx30Error::IoKit(format!(
                "write_reg(0x{offset:x}) failed: 0x{kr:x}"
            )));
        }
    }

    Ok(())
}

/// Write a single allowlisted BAR0 register (non-macOS stub).
#[cfg(not(target_os = "macos"))]
pub fn write_reg(
    _conn: io_connect_t,
    _offset: u32,
    _value: u32,
) -> Result<(), crate::error::Rtx30Error> {
    Err(crate::error::Rtx30Error::NotImplemented)
}

/// Allocate VRAM via the IOUserClient.
#[cfg(target_os = "macos")]
pub fn vram_alloc(
    conn: io_connect_t,
    size: u64,
) -> Result<u64, crate::error::Rtx30Error> {
    let mut addr: u64 = 0;
    let mut count: u32 = 1;
    unsafe {
        let kr = IOConnectCallScalarMethod(
            conn,
            kRTX30UCVramAlloc,
            &size as *const _ as *const u64,
            1,
            &mut addr as *mut _ as *mut u64,
            &mut count,
        );
        if kr != KERN_SUCCESS {
            return Err(crate::error::Rtx30Error::IoKit(format!(
                "vram_alloc failed: 0x{kr:x}"
            )));
        }
    }
    Ok(addr)
}

/// Allocate VRAM (non-macOS stub).
#[cfg(not(target_os = "macos"))]
pub fn vram_alloc(
    _conn: io_connect_t,
    _size: u64,
) -> Result<u64, crate::error::Rtx30Error> {
    Err(crate::error::Rtx30Error::NotImplemented)
}

/// Free VRAM via the IOUserClient.
#[cfg(target_os = "macos")]
pub fn vram_free(
    conn: io_connect_t,
    address: u64,
) -> Result<(), crate::error::Rtx30Error> {
    let mut count: u32 = 0;
    unsafe {
        let kr = IOConnectCallScalarMethod(
            conn,
            kRTX30UCVramFree,
            &address as *const _ as *const u64,
            1,
            std::ptr::null_mut(),
            &mut count,
        );
        if kr != KERN_SUCCESS {
            return Err(crate::error::Rtx30Error::IoKit(format!(
                "vram_free failed: 0x{kr:x}"
            )));
        }
    }
    Ok(())
}

/// Free VRAM (non-macOS stub).
#[cfg(not(target_os = "macos"))]
pub fn vram_free(
    _conn: io_connect_t,
    _address: u64,
) -> Result<(), crate::error::Rtx30Error> {
    Err(crate::error::Rtx30Error::NotImplemented)
}

/// Allocate a DMA buffer via the IOUserClient.
#[cfg(target_os = "macos")]
pub fn dma_alloc(
    conn: io_connect_t,
    size: u64,
) -> Result<(u64, u64), crate::error::Rtx30Error> {
    let mut out: [u64; 2] = [0, 0];
    let mut count: u32 = 2;
    unsafe {
        let kr = IOConnectCallScalarMethod(
            conn,
            kRTX30UCDmaAlloc,
            &size as *const _ as *const u64,
            1,
            out.as_mut_ptr(),
            &mut count,
        );
        if kr != KERN_SUCCESS {
            return Err(crate::error::Rtx30Error::IoKit(format!(
                "dma_alloc failed: 0x{kr:x}"
            )));
        }
    }
    Ok((out[0], out[1]))
}

/// Allocate a DMA buffer (non-macOS stub).
#[cfg(not(target_os = "macos"))]
pub fn dma_alloc(
    _conn: io_connect_t,
    _size: u64,
) -> Result<(u64, u64), crate::error::Rtx30Error> {
    Err(crate::error::Rtx30Error::NotImplemented)
}

/// Free a DMA buffer via the IOUserClient.
#[cfg(target_os = "macos")]
pub fn dma_free(
    conn: io_connect_t,
    handle: u64,
) -> Result<(), crate::error::Rtx30Error> {
    let mut count: u32 = 0;
    unsafe {
        let kr = IOConnectCallScalarMethod(
            conn,
            kRTX30UCDmaFree,
            &handle as *const _ as *const u64,
            1,
            std::ptr::null_mut(),
            &mut count,
        );
        if kr != KERN_SUCCESS {
            return Err(crate::error::Rtx30Error::IoKit(format!(
                "dma_free failed: 0x{kr:x}"
            )));
        }
    }
    Ok(())
}

/// Free a DMA buffer (non-macOS stub).
#[cfg(not(target_os = "macos"))]
pub fn dma_free(
    _conn: io_connect_t,
    _handle: u64,
) -> Result<(), crate::error::Rtx30Error> {
    Err(crate::error::Rtx30Error::NotImplemented)
}

/// Map a DMA buffer into the current process address space.
#[cfg(target_os = "macos")]
pub fn dma_map(
    conn: io_connect_t,
    handle: u32,
) -> Result<(*mut c_void, usize), crate::error::Rtx30Error> {
    let mut addr: usize = 0;
    let mut size: usize = 0;
    unsafe {
        let kr = IOConnectMapMemory64(
            conn,
            handle,
            mach_task_self(),
            &mut addr as *mut _,
            &mut size as *mut _,
            0,
        );
        if kr != KERN_SUCCESS {
            return Err(crate::error::Rtx30Error::IoKit(format!(
                "dma_map failed: 0x{kr:x}"
            )));
        }
    }
    Ok((addr as *mut c_void, size))
}

/// Map a DMA buffer (non-macOS stub).
#[cfg(not(target_os = "macos"))]
pub fn dma_map(
    _conn: io_connect_t,
    _handle: u32,
) -> Result<(*mut c_void, usize), crate::error::Rtx30Error> {
    Err(crate::error::Rtx30Error::NotImplemented)
}

/// Unmap a previously mapped DMA buffer.
#[cfg(target_os = "macos")]
pub fn dma_unmap(
    conn: io_connect_t,
    handle: u32,
    addr: *mut c_void,
    size: usize,
) {
    unsafe {
        let _ = IOConnectUnmapMemory64(conn, handle, mach_task_self(), addr as usize, size);
    }
}

/// Unmap a DMA buffer (non-macOS stub).
#[cfg(not(target_os = "macos"))]
pub fn dma_unmap(
    _conn: io_connect_t,
    _handle: u32,
    _addr: *mut c_void,
    _size: usize,
) {
}

/// Get the DMA scatter-gather segment list for a handle.
#[cfg(target_os = "macos")]
pub fn dma_get_segments(
    conn: io_connect_t,
    handle: u64,
) -> Result<RTX30DmaSegmentList, crate::error::Rtx30Error> {
    let mut list = RTX30DmaSegmentList {
        count: 0,
        reserved: 0,
        segments: [RTX30DmaSegment { bus_address: 0, length: 0 }; 16],
    };
    let mut out_size = std::mem::size_of::<RTX30DmaSegmentList>();

    unsafe {
        let kr = IOConnectCallStructMethod(
            conn,
            kRTX30UCDmaGetSegments,
            &handle as *const _ as *const c_void,
            std::mem::size_of::<u64>(),
            &mut list as *mut _ as *mut c_void,
            &mut out_size,
        );
        if kr != KERN_SUCCESS {
            return Err(crate::error::Rtx30Error::IoKit(format!(
                "dma_get_segments failed: 0x{kr:x}"
            )));
        }
    }

    Ok(list)
}

/// Get DMA segments (non-macOS stub).
#[cfg(not(target_os = "macos"))]
pub fn dma_get_segments(
    _conn: io_connect_t,
    _handle: u64,
) -> Result<RTX30DmaSegmentList, crate::error::Rtx30Error> {
    Err(crate::error::Rtx30Error::NotImplemented)
}

/// Boot the GSP-RM firmware.
#[cfg(target_os = "macos")]
pub fn gsp_boot(
    conn: io_connect_t,
    timeout_ms: u32,
) -> Result<u32, crate::error::Rtx30Error> {
    let mut result: u64 = 0;
    let mut count: u32 = 1;
    unsafe {
        let kr = IOConnectCallScalarMethod(
            conn,
            kRTX30UCGspBoot,
            &timeout_ms as *const _ as *const u64,
            1,
            &mut result as *mut _ as *mut u64,
            &mut count,
        );
        if kr != KERN_SUCCESS {
            return Err(crate::error::Rtx30Error::IoKit(format!(
                "gsp_boot failed: 0x{kr:x}"
            )));
        }
    }
    Ok(result as u32)
}

/// Boot GSP (non-macOS stub).
#[cfg(not(target_os = "macos"))]
pub fn gsp_boot(
    _conn: io_connect_t,
    _timeout_ms: u32,
) -> Result<u32, crate::error::Rtx30Error> {
    Err(crate::error::Rtx30Error::NotImplemented)
}

/// Submit a command to a channel via the IOUserClient.
#[cfg(target_os = "macos")]
pub fn channel_submit(
    conn: io_connect_t,
    submit: &RTX30ChannelSubmit,
) -> Result<u32, crate::error::Rtx30Error> {
    let mut result: u64 = 0;
    let mut count: u32 = 1;
    unsafe {
        let kr = IOConnectCallStructMethod(
            conn,
            kRTX30UCChannelSubmit,
            submit as *const _ as *const c_void,
            std::mem::size_of::<RTX30ChannelSubmit>(),
            &mut result as *mut _ as *mut c_void,
            &mut count,
        );
        if kr != KERN_SUCCESS {
            return Err(crate::error::Rtx30Error::IoKit(format!(
                "channel_submit failed: 0x{kr:x}"
            )));
        }
    }
    Ok(result as u32)
}

/// Submit channel (non-macOS stub).
#[cfg(not(target_os = "macos"))]
pub fn channel_submit(
    _conn: io_connect_t,
    _submit: &RTX30ChannelSubmit,
) -> Result<u32, crate::error::Rtx30Error> {
    Err(crate::error::Rtx30Error::NotImplemented)
}

/// Wait for a channel to become idle.
#[cfg(target_os = "macos")]
pub fn channel_wait_idle(
    conn: io_connect_t,
    channel_id: u32,
    timeout_ms: u32,
) -> Result<u32, crate::error::Rtx30Error> {
    let scalars: [u64; 2] = [channel_id as u64, timeout_ms as u64];
    let mut result: u64 = 0;
    let mut count: u32 = 1;
    unsafe {
        let kr = IOConnectCallScalarMethod(
            conn,
            kRTX30UCChannelWaitIdle,
            scalars.as_ptr(),
            2,
            &mut result as *mut _ as *mut u64,
            &mut count,
        );
        if kr != KERN_SUCCESS {
            return Err(crate::error::Rtx30Error::IoKit(format!(
                "channel_wait_idle failed: 0x{kr:x}"
            )));
        }
    }
    Ok(result as u32)
}

/// Wait channel idle (non-macOS stub).
#[cfg(not(target_os = "macos"))]
pub fn channel_wait_idle(
    _conn: io_connect_t,
    _channel_id: u32,
    _timeout_ms: u32,
) -> Result<u32, crate::error::Rtx30Error> {
    Err(crate::error::Rtx30Error::NotImplemented)
}

/// Destroy a channel via the IOUserClient.
#[cfg(target_os = "macos")]
pub fn channel_destroy(
    conn: io_connect_t,
    channel_id: u32,
) -> Result<u32, crate::error::Rtx30Error> {
    let mut result: u64 = 0;
    let mut count: u32 = 1;
    unsafe {
        let kr = IOConnectCallScalarMethod(
            conn,
            kRTX30UCChannelDestroy,
            &channel_id as *const _ as *const u64,
            1,
            &mut result as *mut _ as *mut u64,
            &mut count,
        );
        if kr != KERN_SUCCESS {
            return Err(crate::error::Rtx30Error::IoKit(format!(
                "channel_destroy failed: 0x{kr:x}"
            )));
        }
    }
    Ok(result as u32)
}

/// Destroy channel (non-macOS stub).
#[cfg(not(target_os = "macos"))]
pub fn channel_destroy(
    _conn: io_connect_t,
    _channel_id: u32,
) -> Result<u32, crate::error::Rtx30Error> {
    Err(crate::error::Rtx30Error::NotImplemented)
}

/// Reset the GPU engine.
#[cfg(target_os = "macos")]
pub fn gpu_reset(
    conn: io_connect_t,
    engine_mask: u32,
    assert: bool,
) -> Result<u32, crate::error::Rtx30Error> {
    let scalars: [u64; 2] = [engine_mask as u64, assert as u64];
    let mut result: u64 = 0;
    let mut count: u32 = 1;
    unsafe {
        let kr = IOConnectCallScalarMethod(
            conn,
            kRTX30UCGpuReset,
            scalars.as_ptr(),
            2,
            &mut result as *mut _ as *mut u64,
            &mut count,
        );
        if kr != KERN_SUCCESS {
            return Err(crate::error::Rtx30Error::IoKit(format!(
                "gpu_reset failed: 0x{kr:x}"
            )));
        }
    }
    Ok(result as u32)
}

/// GPU reset (non-macOS stub).
#[cfg(not(target_os = "macos"))]
pub fn gpu_reset(
    _conn: io_connect_t,
    _engine_mask: u32,
    _assert: bool,
) -> Result<u32, crate::error::Rtx30Error> {
    Err(crate::error::Rtx30Error::NotImplemented)
}

/// Read the GPU thermal sensor.
#[cfg(target_os = "macos")]
pub fn read_thermal(
    conn: io_connect_t,
) -> Result<i32, crate::error::Rtx30Error> {
    let mut result: u64 = 0;
    let mut count: u32 = 1;
    unsafe {
        let kr = IOConnectCallScalarMethod(
            conn,
            kRTX30UCReadThermal,
            std::ptr::null(),
            0,
            &mut result as *mut _ as *mut u64,
            &mut count,
        );
        if kr != KERN_SUCCESS {
            return Err(crate::error::Rtx30Error::IoKit(format!(
                "read_thermal failed: 0x{kr:x}"
            )));
        }
    }
    Ok(result as i32)
}

/// Read thermal (non-macOS stub).
#[cfg(not(target_os = "macos"))]
pub fn read_thermal(
    _conn: io_connect_t,
) -> Result<i32, crate::error::Rtx30Error> {
    Err(crate::error::Rtx30Error::NotImplemented)
}

/// Initialize the GR/compute engine.
#[cfg(target_os = "macos")]
pub fn gr_init(conn: io_connect_t) -> Result<u32, crate::error::Rtx30Error> {
    let mut result: u64 = 0;
    let mut count: u32 = 1;
    unsafe {
        let kr = IOConnectCallScalarMethod(
            conn,
            kRTX30UCGrInit,
            std::ptr::null(),
            0,
            &mut result as *mut _ as *mut u64,
            &mut count,
        );
        if kr != KERN_SUCCESS {
            return Err(crate::error::Rtx30Error::IoKit(format!(
                "gr_init failed: 0x{kr:x}"
            )));
        }
    }
    Ok(result as u32)
}

/// GR init (non-macOS stub).
#[cfg(not(target_os = "macos"))]
pub fn gr_init(_conn: io_connect_t) -> Result<u32, crate::error::Rtx30Error> {
    Err(crate::error::Rtx30Error::NotImplemented)
}

/// Allocate a page table via the IOUserClient.
#[cfg(target_os = "macos")]
pub fn mmu_alloc_pagetable(
    conn: io_connect_t,
) -> Result<u32, crate::error::Rtx30Error> {
    let mut result: u64 = 0;
    let mut count: u32 = 1;
    unsafe {
        let kr = IOConnectCallScalarMethod(
            conn,
            kRTX30UCMmuAllocPagetable,
            std::ptr::null(),
            0,
            &mut result as *mut _ as *mut u64,
            &mut count,
        );
        if kr != KERN_SUCCESS {
            return Err(crate::error::Rtx30Error::IoKit(format!(
                "mmu_alloc_pagetable failed: 0x{kr:x}"
            )));
        }
    }
    Ok(result)
}

/// Allocate page table (non-macOS stub).
#[cfg(not(target_os = "macos"))]
pub fn mmu_alloc_pagetable(
    _conn: io_connect_t,
) -> Result<u64, crate::error::Rtx30Error> {
    Err(crate::error::Rtx30Error::NotImplemented)
}

/// Map a single page into a page table via the IOUserClient.
#[cfg(target_os = "macos")]
pub fn mmu_map_page(
    conn: io_connect_t,
    pgt_base: u64,
    gpu_va: u64,
    bus_address: u64,
    flags: u32,
) -> Result<(), crate::error::Rtx30Error> {
    let in_val = RTX30MmuMapPage {
        pgt_base,
        gpu_va,
        bus_address,
        flags,
        reserved: 0,
    };

    unsafe {
        let kr = IOConnectCallStructMethod(
            conn,
            kRTX30UCMmuMapPage,
            &in_val as *const _ as *const c_void,
            std::mem::size_of::<RTX30MmuMapPage>(),
            std::ptr::null_mut(),
            std::ptr::null_mut(),
        );
        if kr != KERN_SUCCESS {
            return Err(crate::error::Rtx30Error::IoKit(format!(
                "mmu_map_page failed: 0x{kr:x}"
            )));
        }
    }
    Ok(())
}

/// Map a single page (non-macOS stub).
#[cfg(not(target_os = "macos"))]
pub fn mmu_map_page(
    _conn: io_connect_t,
    _pgt_base: u64,
    _gpu_va: u64,
    _bus_address: u64,
    _flags: u32,
) -> Result<(), crate::error::Rtx30Error> {
    Err(crate::error::Rtx30Error::NotImplemented)
}

/// Unmap a single page from a page table via the IOUserClient.
#[cfg(target_os = "macos")]
pub fn mmu_unmap_page(
    conn: io_connect_t,
    pgt_base: u64,
    gpu_va: u64,
) -> Result<(), crate::error::Rtx30Error> {
    let in_val = RTX30MmuMapPage {
        pgt_base,
        gpu_va,
        bus_address: 0,
        flags: 0,
        reserved: 0,
    };

    unsafe {
        let kr = IOConnectCallStructMethod(
            conn,
            kRTX30UCMmuUnmapPage,
            &in_val as *const _ as *const c_void,
            std::mem::size_of::<RTX30MmuMapPage>(),
            std::ptr::null_mut(),
            std::ptr::null_mut(),
        );
        if kr != KERN_SUCCESS {
            return Err(crate::error::Rtx30Error::IoKit(format!(
                "mmu_unmap_page failed: 0x{kr:x}"
            )));
        }
    }
    Ok(())
}

/// Unmap a single page (non-macOS stub).
#[cfg(not(target_os = "macos"))]
pub fn mmu_unmap_page(
    _conn: io_connect_t,
    _pgt_base: u64,
    _gpu_va: u64,
) -> Result<(), crate::error::Rtx30Error> {
    Err(crate::error::Rtx30Error::NotImplemented)
}

/// Map a range of pages into a page table via the IOUserClient.
#[cfg(target_os = "macos")]
pub fn mmu_map_range(
    conn: io_connect_t,
    pgt_base: u64,
    gpu_va: u64,
    bus_address: u64,
    size: u64,
    flags: u32,
) -> Result<(), crate::error::Rtx30Error> {
    let in_val = RTX30MmuMapRange {
        pgt_base,
        gpu_va,
        bus_address,
        size,
        flags,
        reserved: 0,
    };

    unsafe {
        let kr = IOConnectCallStructMethod(
            conn,
            kRTX30UCMmuMapRange,
            &in_val as *const _ as *const c_void,
            std::mem::size_of::<RTX30MmuMapRange>(),
            std::ptr::null_mut(),
            std::ptr::null_mut(),
        );
        if kr != KERN_SUCCESS {
            return Err(crate::error::Rtx30Error::IoKit(format!(
                "mmu_map_range failed: 0x{kr:x}"
            )));
        }
    }
    Ok(())
}

/// Map range (non-macOS stub).
#[cfg(not(target_os = "macos"))]
pub fn mmu_map_range(
    _conn: io_connect_t,
    _pgt_base: u64,
    _gpu_va: u64,
    _bus_address: u64,
    _size: u64,
    _flags: u32,
) -> Result<(), crate::error::Rtx30Error> {
    Err(crate::error::Rtx30Error::NotImplemented)
}

/// Unmap a range of pages from a page table via the IOUserClient.
#[cfg(target_os = "macos")]
pub fn mmu_unmap_range(
    conn: io_connect_t,
    pgt_base: u64,
    gpu_va: u64,
    size: u64,
) -> Result<(), crate::error::Rtx30Error> {
    let in_val = RTX30MmuMapRange {
        pgt_base,
        gpu_va,
        bus_address: 0,
        size,
        flags: 0,
        reserved: 0,
    };

    unsafe {
        let kr = IOConnectCallStructMethod(
            conn,
            kRTX30UCMmuUnmapRange,
            &in_val as *const _ as *const c_void,
            std::mem::size_of::<RTX30MmuMapRange>(),
            std::ptr::null_mut(),
            std::ptr::null_mut(),
        );
        if kr != KERN_SUCCESS {
            return Err(crate::error::Rtx30Error::IoKit(format!(
                "mmu_unmap_range failed: 0x{kr:x}"
            )));
        }
    }
    Ok(())
}

/// Unmap range (non-macOS stub).
#[cfg(not(target_os = "macos"))]
pub fn mmu_unmap_range(
    _conn: io_connect_t,
    _pgt_base: u64,
    _gpu_va: u64,
    _size: u64,
) -> Result<(), crate::error::Rtx30Error> {
    Err(crate::error::Rtx30Error::NotImplemented)
}

/// Submit a GSP RPC command via the IOUserClient.
#[cfg(target_os = "macos")]
pub fn gsp_rpc(
    conn: io_connect_t,
    rpc: &RTX30GspRpc,
) -> Result<RTX30GspRpc, crate::error::Rtx30Error> {
    let mut out_rpc = *rpc;
    let mut out_size = std::mem::size_of::<RTX30GspRpc>();

    unsafe {
        let kr = IOConnectCallStructMethod(
            conn,
            kRTX30UCGspRpc,
            rpc as *const _ as *const c_void,
            std::mem::size_of::<RTX30GspRpc>(),
            &mut out_rpc as *mut _ as *mut c_void,
            &mut out_size,
        );
        if kr != KERN_SUCCESS {
            return Err(crate::error::Rtx30Error::IoKit(format!(
                "gsp_rpc failed: 0x{kr:x}"
            )));
        }
    }

    Ok(out_rpc)
}

/// GSP RPC (non-macOS stub).
#[cfg(not(target_os = "macos"))]
pub fn gsp_rpc(
    _conn: io_connect_t,
    _rpc: &RTX30GspRpc,
) -> Result<RTX30GspRpc, crate::error::Rtx30Error> {
    Err(crate::error::Rtx30Error::NotImplemented)
}

/// Create a channel via the IOUserClient.
#[cfg(target_os = "macos")]
pub fn channel_create(
    conn: io_connect_t,
    engine: u32,
) -> Result<u32, crate::error::Rtx30Error> {
    let mut result: u64 = 0;
    let mut count: u32 = 1;
    unsafe {
        let kr = IOConnectCallScalarMethod(
            conn,
            kRTX30UCChannelCreate,
            &engine as *const _ as *const u64,
            1,
            &mut result as *mut _ as *mut u64,
            &mut count,
        );
        if kr != KERN_SUCCESS {
            return Err(crate::error::Rtx30Error::IoKit(format!(
                "channel_create failed: 0x{kr:x}"
            )));
        }
    }
    Ok(result as u32)
}

/// Create channel (non-macOS stub).
#[cfg(not(target_os = "macos"))]
pub fn channel_create(
    _conn: io_connect_t,
    _engine: u32,
) -> Result<u32, crate::error::Rtx30Error> {
    Err(crate::error::Rtx30Error::NotImplemented)
}

/// Get driver status via the IOUserClient.
#[cfg(target_os = "macos")]
pub fn get_status(
    conn: io_connect_t,
) -> Result<RTX30DriverStatus, crate::error::Rtx30Error> {
    let mut status = RTX30DriverStatus {
        abi_version: 0,
        num_clients: 0,
        write_enabled: 0,
        gfw_ready: 0,
        gsp_ready: 0,
        bar0_length: 0,
        version: [0; 16],
    };
    let mut out_size = std::mem::size_of::<RTX30DriverStatus>();

    unsafe {
        let kr = IOConnectCallStructMethod(
            conn,
            kRTX30UCGetStatus,
            std::ptr::null(),
            0,
            &mut status as *mut _ as *mut c_void,
            &mut out_size,
        );
        if kr != KERN_SUCCESS {
            return Err(crate::error::Rtx30Error::IoKit(format!(
                "get_status failed: 0x{kr:x}"
            )));
        }
    }

    Ok(status)
}

/// Get status (non-macOS stub).
#[cfg(not(target_os = "macos"))]
pub fn get_status(
    _conn: io_connect_t,
) -> Result<RTX30DriverStatus, crate::error::Rtx30Error> {
    Err(crate::error::Rtx30Error::NotImplemented)
}

/// Get chip info via the IOUserClient.
#[cfg(target_os = "macos")]
pub fn get_chip_info(
    conn: io_connect_t,
) -> Result<RTX30ChipInfo, crate::error::Rtx30Error> {
    let mut info = RTX30ChipInfo {
        boot0: 0,
        chipset: 0,
        revision: 0,
        vbios_size: 0,
        vbios_images: 0,
        reserved: 0,
        vram_bytes: 0,
        ptimer_ns: 0,
        chip_name: [0; 8],
    };
    let mut out_size = std::mem::size_of::<RTX30ChipInfo>();

    unsafe {
        let kr = IOConnectCallStructMethod(
            conn,
            kRTX30UCGetChipInfo,
            std::ptr::null(),
            0,
            &mut info as *mut _ as *mut c_void,
            &mut out_size,
        );
        if kr != KERN_SUCCESS {
            return Err(crate::error::Rtx30Error::IoKit(format!(
                "get_chip_info failed: 0x{kr:x}"
            )));
        }
    }

    Ok(info)
}

/// Get chip info (non-macOS stub).
#[cfg(not(target_os = "macos"))]
pub fn get_chip_info(
    _conn: io_connect_t,
) -> Result<RTX30ChipInfo, crate::error::Rtx30Error> {
    Err(crate::error::Rtx30Error::NotImplemented)
}

/// Enumerate NVIDIA GPUs visible to macOS (read-only, uses system_profiler).
#[cfg(target_os = "macos")]
pub fn enumerate_nvidia_displays() -> Result<Vec<DeviceInfo>, crate::error::Rtx30Error> {
    let out = Command::new("/usr/sbin/system_profiler")
        .args(["SPDisplaysDataType"])
        .output()
        .map_err(|_| crate::error::Rtx30Error::Internal)?;

    if !out.status.success() {
        return Err(crate::error::Rtx30Error::Internal);
    }

    let text = String::from_utf8_lossy(&out.stdout);
    parse_system_profiler_displays(&text)
}

/// Enumerate displays (non-macOS stub).
#[cfg(not(target_os = "macos"))]
pub fn enumerate_nvidia_displays() -> Result<Vec<DeviceInfo>, crate::error::Rtx30Error> {
    Err(crate::error::Rtx30Error::NotImplemented)
}

fn parse_system_profiler_displays(text: &str) -> Result<Vec<DeviceInfo>, crate::error::Rtx30Error> {
    let mut devices = Vec::new();
    let mut current_name: Option<String> = None;
    let mut vendor_id: Option<u16> = None;
    let mut device_id: Option<u16> = None;
    let mut vram_mb: Option<u64> = None;

    let flush = |devices: &mut Vec<DeviceInfo>,
                 current_name: &mut Option<String>,
                 vendor_id: &mut Option<u16>,
                 device_id: &mut Option<u16>,
                 vram_mb: &mut Option<u64>| {
        if let (Some(name), Some(vid), Some(did)) =
            (current_name.clone(), *vendor_id, *device_id)
        {
            if vid == regs::NVIDIA_VENDOR_ID {
                devices.push(DeviceInfo {
                    vendor_id: vid,
                    device_id: did,
                    name,
                    vram_bytes: vram_mb.unwrap_or(0) * 1024 * 1024,
                });
            }
        }
        *current_name = None;
        *vendor_id = None;
        *device_id = None;
        *vram_mb = None;
    };

    for line in text.lines() {
        let line = line.trim();
        if line.is_empty() {
            continue;
        }

        if line.ends_with(':')
            && !line.starts_with("Chipset Model:")
            && !line.starts_with("Displays:")
            && !line.starts_with("Vendor:")
            && !line.starts_with("Device ID:")
            && !line.starts_with("Revision ID:")
            && !line.starts_with("VRAM")
            && !line.starts_with("Type:")
            && !line.starts_with("Bus:")
            && !line.starts_with("Metal")
            && !line.starts_with("Display Serial")
            && !line.starts_with("Resolution:")
            && !line.starts_with("UI Looks")
            && !line.starts_with("Framebuffer")
            && !line.starts_with("Main Display")
            && !line.starts_with("Mirror")
            && !line.starts_with("Online")
            && !line.starts_with("Rotation")
            && !line.starts_with("Graphics/Displays")
        {
            if current_name.is_some() {
                flush(
                    &mut devices,
                    &mut current_name,
                    &mut vendor_id,
                    &mut device_id,
                    &mut vram_mb,
                );
            }
            current_name = Some(line.trim_end_matches(':').to_string());
            continue;
        }

        if let Some(v) = line.strip_prefix("Chipset Model:") {
            let name = v.trim().to_string();
            if !name.is_empty() {
                current_name = Some(name);
            }
            continue;
        }
        if let Some(v) = line.strip_prefix("Vendor:") {
            vendor_id = parse_hex_field(v);
            continue;
        }
        if let Some(v) = line.strip_prefix("Device ID:") {
            device_id = parse_hex_field(v);
            continue;
        }
        if line.starts_with("VRAM") {
            if let Some((_, rhs)) = line.split_once(':') {
                vram_mb = parse_vram_mb(rhs.trim());
            }
            continue;
        }
    }

    flush(
        &mut devices,
        &mut current_name,
        &mut vendor_id,
        &mut device_id,
        &mut vram_mb,
    );

    if devices.is_empty() {
        return Err(crate::error::Rtx30Error::NoDevice);
    }
    Ok(devices)
}

fn parse_hex_field(s: &str) -> Option<u16> {
    let s = s.trim();
    let start = s.find("0x").or_else(|| s.find("0X"))?;
    let hex: String = s[start + 2..]
        .chars()
        .take_while(|c| c.is_ascii_hexdigit())
        .collect();
    if hex.is_empty() {
        return None;
    }
    u16::from_str_radix(&hex, 16).ok()
}

fn parse_vram_mb(s: &str) -> Option<u64> {
    let parts: Vec<&str> = s.split_whitespace().collect();
    if parts.len() < 2 {
        return None;
    }
    let n: u64 = parts[0].parse().ok()?;
    match parts[1].to_ascii_uppercase().as_str() {
        "GB" => Some(n * 1024),
        "MB" => Some(n),
        _ => None,
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn parses_sample_output() {
        let sample = r#"
Graphics/Displays:

    NVIDIA GeForce RTX 3060:

      Chipset Model: NVIDIA GeForce RTX 3060
      Type: GPU
      Bus: PCIe
      VRAM (Total): 12 GB
      Vendor: NVIDIA (0x10de)
      Device ID: 0x2504
      Revision ID: 0x00a1
"#;
        let devs = parse_system_profiler_displays(sample).unwrap();
        assert_eq!(devs.len(), 1);
        assert_eq!(devs[0].vendor_id, 0x10de);
        assert_eq!(devs[0].device_id, 0x2504);
        assert_eq!(devs[0].vram_bytes, 12 * 1024 * 1024 * 1024);
    }
}
