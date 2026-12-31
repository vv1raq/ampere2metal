 //! Public GA106/GA10x register names and offsets (reference: Nouveau/envytools).
 //!
 //! Only a small read-only allowlist is intended for early bring-up.
 //! Do NOT add write helpers here without a validated sequence.

 /// NVIDIA PCI vendor ID.
 pub const NVIDIA_VENDOR_ID: u16 = 0x10DE;
 /// RTX 3060 Lite GA106 (confirmed target on this machine).
 pub const RTX_3060_GA106_LITE_DEVID: u16 = 0x2504;

 // BAR0 MMIO register offsets (public reference names).
 pub const NV_PMC_BOOT_0: u32 = 0x0000_0000;
 pub const NV_PMC_BOOT_42: u32 = 0x0000_0A00; // arch-dependent, confirm before use
 pub const NV_PMC_ENABLE: u32 = 0x0000_0200;
 pub const NV_PMC_DEVICE_ENABLE: u32 = 0x0000_0600;

 pub const NV_PTIMER_TIME_0: u32 = 0x0000_9400;
 pub const NV_PTIMER_TIME_1: u32 = 0x0000_9410;

 pub const NV_PBUS_VBIOS_SCRATCH: u32 = 0x0000_1400; // scratch area base (example)

 /// Registers that are considered safe to READ for early probing.
 /// This list must stay small and reviewed.
 pub const EARLY_READ_ALLOWLIST: &[u32] = &[
     NV_PMC_BOOT_0,
     NV_PMC_ENABLE,
     NV_PMC_DEVICE_ENABLE,
     NV_PTIMER_TIME_0,
     NV_PTIMER_TIME_1,
 ];

 /// Registers that are safe to WRITE once the driver is in write mode
 /// (boot-arg rtx30_write=1). This list is intentionally small.
 pub const EARLY_WRITE_ALLOWLIST: &[u32] = &[
     NV_PBUS_BAR0_WINDOW,
     NV_PRAMIN_BASE,
     NV_PMC_INTR_EN_SET_0,
     NV_PMC_INTR_EN_CLR_0,
     NV_GSP_RPC_DATA_0,
     NV_GSP_RPC_STATUS_0,
     NV_PWR_CLK_EN_0,
     NV_PWR_RESET_0,
     NV_PBDMA_DOORBELL_0,
     NV_GPCCS_DOORBELL_0,
 ];

 // --- GA10x registers used by the driver (from rtx30_regs.h) ---

 pub const NV_PBUS_BAR0_WINDOW: u32 = 0x0000_1700;
 pub const NV_PRAMIN_BASE: u32 = 0x0070_0000;
 pub const NV_PRAMIN_SIZE: u32 = 0x0010_0000;
 pub const NV_GA102_VIDMEM_SIZE_MB: u32 = 0x0011_83A4;

 pub const NV_PMC_INTR_0: u32 = 0x0000_0100;
 pub const NV_PMC_INTR_EN_SET_0: u32 = 0x0000_0124;
 pub const NV_PMC_INTR_EN_CLR_0: u32 = 0x0000_0128;

 pub const NV_GFW_BOOT_PLM: u32 = 0x0011_8128;
 pub const NV_GFW_BOOT_PROGRESS: u32 = 0x0011_8234;

 pub const NV_GSP_RPC_BASE: u32 = 0x0012_4000;
 pub const NV_GSP_RPC_DATA_0: u32 = NV_GSP_RPC_BASE + 0x0000_0200;
 pub const NV_GSP_RPC_STATUS_0: u32 = NV_GSP_RPC_BASE + 0x0000_0300;

 pub const NV_PWR_CLK_EN_0: u32 = 0x0010_2100;
 pub const NV_PWR_RESET_0: u32 = 0x0010_2200;

 pub const NV_PBDMA_BASE: u32 = 0x0012_0000;
 pub const NV_PBDMA_DOORBELL_0: u32 = NV_PBDMA_BASE + 0x0000_0400;
 pub const NV_PBDMA_PUT_0: u32 = NV_PBDMA_BASE + 0x0000_0300;
 pub const NV_PBDMA_GET_0: u32 = NV_PBDMA_BASE + 0x0000_0310;

 pub const NV_GPCCS_BASE: u32 = 0x0012_2000;
 pub const NV_GPCCS_DOORBELL_0: u32 = NV_GPCCS_BASE + 0x0000_0300;
 pub const NV_GPCCS_RUNLIST_0: u32 = NV_GPCCS_BASE + 0x0000_0200;

 pub const NV_PFAULT_BASE: u32 = 0x0013_8000;
 pub const NV_PFAULT_INTR_0: u32 = NV_PFAULT_BASE + 0x0000_0100;

 pub const NV_ENGINE_INTR_BASE: u32 = 0x0012_0000;
 pub const NV_ENGINE_INTR_0: u32 = NV_ENGINE_INTR_BASE + 0x0000_0100;

 pub const NV_MMU_BASE: u32 = 0x0010_0000;
 pub const NV_MMU_PGTBASE_0: u32 = NV_MMU_BASE + 0x0000_0200;
 pub const NV_MMU_PAGE_SIZE: u32 = 0x0001_0000; // 64 KiB

 #[derive(Debug, Clone, Copy, PartialEq, Eq)]
 pub struct RegRead {
     pub offset: u32,
     pub value: u32,
 }

 pub fn is_allowlisted_read(offset: u32) -> bool {
     EARLY_READ_ALLOWLIST.contains(&offset)
 }

 pub fn is_allowlisted_write(offset: u32) -> bool {
     EARLY_WRITE_ALLOWLIST.contains(&offset)
 }

 pub fn reg_name(offset: u32) -> &'static str {
     match offset {
         NV_PMC_BOOT_0 => "NV_PMC_BOOT_0",
         NV_PMC_BOOT_42 => "NV_PMC_BOOT_42",
         NV_PMC_ENABLE => "NV_PMC_ENABLE",
         NV_PMC_DEVICE_ENABLE => "NV_PMC_DEVICE_ENABLE",
         NV_PTIMER_TIME_0 => "NV_PTIMER_TIME_0",
         NV_PTIMER_TIME_1 => "NV_PTIMER_TIME_1",
         NV_PBUS_BAR0_WINDOW => "NV_PBUS_BAR0_WINDOW",
         NV_PRAMIN_BASE => "NV_PRAMIN_BASE",
         NV_PMC_INTR_EN_SET_0 => "NV_PMC_INTR_EN_SET_0",
         NV_PMC_INTR_EN_CLR_0 => "NV_PMC_INTR_EN_CLR_0",
         NV_GSP_RPC_DATA_0 => "NV_GSP_RPC_DATA_0",
         NV_GSP_RPC_STATUS_0 => "NV_GSP_RPC_STATUS_0",
         NV_PWR_CLK_EN_0 => "NV_PWR_CLK_EN_0",
         NV_PWR_RESET_0 => "NV_PWR_RESET_0",
         NV_PBDMA_DOORBELL_0 => "NV_PBDMA_DOORBELL_0",
         NV_GPCCS_DOORBELL_0 => "NV_GPCCS_DOORBELL_0",
         _ => "UNKNOWN",
     }
 }

 /// Decode BOOT_0 fields (high-level; verify bit layout against envytools for GA10x).
 #[derive(Debug, Clone, Copy, PartialEq, Eq)]
 pub struct Boot0 {
     pub raw: u32,
 }

 impl Boot0 {
     pub fn new(raw: u32) -> Self {
         Self { raw }
     }

     /// Raw value; detailed field decode should be validated against GA10x rnndb.
     pub fn raw(self) -> u32 {
         self.raw
     }

     /// Chipset ID (GA102=0x172, GA103=0x173, GA104=0x174, GA106=0x176, GA107=0x177).
     pub fn chipset(self) -> u32 {
         (self.raw & 0x1ff_0000) >> 20
     }

     /// Silicon revision.
     pub fn revision(self) -> u32 {
         self.raw & 0xff
     }
 }
