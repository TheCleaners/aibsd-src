use crate::ArrayMthd;
use crate::Mthd;

use crate::classes::clc46f::mthd as clc46f;

// parsed class NVC56F

pub use clc46f::SetObject;
pub use clc46f::SetObjectEngine;

pub use clc46f::Illegal;

pub use clc46f::Nop;

pub use clc46f::Semaphorea;

pub use clc46f::Semaphoreb;

pub use clc46f::Semaphorec;

pub use clc46f::Semaphored;
pub use clc46f::SemaphoredAcquireSwitch;
pub use clc46f::SemaphoredFormat;
pub use clc46f::SemaphoredOperation;
pub use clc46f::SemaphoredReduction;
pub use clc46f::SemaphoredReleaseSize;
pub use clc46f::SemaphoredReleaseWfi;

pub use clc46f::NonStallInterrupt;

pub use clc46f::FbFlush;

#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum MemOpATlbInvalidateInvalScope {
    AllTlbs = 0,
    LinkTlbs = 1,
    NonLinkTlbs = 2,
    Rsvrvd = 3,
}
#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum MemOpATlbInvalidateSysmembar {
    En = 0x00000001,
    Dis = 0x00000000,
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct MemOpA {
    pub tlb_invalidate_cancel_target_client_unit_id: u32,
    pub tlb_invalidate_invalidation_size: u32,
    pub tlb_invalidate_cancel_target_gpc_id: u32,
    pub tlb_invalidate_inval_scope: MemOpATlbInvalidateInvalScope,
    pub tlb_invalidate_cancel_mmu_engine_id: u32,
    pub tlb_invalidate_sysmembar: MemOpATlbInvalidateSysmembar,
    pub tlb_invalidate_target_addr_lo: u32,
}

impl Mthd for MemOpA {
    const ADDR: u16 = 0x00000028;
    const CLASS: u16 = 0x0000c56f;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.tlb_invalidate_cancel_target_client_unit_id;
        assert!(field_u32 < (1 << 6));
        val |= field_u32;

        let field_u32 = self.tlb_invalidate_invalidation_size;
        assert!(field_u32 < (1 << 6));
        val |= field_u32;

        let field_u32 = self.tlb_invalidate_cancel_target_gpc_id;
        assert!(field_u32 < (1 << 5));
        val |= field_u32 << 6;

        let field_u32 = self.tlb_invalidate_inval_scope as u32;
        assert!(field_u32 < (1 << 2));
        val |= field_u32 << 6;

        let field_u32 = self.tlb_invalidate_cancel_mmu_engine_id;
        assert!(field_u32 < (1 << 7));
        val |= field_u32;

        let field_u32 = self.tlb_invalidate_sysmembar as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 11;

        let field_u32 = self.tlb_invalidate_target_addr_lo;
        assert!(field_u32 < (1 << 20));
        val |= field_u32 << 12;

        val
    }
}

pub use clc46f::MemOpB;

pub use clc46f::MemOpC;
pub use clc46f::MemOpCMembarType;
pub use clc46f::MemOpCTlbInvalidateAccessType;
pub use clc46f::MemOpCTlbInvalidateAckType;
pub use clc46f::MemOpCTlbInvalidateGpc;
pub use clc46f::MemOpCTlbInvalidatePageTableLevel;
pub use clc46f::MemOpCTlbInvalidatePdb;
pub use clc46f::MemOpCTlbInvalidatePdbAperture;
pub use clc46f::MemOpCTlbInvalidateReplay;

pub use clc46f::MemOpD;
pub use clc46f::MemOpDOperation;

pub use clc46f::SetReference;

pub use clc46f::SemAddrLo;

pub use clc46f::SemAddrHi;

pub use clc46f::SemPayloadLo;

pub use clc46f::SemPayloadHi;

pub use clc46f::SemExecute;
pub use clc46f::SemExecuteAcquireSwitchTsg;
pub use clc46f::SemExecuteOperation;
pub use clc46f::SemExecutePayloadSize;
pub use clc46f::SemExecuteReduction;
pub use clc46f::SemExecuteReductionFormat;
pub use clc46f::SemExecuteReleaseTimestamp;
pub use clc46f::SemExecuteReleaseWfi;

pub use clc46f::Wfi;
pub use clc46f::WfiScope;

#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum YieldOp {
    Nop = 0x00000000,
    Tsg = 0x00000003,
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct Yield {
    pub op: YieldOp,
}

impl Mthd for Yield {
    const ADDR: u16 = 0x00000080;
    const CLASS: u16 = 0x0000c56f;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.op as u32;
        assert!(field_u32 < (1 << 2));
        val |= field_u32;

        val
    }
}

pub use clc46f::ClearFaulted;
pub use clc46f::ClearFaultedType;
