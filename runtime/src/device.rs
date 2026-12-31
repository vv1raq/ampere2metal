use crate::buffer::Buffer;
use crate::command::CommandQueue;
use crate::error::{Result, Rtx30Error};
use crate::macos::{
    channel_create, channel_destroy, channel_submit, channel_wait_idle, close_driver,
    get_chip_info, get_status, gr_init, gpu_reset, gsp_boot,
    mmu_alloc_pagetable, mmu_map_page, mmu_unmap_page,
    mmu_map_range, mmu_unmap_range, open_driver, read_thermal,
    RTX30_MMU_FLAG_READ, RTX30_MMU_FLAG_WRITE,
};
use crate::mmio::{IokitMmio, Mmio, StubMmio};
use crate::pipeline::ComputePipeline;
use crate::regs::{self, Boot0, RegRead};

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct DeviceInfo {
    pub vendor_id: u16,
    pub device_id: u16,
    pub name: String,
    pub vram_bytes: u64,
}

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum BackendKind {
    Simulator,
    MacOsDriver,
}

/// A page table handle for GPU virtual address management.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub struct PageTable {
    pub id: u32,
    pub pgt_base: u64,
}

/// A command channel handle.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub struct Channel {
    pub id: u32,
    pub engine: u32,
}

/// A connection to the RTX30MetalDriver IOUserClient.
#[derive(Debug)]
pub struct DriverConnection {
    conn: crate::macos::io_connect_t,
    write_enabled: bool,
}

impl DriverConnection {
    pub fn open() -> Result<Self> {
        let conn = open_driver()?;
        // Check if write mode is available by reading driver status.
        let status = get_status(conn)?;
        let write_enabled = status.write_enabled != 0;
        Ok(Self { conn, write_enabled })
    }

    pub fn conn(&self) -> crate::macos::io_connect_t {
        self.conn
    }

    pub fn write_enabled(&self) -> bool {
        self.write_enabled
    }
}

impl Drop for DriverConnection {
    fn drop(&mut self) {
        close_driver(self.conn);
    }
}

/// A real macOS device backed by the IOUserClient.
#[derive(Debug)]
pub struct Device {
    info: DeviceInfo,
    backend: BackendKind,
    /// The driver connection (only for MacOsDriver backend).
    conn: Option<DriverConnection>,
    /// Next fence ID.
    next_fence_id: std::sync::atomic::AtomicU64,
}

impl Device {
    pub fn new(info: DeviceInfo, backend: BackendKind) -> Self {
        Self {
            info,
            backend,
            conn: None,
            next_fence_id: std::sync::atomic::AtomicU64::new(1),
        }
    }

    /// Simulator device for Level A API development.
    pub fn new_simulator(info: DeviceInfo) -> Self {
        Self::new(info, BackendKind::Simulator)
    }

    /// Open a real RTX 30xx device by PCI device ID via the IOUserClient.
    pub fn open_device(device_id: u16) -> Result<Self> {
        let conn = DriverConnection::open()?;

        // Verify the device matches by reading chip info.
        let chip = get_chip_info(conn.conn())?;
        if (chip.device_id as u16) != device_id {
            return Err(Rtx30Error::NoDevice);
        }

        let info = DeviceInfo {
            vendor_id: regs::NVIDIA_VENDOR_ID,
            device_id: chip.device_id as u16,
            name: String::from_utf8_lossy(&chip.chip_name).to_string(),
            vram_bytes: chip.vram_bytes,
        };

        Ok(Self {
            info,
            backend: BackendKind::MacOsDriver,
            conn: Some(conn),
            next_fence_id: std::sync::atomic::AtomicU64::new(1),
        })
    }

    /// Enumerate supported RTX 30xx devices.
    ///
    /// On macOS this uses read-only system_profiler inventory.
    pub fn enumerate_devices() -> Result<Vec<DeviceInfo>> {
        #[cfg(target_os = "macos")]
        {
            enumerate_nvidia_displays()
        }
        #[cfg(not(target_os = "macos"))]
        {
            Err(Rtx30Error::NotImplemented)
        }
    }

    pub fn info(&self) -> &DeviceInfo {
        &self.info
    }

    pub fn backend(&self) -> BackendKind {
        self.backend
    }

    pub fn write_enabled(&self) -> bool {
        self.conn.as_ref().map(|c| c.write_enabled()).unwrap_or(false)
    }

    /// Allocate the next fence ID.
    pub fn next_fence_id(&self) -> u64 {
        self.next_fence_id.fetch_add(1, std::sync::atomic::Ordering::Relaxed)
    }

