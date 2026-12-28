use crate::ArrayMthd;
use crate::Mthd;

use crate::classes::clc36f::mthd as clc36f;

// parsed class NVC46F

pub use clc36f::SetObject;
pub use clc36f::SetObjectEngine;

pub use clc36f::Illegal;

pub use clc36f::Nop;

pub use clc36f::Semaphorea;

pub use clc36f::Semaphoreb;

pub use clc36f::Semaphorec;

pub use clc36f::Semaphored;
pub use clc36f::SemaphoredAcquireSwitch;
pub use clc36f::SemaphoredFormat;
pub use clc36f::SemaphoredOperation;
pub use clc36f::SemaphoredReduction;
pub use clc36f::SemaphoredReleaseSize;
pub use clc36f::SemaphoredReleaseWfi;

pub use clc36f::NonStallInterrupt;

pub use clc36f::FbFlush;

pub use clc36f::MemOpA;
pub use clc36f::MemOpATlbInvalidateSysmembar;

pub use clc36f::MemOpB;

pub use clc36f::MemOpC;
pub use clc36f::MemOpCMembarType;
pub use clc36f::MemOpCTlbInvalidateAccessType;
pub use clc36f::MemOpCTlbInvalidateAckType;
pub use clc36f::MemOpCTlbInvalidateGpc;
pub use clc36f::MemOpCTlbInvalidatePageTableLevel;
pub use clc36f::MemOpCTlbInvalidatePdb;
pub use clc36f::MemOpCTlbInvalidatePdbAperture;
pub use clc36f::MemOpCTlbInvalidateReplay;

pub use clc36f::MemOpD;
pub use clc36f::MemOpDOperation;

pub use clc36f::SetReference;

pub use clc36f::SemAddrLo;

pub use clc36f::SemAddrHi;

pub use clc36f::SemPayloadLo;

pub use clc36f::SemPayloadHi;

pub use clc36f::SemExecute;
pub use clc36f::SemExecuteAcquireSwitchTsg;
pub use clc36f::SemExecuteOperation;
pub use clc36f::SemExecutePayloadSize;
pub use clc36f::SemExecuteReduction;
pub use clc36f::SemExecuteReductionFormat;
pub use clc36f::SemExecuteReleaseTimestamp;
pub use clc36f::SemExecuteReleaseWfi;

pub use clc36f::Wfi;
pub use clc36f::WfiScope;

pub use clc36f::CrcCheck;

pub use clc36f::Yield;
pub use clc36f::YieldOp;

#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum ClearFaultedType {
    PbdmaFaulted = 0x00000000,
    EngFaulted = 0x00000001,
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct ClearFaulted {
    pub handle: u32,
    pub type_: ClearFaultedType,
}

impl Mthd for ClearFaulted {
    const ADDR: u16 = 0x00000084;
    const CLASS: u16 = 0x0000c46f;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.handle;
        assert!(field_u32 < (1 << 31));
        val |= field_u32;

        let field_u32 = self.type_ as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 31;

        val
    }
}
