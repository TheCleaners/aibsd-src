use crate::ArrayMthd;
use crate::Mthd;

use crate::classes::cla06f::mthd as cla06f;

// parsed class NVA16F

pub use cla06f::SetObject;
pub use cla06f::SetObjectEngine;

pub use cla06f::Illegal;

pub use cla06f::Nop;

pub use cla06f::Semaphorea;

pub use cla06f::Semaphoreb;

pub use cla06f::Semaphorec;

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
    const CLASS: u16 = 0x0000a16f;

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

pub use cla06f::NonStallInterrupt;

pub use cla06f::FbFlush;

pub use cla06f::MemOpA;
pub use cla06f::MemOpATlbInvalidateTarget;

pub use cla06f::MemOpB;
pub use cla06f::MemOpBMmuTlbInvalidateGpc;
pub use cla06f::MemOpBMmuTlbInvalidatePdb;
pub use cla06f::MemOpBOperation;

pub use cla06f::SetReference;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct Wfi {
    pub handle: u32,
}

impl Mthd for Wfi {
    const ADDR: u16 = 0x00000078;
    const CLASS: u16 = 0x0000a16f;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.handle;

        val |= field_u32;

        val
    }
}

pub use cla06f::CrcCheck;

pub use cla06f::Yield;
pub use cla06f::YieldOp;
