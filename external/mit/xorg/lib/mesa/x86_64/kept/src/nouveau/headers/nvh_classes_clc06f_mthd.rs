use crate::ArrayMthd;
use crate::Mthd;

use crate::classes::clb06f::mthd as clb06f;

// parsed class NVC06F

pub use clb06f::SetObject;
pub use clb06f::SetObjectEngine;

pub use clb06f::Illegal;

pub use clb06f::Nop;

pub use clb06f::Semaphorea;

pub use clb06f::Semaphoreb;

pub use clb06f::Semaphorec;

pub use clb06f::Semaphored;
pub use clb06f::SemaphoredAcquireSwitch;
pub use clb06f::SemaphoredFormat;
pub use clb06f::SemaphoredOperation;
pub use clb06f::SemaphoredReduction;
pub use clb06f::SemaphoredReleaseSize;
pub use clb06f::SemaphoredReleaseWfi;

pub use clb06f::NonStallInterrupt;

pub use clb06f::FbFlush;

#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum MemOpATlbInvalidateSysmembar {
    En = 0x00000001,
    Dis = 0x00000000,
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct MemOpA {
    pub tlb_invalidate_cancel_target_client_unit_id: u32,
    pub tlb_invalidate_cancel_target_gpc_id: u32,
    pub tlb_invalidate_sysmembar: MemOpATlbInvalidateSysmembar,
    pub tlb_invalidate_target_addr_lo: u32,
}

impl Mthd for MemOpA {
    const ADDR: u16 = 0x00000028;
    const CLASS: u16 = 0x0000c06f;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.tlb_invalidate_cancel_target_client_unit_id;
        assert!(field_u32 < (1 << 6));
        val |= field_u32;

        let field_u32 = self.tlb_invalidate_cancel_target_gpc_id;
        assert!(field_u32 < (1 << 5));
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

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct MemOpB {
    pub tlb_invalidate_target_addr_hi: u32,
}

impl Mthd for MemOpB {
    const ADDR: u16 = 0x0000002c;
    const CLASS: u16 = 0x0000c06f;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.tlb_invalidate_target_addr_hi;

        val |= field_u32;

        val
    }
}

#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum MemOpCMembarType {
    SysMembar = 0x00000000,
    Membar = 0x00000001,
}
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
    Start = 0x00000001,
    StartAckAll = 0x00000002,
    CancelTargeted = 0x00000003,
    CancelGlobal = 0x00000004,
}
#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum MemOpCTlbInvalidateAckType {
    None = 0x00000000,
    Globally = 0x00000001,
    Intranode = 0x00000002,
}
#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum MemOpCTlbInvalidatePageTableLevel {
    All = 0x00000000,
    PteOnly = 0x00000001,
    UpToPde0 = 0x00000002,
    UpToPde1 = 0x00000003,
    UpToPde2 = 0x00000004,
    UpToPde3 = 0x00000005,
    UpToPde4 = 0x00000006,
    UpToPde5 = 0x00000007,
}
#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum MemOpCTlbInvalidatePdbAperture {
    VidMem = 0x00000000,
    SysMemCoherent = 0x00000002,
    SysMemNoncoherent = 0x00000003,
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct MemOpC {
    pub membar_type: MemOpCMembarType,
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
    const CLASS: u16 = 0x0000c06f;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.membar_type as u32;
        assert!(field_u32 < (1 << 3));
        val |= field_u32;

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
    Membar = 0x00000005,
    MmuTlbInvalidate = 0x00000009,
    MmuTlbInvalidateTargeted = 0x0000000a,
    L2PeermemInvalidate = 0x0000000d,
    L2SysmemInvalidate = 0x0000000e,
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct MemOpD {
    pub tlb_invalidate_pdb_addr_hi: u32,
    pub operation: MemOpDOperation,
}

impl Mthd for MemOpD {
    const ADDR: u16 = 0x00000034;
    const CLASS: u16 = 0x0000c06f;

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

pub use clb06f::SetReference;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct Syncpointa {
    pub payload: u32,
}

impl Mthd for Syncpointa {
    const ADDR: u16 = 0x00000070;
    const CLASS: u16 = 0x0000c06f;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.payload;

        val |= field_u32;

        val
    }
}

#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum SyncpointbOperation {
    Wait = 0x00000000,
    Incr = 0x00000001,
}
#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum SyncpointbWaitSwitch {
    Dis = 0x00000000,
    En = 0x00000001,
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct Syncpointb {
    pub operation: SyncpointbOperation,
    pub wait_switch: SyncpointbWaitSwitch,
    pub syncpt_index: u32,
}

impl Mthd for Syncpointb {
    const ADDR: u16 = 0x00000074;
    const CLASS: u16 = 0x0000c06f;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.operation as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32;

        let field_u32 = self.wait_switch as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 4;

        let field_u32 = self.syncpt_index;
        assert!(field_u32 < (1 << 12));
        val |= field_u32 << 8;

        val
    }
}

pub use clb06f::Wfi;
pub use clb06f::WfiScope;

pub use clb06f::CrcCheck;

pub use clb06f::Yield;
pub use clb06f::YieldOp;
