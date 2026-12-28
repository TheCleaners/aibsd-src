use crate::ArrayMthd;
use crate::Mthd;

use crate::classes::clc56f::mthd as clc56f;

// parsed class NVC86F

pub use clc56f::SetObject;
pub use clc56f::SetObjectEngine;

pub use clc56f::Illegal;

pub use clc56f::Nop;

pub use clc56f::Semaphorea;

pub use clc56f::Semaphoreb;

pub use clc56f::Semaphorec;

pub use clc56f::Semaphored;
pub use clc56f::SemaphoredAcquireSwitch;
pub use clc56f::SemaphoredFormat;
pub use clc56f::SemaphoredOperation;
pub use clc56f::SemaphoredReduction;
pub use clc56f::SemaphoredReleaseSize;
pub use clc56f::SemaphoredReleaseWfi;

pub use clc56f::NonStallInterrupt;

pub use clc56f::FbFlush;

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
    const CLASS: u16 = 0x0000c86f;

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
        assert!(field_u32 < (1 << 9));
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

pub use clc56f::MemOpB;

pub use clc56f::MemOpC;
pub use clc56f::MemOpCMembarType;
pub use clc56f::MemOpCTlbInvalidateAccessType;
pub use clc56f::MemOpCTlbInvalidateAckType;
pub use clc56f::MemOpCTlbInvalidateGpc;
pub use clc56f::MemOpCTlbInvalidatePageTableLevel;
pub use clc56f::MemOpCTlbInvalidatePdb;
pub use clc56f::MemOpCTlbInvalidatePdbAperture;
pub use clc56f::MemOpCTlbInvalidateReplay;

#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum MemOpDOperation {
    Membar = 0x00000005,
    MmuTlbInvalidate = 0x00000009,
    MmuTlbInvalidateTargeted = 0x0000000a,
    MmuOperation = 0x0000000b,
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
    const CLASS: u16 = 0x0000c86f;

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

pub use clc56f::SetReference;

pub use clc56f::SemAddrLo;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SemAddrHi {
    pub offset: u32,
}

impl Mthd for SemAddrHi {
    const ADDR: u16 = 0x00000060;
    const CLASS: u16 = 0x0000c86f;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;
        assert!(field_u32 < (1 << 25));
        val |= field_u32;

        val
    }
}

pub use clc56f::SemPayloadLo;

pub use clc56f::SemPayloadHi;

pub use clc56f::SemExecute;
pub use clc56f::SemExecuteAcquireSwitchTsg;
pub use clc56f::SemExecuteOperation;
pub use clc56f::SemExecutePayloadSize;
pub use clc56f::SemExecuteReduction;
pub use clc56f::SemExecuteReductionFormat;
pub use clc56f::SemExecuteReleaseTimestamp;
pub use clc56f::SemExecuteReleaseWfi;

pub use clc56f::Wfi;
pub use clc56f::WfiScope;

pub use clc56f::Yield;
pub use clc56f::YieldOp;

pub use clc56f::ClearFaulted;
pub use clc56f::ClearFaultedType;
