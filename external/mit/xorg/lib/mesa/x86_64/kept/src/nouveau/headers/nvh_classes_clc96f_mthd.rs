use crate::ArrayMthd;
use crate::Mthd;

use crate::classes::clc86f::mthd as clc86f;

// parsed class NVC96F

#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum MemOpATlbInvalidateInvalScope {
    NonLinkTlbs = 2,
}
#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum MemOpATlbInvalidateSysmembar {
    En = 0x00000001,
    Dis = 0x00000000,
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct MemOpA {
    pub tlb_invalidate_invalidation_size: u32,
    pub tlb_invalidate_inval_scope: MemOpATlbInvalidateInvalScope,
    pub tlb_invalidate_sysmembar: MemOpATlbInvalidateSysmembar,
    pub tlb_invalidate_target_addr_lo: u32,
}

impl Mthd for MemOpA {
    const ADDR: u16 = 0x00000028;
    const CLASS: u16 = 0x0000c96f;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.tlb_invalidate_invalidation_size;
        assert!(field_u32 < (1 << 6));
        val |= field_u32;

        let field_u32 = self.tlb_invalidate_inval_scope as u32;
        assert!(field_u32 < (1 << 2));
        val |= field_u32 << 6;

        let field_u32 = self.tlb_invalidate_sysmembar as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 11;

        let field_u32 = self.tlb_invalidate_target_addr_lo;
        assert!(field_u32 < (1 << 20));
        val |= field_u32 << 12;

        val
    }
}

pub use clc86f::MemOpB;

#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum MemOpCTlbInvalidatePdb {
    One = 0x00000000,
    All = 0x00000001,
}
#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum MemOpCTlbInvalidateGpc {
    Enable = 0x00000000,
    Disable = 0x00000001,
}
#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum MemOpCTlbInvalidateReplay {
    None = 0x00000000,
}
#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum MemOpCTlbInvalidateAckType {
    None = 0x00000000,
    Globally = 0x00000001,
}
#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum MemOpCTlbInvalidatePageTableLevel {
    All = 0x00000000,
    PteOnly = 0x00000001,
    UpToPde4 = 0x00000006,
}
#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum MemOpCTlbInvalidatePdbAperture {
    VidMem = 0x00000000,
    SysMemCoherent = 0x00000002,
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct MemOpC {
    pub tlb_invalidate_pdb: MemOpCTlbInvalidatePdb,
    pub tlb_invalidate_gpc: MemOpCTlbInvalidateGpc,
    pub tlb_invalidate_replay: MemOpCTlbInvalidateReplay,
    pub tlb_invalidate_ack_type: MemOpCTlbInvalidateAckType,
    pub tlb_invalidate_page_table_level: MemOpCTlbInvalidatePageTableLevel,
    pub tlb_invalidate_pdb_aperture: MemOpCTlbInvalidatePdbAperture,
    pub tlb_invalidate_pdb_addr_lo: u32,
}

impl Mthd for MemOpC {
    const ADDR: u16 = 0x00000030;
    const CLASS: u16 = 0x0000c96f;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.tlb_invalidate_pdb as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32;

        let field_u32 = self.tlb_invalidate_gpc as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 1;

        let field_u32 = self.tlb_invalidate_replay as u32;
        assert!(field_u32 < (1 << 3));
        val |= field_u32 << 2;

        let field_u32 = self.tlb_invalidate_ack_type as u32;
        assert!(field_u32 < (1 << 2));
        val |= field_u32 << 5;

        let field_u32 = self.tlb_invalidate_page_table_level as u32;
        assert!(field_u32 < (1 << 3));
        val |= field_u32 << 7;

        let field_u32 = self.tlb_invalidate_pdb_aperture as u32;
        assert!(field_u32 < (1 << 2));
        val |= field_u32 << 10;

        let field_u32 = self.tlb_invalidate_pdb_addr_lo;
        assert!(field_u32 < (1 << 20));
        val |= field_u32 << 12;

        val
    }
}

#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum MemOpDOperation {
    MmuTlbInvalidate = 0x00000009,
    MmuTlbInvalidateTargeted = 0x0000000a,
    L2FlushDirty = 0x00000010,
    L2SysmemNcohInvalidate = 0x00000011,
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct MemOpD {
    pub tlb_invalidate_pdb_addr_hi: u32,
    pub operation: MemOpDOperation,
}

impl Mthd for MemOpD {
    const ADDR: u16 = 0x00000034;
    const CLASS: u16 = 0x0000c96f;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.tlb_invalidate_pdb_addr_hi;
        assert!(field_u32 < (1 << 27));
        val |= field_u32;

        let field_u32 = self.operation as u32;
        assert!(field_u32 < (1 << 5));
        val |= field_u32 << 27;

        val
    }
}

pub use clc86f::SemAddrLo;

pub use clc86f::SemAddrHi;

#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum SemExecuteOperation {
    Acquire = 0x00000000,
    Release = 0x00000001,
}
#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum SemExecuteReleaseWfi {
    Dis = 0x00000000,
}
#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum SemExecutePayloadSize {
    _32bit = 0x00000000,
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SemExecute {
    pub operation: SemExecuteOperation,
    pub release_wfi: SemExecuteReleaseWfi,
    pub payload_size: SemExecutePayloadSize,
}

impl Mthd for SemExecute {
    const ADDR: u16 = 0x0000006c;
    const CLASS: u16 = 0x0000c96f;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.operation as u32;
        assert!(field_u32 < (1 << 3));
        val |= field_u32;

        let field_u32 = self.release_wfi as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 20;

        let field_u32 = self.payload_size as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 24;

        val
    }
}