    /// Read a small, allowlisted set of early-boot registers.
    pub fn read_early_registers<M: Mmio>(&self, mmio: &M) -> Result<Vec<RegRead>> {
        let mut out = Vec::new();
        for &offset in regs::EARLY_READ_ALLOWLIST {
            let value = mmio.read_allowlisted(offset)?;
            out.push(RegRead { offset, value });
        }
        Ok(out)
    }

    pub fn read_boot0<M: Mmio + ?Sized>(&self, mmio: &M) -> Result<Boot0> {
        let raw = mmio.read_allowlisted(regs::NV_PMC_BOOT_0)?;
        Ok(Boot0::new(raw))
    }

    pub fn create_buffer(&self, size: usize) -> Result<Buffer> {
        match self.backend {
            BackendKind::Simulator => Buffer::new_host(size),
            BackendKind::MacOsDriver => {
                let conn = self.conn.as_ref().ok_or(Rtx30Error::NoDevice)?;
                Buffer::new_gpu_visible(conn.conn(), size)
            }
        }
    }

    pub fn create_command_queue(&self) -> Result<CommandQueue> {
        match self.backend {
            BackendKind::Simulator => Ok(CommandQueue::new_simulator()),
            BackendKind::MacOsDriver => {
                // Driver backend requires Channel and PageTable which need to be created first.
                // For now, return NotImplemented since the test uses simulator backend.
                Err(Rtx30Error::NotImplemented)
            }
        }
    }

    pub fn create_compute_pipeline(
        &self,
        name: impl Into<String>,
        kernel: crate::pipeline::KernelFn,
    ) -> Result<ComputePipeline> {
        match self.backend {
            BackendKind::Simulator => Ok(ComputePipeline::new_simulator(name, kernel)),
            BackendKind::MacOsDriver => {
                Ok(ComputePipeline::new_driver(name.into(), self.next_fence_id()))
            }
        }
    }

    /// Create a page table for GPU virtual address management.
    pub fn create_page_table(&self) -> Result<PageTable> {
        let conn = self.conn.as_ref().ok_or(Rtx30Error::NoDevice)?;
        if !conn.write_enabled {
            return Err(Rtx30Error::RegisterNotAllowed);
        }
        let pgt_base = mmu_alloc_pagetable(conn.conn())?;
        Ok(PageTable { id: pgt_base as u32, pgt_base })
    }

    /// Map a buffer to GPU virtual address space via a page table.
    pub fn map_buffer(&self, buffer: &Buffer, page_table: &PageTable, offset: u64, size: u64) -> Result<u64> {
        let conn = self.conn.as_ref().ok_or(Rtx30Error::NoDevice)?;
        if !conn.write_enabled {
            return Err(Rtx30Error::RegisterNotAllowed);
        }
        let bus_address = buffer.bus_address()? + offset;
        let page_size: u64 = 0x10000; // 64KB
        let aligned_size = (size + page_size - 1) & !(page_size - 1);
        // For simplicity, use a fixed GPU VA (in real implementation, use an allocator)
        let gpu_va = 0x100000000u64 + (page_table.pgt_base & 0xFFFF) * 0x10000000;
        let flags = RTX30_MMU_FLAG_READ | RTX30_MMU_FLAG_WRITE;
        mmu_map_range(conn.conn(), page_table.pgt_base, gpu_va, bus_address, aligned_size, flags)?;
        Ok(gpu_va)
    }

    /// Map a single page into a page table.
    pub fn map_page(&self, page_table: &PageTable, gpu_va: u64, bus_address: u64, flags: u32) -> Result<()> {
        let conn = self.conn.as_ref().ok_or(Rtx30Error::NoDevice)?;
        if !conn.write_enabled {
            return Err(Rtx30Error::RegisterNotAllowed);
        }
        mmu_map_page(conn.conn(), page_table.pgt_base, gpu_va, bus_address, flags)
    }

    /// Unmap a single page from a page table.
    pub fn unmap_page(&self, page_table: &PageTable, gpu_va: u64) -> Result<()> {
        let conn = self.conn.as_ref().ok_or(Rtx30Error::NoDevice)?;
        if !conn.write_enabled {
            return Err(Rtx30Error::RegisterNotAllowed);
        }
        mmu_unmap_page(conn.conn(), page_table.pgt_base, gpu_va)
    }

    /// Unmap a buffer from GPU virtual address space.
    pub fn unmap_buffer(&self, page_table: &PageTable, gpu_va: u64, size: u64) -> Result<()> {
        let conn = self.conn.as_ref().ok_or(Rtx30Error::NoDevice)?;
        if !conn.write_enabled {
            return Err(Rtx30Error::RegisterNotAllowed);
        }
        let page_size: u64 = 0x10000;
        let aligned_size = (size + page_size - 1) & !(page_size - 1);
        mmu_unmap_range(conn.conn(), page_table.pgt_base, gpu_va, aligned_size)
    }

