use crate::ArrayMthd;
use crate::Mthd;

// parsed class NV906F

#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum SetObjectEngine {
    Sw = 0x0000001f,
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetObject {
    pub nvclass: u32,
    pub engine: SetObjectEngine,
}

impl Mthd for SetObject {
    const ADDR: u16 = 0x00000000;
    const CLASS: u16 = 0x0000906f;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.nvclass;
        assert!(field_u32 < (1 << 16));
        val |= field_u32;

        let field_u32 = self.engine as u32;
        assert!(field_u32 < (1 << 5));
        val |= field_u32 << 16;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct Illegal {
    pub handle: u32,
}

impl Mthd for Illegal {
    const ADDR: u16 = 0x00000004;
    const CLASS: u16 = 0x0000906f;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.handle;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct Nop {
    pub handle: u32,
}

impl Mthd for Nop {
    const ADDR: u16 = 0x00000008;
    const CLASS: u16 = 0x0000906f;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.handle;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct Semaphorea {
    pub offset_upper: u32,
}

impl Mthd for Semaphorea {
    const ADDR: u16 = 0x00000010;
    const CLASS: u16 = 0x0000906f;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset_upper;
        assert!(field_u32 < (1 << 8));
        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct Semaphoreb {
    pub offset_lower: u32,
}

impl Mthd for Semaphoreb {
    const ADDR: u16 = 0x00000014;
    const CLASS: u16 = 0x0000906f;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset_lower;
        assert!(field_u32 < (1 << 30));
        val |= field_u32 << 2;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct Semaphorec {
    pub payload: u32,
}

impl Mthd for Semaphorec {
    const ADDR: u16 = 0x00000018;
    const CLASS: u16 = 0x0000906f;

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
    const CLASS: u16 = 0x0000906f;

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

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct NonStallInterrupt {
    pub handle: u32,
}

impl Mthd for NonStallInterrupt {
    const ADDR: u16 = 0x00000020;
    const CLASS: u16 = 0x0000906f;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.handle;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct FbFlush {
    pub handle: u32,
}

impl Mthd for FbFlush {
    const ADDR: u16 = 0x00000024;
    const CLASS: u16 = 0x0000906f;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.handle;

        val |= field_u32;

        val
    }
}

#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum MemOpATlbInvalidateTarget {
    VidMem = 0x00000000,
    SysMemCoherent = 0x00000002,
    SysMemNoncoherent = 0x00000003,
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct MemOpA {
    pub operand_low: u32,
    pub tlb_invalidate_addr: u32,
    pub tlb_invalidate_target: MemOpATlbInvalidateTarget,
}

impl Mthd for MemOpA {
    const ADDR: u16 = 0x00000028;
    const CLASS: u16 = 0x0000906f;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.operand_low;
        assert!(field_u32 < (1 << 30));
        val |= field_u32 << 2;

        let field_u32 = self.tlb_invalidate_addr;
        assert!(field_u32 < (1 << 28));
        val |= field_u32 << 2;

        let field_u32 = self.tlb_invalidate_target as u32;
        assert!(field_u32 < (1 << 2));
        val |= field_u32 << 30;

        val
    }
}

#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum MemOpBOperation {
    SysmembarFlush = 0x00000005,
    SoftFlush = 0x00000006,
    MmuTlbInvalidate = 0x00000009,
    L2PeermemInvalidate = 0x0000000d,
    L2SysmemInvalidate = 0x0000000e,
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
    const CLASS: u16 = 0x0000906f;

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

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetReference {
    pub count: u32,
}

impl Mthd for SetReference {
    const ADDR: u16 = 0x00000050;
    const CLASS: u16 = 0x0000906f;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.count;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct CrcCheck {
    pub value: u32,
}

impl Mthd for CrcCheck {
    const ADDR: u16 = 0x0000007c;
    const CLASS: u16 = 0x0000906f;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.value;

        val |= field_u32;

        val
    }
}

#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum YieldOp {
    Nop = 0x00000000,
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct Yield {
    pub op: YieldOp,
}

impl Mthd for Yield {
    const ADDR: u16 = 0x00000080;
    const CLASS: u16 = 0x0000906f;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.op as u32;
        assert!(field_u32 < (1 << 2));
        val |= field_u32;

        val
    }
}
