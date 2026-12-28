use crate::ArrayMthd;
use crate::Mthd;

use crate::classes::cla26f::mthd as cla26f;

// parsed class NVB06F

pub use cla26f::SetObject;
pub use cla26f::SetObjectEngine;

pub use cla26f::Illegal;

pub use cla26f::Nop;

pub use cla26f::Semaphorea;

pub use cla26f::Semaphoreb;

pub use cla26f::Semaphorec;

#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum SemaphoredOperation {
    Acquire = 0x00000001,
    Release = 0x00000002,
    AcqGeq = 0x00000004,
    AcqAnd = 0x00000008,
    Reduction = 0x00000010,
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
#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum SemaphoredReduction {
    Min = 0x00000000,
    Max = 0x00000001,
    Xor = 0x00000002,
    And = 0x00000003,
    Or = 0x00000004,
    Add = 0x00000005,
    Inc = 0x00000006,
    Dec = 0x00000007,
}
#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum SemaphoredFormat {
    Signed = 0x00000000,
    Unsigned = 0x00000001,
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct Semaphored {
    pub operation: SemaphoredOperation,
    pub acquire_switch: SemaphoredAcquireSwitch,
    pub release_wfi: SemaphoredReleaseWfi,
    pub release_size: SemaphoredReleaseSize,
    pub reduction: SemaphoredReduction,
    pub format: SemaphoredFormat,
}

impl Mthd for Semaphored {
    const ADDR: u16 = 0x0000001C;
    const CLASS: u16 = 0x0000b06f;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.operation as u32;
        assert!(field_u32 < (1 << 5));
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

        let field_u32 = self.reduction as u32;
        assert!(field_u32 < (1 << 4));
        val |= field_u32 << 27;

        let field_u32 = self.format as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 31;

        val
    }
}

pub use cla26f::NonStallInterrupt;

pub use cla26f::FbFlush;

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
pub enum MemOpCTlbInvalidateTarget {
    VidMem = 0x00000000,
    SysMemCoherent = 0x00000002,
    SysMemNoncoherent = 0x00000003,
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct MemOpC {
    pub operand_low: u32,
    pub tlb_invalidate_pdb: MemOpCTlbInvalidatePdb,
    pub tlb_invalidate_gpc: MemOpCTlbInvalidateGpc,
    pub tlb_invalidate_target: MemOpCTlbInvalidateTarget,
    pub tlb_invalidate_addr_lo: u32,
}

impl Mthd for MemOpC {
    const ADDR: u16 = 0x00000030;
    const CLASS: u16 = 0x0000b06f;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.operand_low;
        assert!(field_u32 < (1 << 30));
        val |= field_u32 << 2;

        let field_u32 = self.tlb_invalidate_pdb as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32;

        let field_u32 = self.tlb_invalidate_gpc as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 1;

        let field_u32 = self.tlb_invalidate_target as u32;
        assert!(field_u32 < (1 << 2));
        val |= field_u32 << 10;

        let field_u32 = self.tlb_invalidate_addr_lo;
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
    L2PeermemInvalidate = 0x0000000d,
    L2SysmemInvalidate = 0x0000000e,
    L2CleanComptags = 0x0000000f,
    L2FlushDirty = 0x00000010,
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct MemOpD {
    pub operand_high: u32,
    pub operation: MemOpDOperation,
    pub tlb_invalidate_addr_hi: u32,
}

impl Mthd for MemOpD {
    const ADDR: u16 = 0x00000034;
    const CLASS: u16 = 0x0000b06f;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.operand_high;
        assert!(field_u32 < (1 << 8));
        val |= field_u32;

        let field_u32 = self.operation as u32;
        assert!(field_u32 < (1 << 5));
        val |= field_u32 << 27;

        let field_u32 = self.tlb_invalidate_addr_hi;
        assert!(field_u32 < (1 << 8));
        val |= field_u32;

        val
    }
}

pub use cla26f::SetReference;

#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum WfiScope {
    All = 0x00000001,
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct Wfi {
    pub scope: WfiScope,
}

impl Mthd for Wfi {
    const ADDR: u16 = 0x00000078;
    const CLASS: u16 = 0x0000b06f;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.scope as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32;

        val
    }
}

pub use cla26f::CrcCheck;

#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum YieldOp {
    Nop = 0x00000000,
    PbdmaTimeslice = 0x00000001,
    RunlistTimeslice = 0x00000002,
    Tsg = 0x00000003,
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct Yield {
    pub op: YieldOp,
}

impl Mthd for Yield {
    const ADDR: u16 = 0x00000080;
    const CLASS: u16 = 0x0000b06f;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.op as u32;
        assert!(field_u32 < (1 << 2));
        val |= field_u32;

        val
    }
}
