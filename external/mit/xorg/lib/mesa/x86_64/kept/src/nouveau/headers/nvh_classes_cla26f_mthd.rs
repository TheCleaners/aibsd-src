use crate::ArrayMthd;
use crate::Mthd;

use crate::classes::cla16f::mthd as cla16f;

// parsed class NVA26F

pub use cla16f::SetObject;
pub use cla16f::SetObjectEngine;

pub use cla16f::Illegal;

pub use cla16f::Nop;

pub use cla16f::Semaphorea;

pub use cla16f::Semaphoreb;

pub use cla16f::Semaphorec;

#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum SemaphoredOperation {
    Acquire = 0x00000001,
    Release = 0x00000002,
    AcqGeq = 0x00000004,
    AcqAnd = 0x00000008,
}
#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum SemaphoredAcquireSwitch {
    Disabled = 0x00000000,
    Enabled = 0x00000001,
}
#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum SemaphoredReleaseWfi {
    En = 0x00000000,
    Dis = 0x00000001,
}
#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum SemaphoredReleaseSize {
    _16byte = 0x00000000,
    _4byte = 0x00000001,
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct Semaphored {
    pub operation: SemaphoredOperation,
    pub acquire_switch: SemaphoredAcquireSwitch,
    pub release_wfi: SemaphoredReleaseWfi,
    pub release_size: SemaphoredReleaseSize,
}

impl Mthd for Semaphored {
    const ADDR: u16 = 0x0000001C;
    const CLASS: u16 = 0x0000a26f;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.operation as u32;
        assert!(field_u32 < (1 << 4));
        val |= field_u32;

        let field_u32 = self.acquire_switch as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 12;

        let field_u32 = self.release_wfi as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 20;

        let field_u32 = self.release_size as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 24;

        val
    }
}

pub use cla16f::NonStallInterrupt;

pub use cla16f::FbFlush;

pub use cla16f::MemOpA;
pub use cla16f::MemOpATlbInvalidateTarget;

#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum MemOpBOperation {
    SysmembarFlush = 0x00000005,
    MmuTlbInvalidate = 0x00000009,
    L2InvalidateCleanLines = 0x0000000e,
    L2CleanComptags = 0x0000000f,
    L2FlushDirty = 0x00000010,
}
#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum MemOpBMmuTlbInvalidatePdb {
    One = 0x00000000,
    All = 0x00000001,
}
#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum MemOpBMmuTlbInvalidateGpc {
    Enable = 0x00000000,
    Disable = 0x00000001,
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct MemOpB {
    pub operand_high: u32,
    pub operation: MemOpBOperation,
    pub mmu_tlb_invalidate_pdb: MemOpBMmuTlbInvalidatePdb,
    pub mmu_tlb_invalidate_gpc: MemOpBMmuTlbInvalidateGpc,
}

impl Mthd for MemOpB {
    const ADDR: u16 = 0x0000002c;
    const CLASS: u16 = 0x0000a26f;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.operand_high;
        assert!(field_u32 < (1 << 8));
        val |= field_u32;

        let field_u32 = self.operation as u32;
        assert!(field_u32 < (1 << 5));
        val |= field_u32 << 27;

        let field_u32 = self.mmu_tlb_invalidate_pdb as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32;

        let field_u32 = self.mmu_tlb_invalidate_gpc as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 1;

        val
    }
}

pub use cla16f::SetReference;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct Syncpointa {
    pub payload: u32,
}

impl Mthd for Syncpointa {
    const ADDR: u16 = 0x00000070;
    const CLASS: u16 = 0x0000a26f;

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
    BaseAdd = 0x00000002,
    BaseWrite = 0x00000003,
}
#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum SyncpointbWaitSwitch {
    Dis = 0x00000000,
    En = 0x00000001,
}
#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum SyncpointbBase {
    Dis = 0x00000000,
    En = 0x00000001,
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct Syncpointb {
    pub operation: SyncpointbOperation,
    pub wait_switch: SyncpointbWaitSwitch,
    pub base: SyncpointbBase,
    pub syncpt_index: u32,
    pub base_index: u32,
}

impl Mthd for Syncpointb {
    const ADDR: u16 = 0x00000074;
    const CLASS: u16 = 0x0000a26f;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.operation as u32;
        assert!(field_u32 < (1 << 2));
        val |= field_u32;

        let field_u32 = self.wait_switch as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 4;

        let field_u32 = self.base as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 5;

        let field_u32 = self.syncpt_index;
        assert!(field_u32 < (1 << 8));
        val |= field_u32 << 8;

        let field_u32 = self.base_index;
        assert!(field_u32 < (1 << 6));
        val |= field_u32 << 20;

        val
    }
}

pub use cla16f::Wfi;

pub use cla16f::CrcCheck;

pub use cla16f::Yield;
pub use cla16f::YieldOp;
