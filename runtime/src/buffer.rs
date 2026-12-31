use crate::error::{Result, Rtx30Error};
use crate::macos::{dma_alloc, dma_free, dma_map, dma_unmap};
use crate::macos::io_connect_t;

/// A buffer that can be either host-only (simulator) or GPU-visible (real driver).
#[derive(Debug)]
pub struct Buffer {
    kind: BufferKind,
    /// GPU virtual address if mapped via page table.
    gpu_va: Option<u64>,
    /// Page table ID if mapped.
    page_table_id: Option<u32>,
}

#[derive(Debug)]
enum BufferKind {
    /// Host-only memory used by the simulator backend.
    Host(Vec<u8>),
    /// GPU-visible memory allocated via the IOUserClient DMA path.
    GpuVisible {
        conn: io_connect_t,
        handle: u64,
        bus_address: u64,
        size: usize,
        /// Mapped user-space pointer (if mapped).
        mapped: Option<(*mut u8, usize)>,
    },
}

impl Buffer {
    /// Create a host-only buffer (simulator backend).
    pub fn new_host(size: usize) -> Result<Self> {
        if size == 0 {
            return Err(Rtx30Error::InvalidArgument);
        }
        Ok(Self {
            kind: BufferKind::Host(vec![0u8; size]),
            gpu_va: None,
            page_table_id: None,
        })
    }

    /// Create a GPU-visible buffer via the IOUserClient DMA allocation (real driver backend).
    pub fn new_gpu_visible(conn: io_connect_t, size: usize) -> Result<Self> {
        if size == 0 {
            return Err(Rtx30Error::InvalidArgument);
        }
        // Round up to page size.
        let page_size = 4096usize;
        let alloc_size = (size + page_size - 1) & !(page_size - 1);

        let (handle, bus_address) = dma_alloc(conn, alloc_size as u64)?;

        Ok(Self {
            kind: BufferKind::GpuVisible {
                conn,
                handle,
                bus_address,
                size: alloc_size,
                mapped: None,
            },
            gpu_va: None,
            page_table_id: None,
        })
    }

    pub fn size(&self) -> usize {
        match &self.kind {
            BufferKind::Host(data) => data.len(),
            BufferKind::GpuVisible { size, .. } => *size,
        }
    }

    /// Returns the GPU bus address (device-visible address) for this buffer.
    /// Only valid for GPU-visible buffers.
    pub fn bus_address(&self) -> Result<u64> {
        match &self.kind {
            BufferKind::Host(_) => Err(Rtx30Error::InvalidArgument),
            BufferKind::GpuVisible { bus_address, .. } => Ok(*bus_address),
        }
    }

    /// Returns the DMA handle for this buffer.
    pub fn handle(&self) -> Result<u64> {
        match &self.kind {
            BufferKind::Host(_) => Err(Rtx30Error::InvalidArgument),
            BufferKind::GpuVisible { handle, .. } => Ok(*handle),
        }
    }

    /// Returns the GPU virtual address if this buffer has been mapped via a page table.
    pub fn gpu_va(&self) -> Option<u64> {
        self.gpu_va
    }

    /// Map this buffer to GPU virtual address space using the provided page table.
    /// Returns the GPU virtual address.
    pub fn map_to_gpu(&mut self, page_table_id: u32, gpu_va: u64) -> u64 {
        self.gpu_va = Some(gpu_va);
        self.page_table_id = Some(page_table_id);
        gpu_va
    }

    /// Unmap this buffer from GPU virtual address space.
    pub fn unmap_from_gpu(&mut self) {
        self.gpu_va = None;
        self.page_table_id = None;
    }

    /// Returns the page table ID if this buffer is mapped.
    pub fn page_table_id(&self) -> Option<u32> {
        self.page_table_id
    }

    /// Map the buffer into the caller's address space and return a mutable slice.
    /// Only valid for GPU-visible buffers.
    pub fn map_mut(&mut self) -> Result<&mut [u8]> {
        match &mut self.kind {
            BufferKind::Host(data) => Ok(data.as_mut_slice()),
            BufferKind::GpuVisible {
                conn,
                handle,
                size,
                mapped,
                ..
            } => {
                if let Some((ptr, mapped_size)) = mapped {
                    if *mapped_size >= *size {
                        return Ok(unsafe {
                            std::slice::from_raw_parts_mut(*ptr, *size)
                        });
                    }
                }

                let (ptr, mapped_size) = dma_map(*conn, *handle as u32)?;
                *mapped = Some((ptr as *mut u8, mapped_size));
                let (ptr, mapped_size) = mapped.as_ref().unwrap();
                Ok(unsafe {
                    std::slice::from_raw_parts_mut(*ptr, *mapped_size)
                })
            }
        }
    }

    pub fn as_slice(&self) -> &[u8] {
        match &self.kind {
            BufferKind::Host(data) => data.as_slice(),
            BufferKind::GpuVisible { mapped: Some((ptr, size)), .. } => {
                unsafe { std::slice::from_raw_parts(*ptr, *size) }
            }
            BufferKind::GpuVisible { .. } => &[],
        }
    }

    pub fn as_mut_slice(&mut self) -> &mut [u8] {
        match &mut self.kind {
            BufferKind::Host(data) => data.as_mut_slice(),
            BufferKind::GpuVisible { mapped: Some((ptr, size)), .. } => {
                unsafe { std::slice::from_raw_parts_mut(*ptr, *size) }
            }
            BufferKind::GpuVisible { .. } => &mut [],
        }
    }

    pub fn write(&mut self, offset: usize, bytes: &[u8]) -> Result<()> {
        let end = offset.checked_add(bytes.len()).ok_or(Rtx30Error::InvalidArgument)?;
        if end > self.size() {
            return Err(Rtx30Error::InvalidArgument);
        }
        let dst = self.as_mut_slice();
        dst[offset..end].copy_from_slice(bytes);
        Ok(())
    }

    pub fn read(&self, offset: usize, len: usize) -> Result<&[u8]> {
        let end = offset.checked_add(len).ok_or(Rtx30Error::InvalidArgument)?;
        if end > self.size() {
            return Err(Rtx30Error::InvalidArgument);
        }
        Ok(&self.as_slice()[offset..end])
    }
}

impl Drop for Buffer {
    fn drop(&mut self) {
        if let BufferKind::GpuVisible {
            conn,
            handle,
            mapped,
            ..
        } = &mut self.kind
        {
            if let Some((ptr, size)) = mapped.take() {
                dma_unmap(*conn, *handle as u32, ptr as *mut _, size);
            }
            let _ = dma_free(*conn, *handle);
        }
    }
}