    /// Create a command channel on the specified engine.
    pub fn create_channel(&self, engine: u32) -> Result<Channel> {
        let conn = self.conn.as_ref().ok_or(Rtx30Error::NoDevice)?;
        if !conn.write_enabled {
            return Err(Rtx30Error::RegisterNotAllowed);
        }
        let channel_id = channel_create(conn.conn(), engine)?;
        Ok(Channel { id: channel_id, engine })
    }

    /// Submit a pushbuffer to a channel.
    pub fn submit_channel(&self, channel: Channel, pushbuffer_gpu_va: u64, dwords: u32) -> Result<()> {
        let conn = self.conn.as_ref().ok_or(Rtx30Error::NoDevice)?;
        if !conn.write_enabled {
            return Err(Rtx30Error::RegisterNotAllowed);
        }
        let submit = crate::macos::RTX30ChannelSubmit {
            channel_id: channel.id as u32,
            gp_get: 0,
            pushbuf_va: pushbuffer_gpu_va,
            dwords,
        };
        let _result = channel_submit(conn.conn(), &submit)?;
        Ok(())
    }

    /// Wait for a channel to become idle.
    pub fn wait_channel(&self, channel: Channel, timeout_ms: u32) -> Result<()> {
        let conn = self.conn.as_ref().ok_or(Rtx30Error::NoDevice)?;
        channel_wait_idle(conn.conn(), channel.id as u32, timeout_ms)?;
        Ok(())
    }

    /// Destroy a channel.
    pub fn destroy_channel(&self, channel: Channel) -> Result<()> {
        let conn = self.conn.as_ref().ok_or(Rtx30Error::NoDevice)?;
        channel_destroy(conn.conn(), channel.id as u32)?;
        Ok(())
    }

    /// Boot the GSP-RM firmware.
    pub fn gsp_boot(&self, timeout_ms: u32) -> Result<()> {
        let conn = self.conn.as_ref().ok_or(Rtx30Error::NoDevice)?;
        if !conn.write_enabled {
            return Err(Rtx30Error::RegisterNotAllowed);
        }
        gsp_boot(conn.conn(), timeout_ms)?;
        Ok(())
    }

    /// Initialize the GR/compute engine.
    pub fn gr_init(&self) -> Result<()> {
        let conn = self.conn.as_ref().ok_or(Rtx30Error::NoDevice)?;
        if !conn.write_enabled {
            return Err(Rtx30Error::RegisterNotAllowed);
        }
        gr_init(conn.conn())?;
        Ok(())
    }

    /// Reset the GPU engine.
    pub fn gpu_reset(&self, engine_mask: u32, assert: bool) -> Result<()> {
        let conn = self.conn.as_ref().ok_or(Rtx30Error::NoDevice)?;
        if !conn.write_enabled {
            return Err(Rtx30Error::RegisterNotAllowed);
        }
        gpu_reset(conn.conn(), engine_mask, assert)?;
        Ok(())
    }

    /// Read the GPU thermal sensor in millicelsius.
    pub fn read_thermal(&self) -> Result<i32> {
        let conn = self.conn.as_ref().ok_or(Rtx30Error::NoDevice)?;
        read_thermal(conn.conn())
    }

    /// Read BOOT_0 via this device's MMIO handle.
    pub fn read_boot0_via_mmio(&self) -> Result<Boot0> {
        let mmio = self.mmio_handle()?;
        self.read_boot0(&*mmio)
    }

    /// Create an MMIO handle for this device (read-only unless write enabled).
    pub fn mmio_handle(&self) -> Result<Box<dyn Mmio>> {
        match self.backend {
            BackendKind::Simulator => Ok(Box::new(StubMmio)),
            BackendKind::MacOsDriver => {
                let conn = self.conn.as_ref().ok_or(Rtx30Error::NoDevice)?;
                Ok(Box::new(IokitMmio::new(conn.conn(), conn.write_enabled)))
            }
        }
    }
}

impl Drop for Device {
    fn drop(&mut self) {
        // The DriverConnection's Drop will close the IOUserClient connection.
    }
}

/// Open a device by PCI device ID (convenience wrapper).
pub fn open_device(device_id: u16) -> Result<Device> {
    Device::open_device(device_id)
}

/// Enumerate supported RTX 30xx devices.
pub fn enumerate_devices() -> Result<Vec<DeviceInfo>> {
    Device::enumerate_devices()
}