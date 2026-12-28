use crate::ArrayMthd;
use crate::Mthd;

use crate::classes::clc06f::mthd as clc06f;

// parsed class NVC36F

pub use clc06f::SetObject;
pub use clc06f::SetObjectEngine;

pub use clc06f::Illegal;

pub use clc06f::Nop;

pub use clc06f::Semaphorea;

pub use clc06f::Semaphoreb;

pub use clc06f::Semaphorec;

pub use clc06f::Semaphored;
pub use clc06f::SemaphoredAcquireSwitch;
pub use clc06f::SemaphoredFormat;
pub use clc06f::SemaphoredOperation;
pub use clc06f::SemaphoredReduction;
pub use clc06f::SemaphoredReleaseSize;
pub use clc06f::SemaphoredReleaseWfi;

pub use clc06f::NonStallInterrupt;

pub use clc06f::FbFlush;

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
    pub tlb_invalidate_cancel_mmu_engine_id: u32,
    pub tlb_invalidate_sysmembar: MemOpATlbInvalidateSysmembar,
    pub tlb_invalidate_target_addr_lo: u32,
}

impl Mthd for MemOpA {
    const ADDR: u16 = 0x00000028;
    const CLASS: u16 = 0x0000c36f;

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

pub use clc06f::MemOpB;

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
    CancelVaGlobal = 0x00000005,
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
pub enum MemOpCTlbInvalidateAccessType {
    VirtRead = 0,
    VirtWrite = 1,
    VirtAtomicStrong = 2,
    VirtRsvrvd = 3,
    VirtAtomicWeak = 4,
    VirtAtomicAll = 5,
    VirtWriteAndAtomic = 6,
    VirtAll = 7,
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
    pub tlb_invalidate_access_type: MemOpCTlbInvalidateAccessType,
    pub tlb_invalidate_page_table_level: MemOpCTlbInvalidatePageTableLevel,
    pub tlb_invalidate_pdb_aperture: MemOpCTlbInvalidatePdbAperture,
    pub tlb_invalidate_pdb_addr_lo: u32,
    pub access_counter_clr_targeted_notify_tag: u32,
}

impl Mthd for MemOpC {
    const ADDR: u16 = 0x00000030;
    const CLASS: u16 = 0x0000c36f;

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

        let field_u32 = self.tlb_invalidate_access_type as u32;
        assert!(field_u32 < (1 << 3));
        val |= field_u32 << 7;

        let field_u32 = self.tlb_invalidate_page_table_level as u32;
        assert!(field_u32 < (1 << 3));
        val |= field_u32 << 7;

        let field_u32 = self.tlb_invalidate_pdb_aperture as u32;
        assert!(field_u32 < (1 << 2));
        val |= field_u32 << 10;

        let field_u32 = self.tlb_invalidate_pdb_addr_lo;
        assert!(field_u32 < (1 << 20));
        val |= field_u32 << 12;

        let field_u32 = self.access_counter_clr_targeted_notify_tag;
        assert!(field_u32 < (1 << 20));
        val |= field_u32;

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
    const CLASS: u16 = 0x0000c36f;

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

pub use clc06f::SetReference;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SemAddrLo {
    pub offset: u32,
}

impl Mthd for SemAddrLo {
    const ADDR: u16 = 0x0000005c;
    const CLASS: u16 = 0x0000c36f;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;
        assert!(field_u32 < (1 << 30));
        val |= field_u32 << 2;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SemAddrHi {
    pub offset: u32,
}

impl Mthd for SemAddrHi {
    const ADDR: u16 = 0x00000060;
    const CLASS: u16 = 0x0000c36f;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;
        assert!(field_u32 < (1 << 8));
        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SemPayloadLo {
    pub payload: u32,
}

impl Mthd for SemPayloadLo {
    const ADDR: u16 = 0x00000064;
    const CLASS: u16 = 0x0000c36f;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.payload;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SemPayloadHi {
    pub payload: u32,
}

impl Mthd for SemPayloadHi {
    const ADDR: u16 = 0x00000068;
    const CLASS: u16 = 0x0000c36f;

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
pub enum SemExecuteOperation {
    Acquire = 0x00000000,
    Release = 0x00000001,
    AcqStrictGeq = 0x00000002,
    AcqCircGeq = 0x00000003,
    AcqAnd = 0x00000004,
    AcqNor = 0x00000005,
    Reduction = 0x00000006,
}
#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum SemExecuteAcquireSwitchTsg {
    Dis = 0x00000000,
    En = 0x00000001,
}
#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum SemExecuteReleaseWfi {
    Dis = 0x00000000,
    En = 0x00000001,
}
#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum SemExecutePayloadSize {
    _32bit = 0x00000000,
    _64bit = 0x00000001,
}
#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum SemExecuteReleaseTimestamp {
    Dis = 0x00000000,
    En = 0x00000001,
}
#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum SemExecuteReduction {
    Imin = 0x00000000,
    Imax = 0x00000001,
    Ixor = 0x00000002,
    Iand = 0x00000003,
    Ior = 0x00000004,
    Iadd = 0x00000005,
    Inc = 0x00000006,
    Dec = 0x00000007,
}
#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum SemExecuteReductionFormat {
    Signed = 0x00000000,
    Unsigned = 0x00000001,
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SemExecute {
    pub operation: SemExecuteOperation,
    pub acquire_switch_tsg: SemExecuteAcquireSwitchTsg,
    pub release_wfi: SemExecuteReleaseWfi,
    pub payload_size: SemExecutePayloadSize,
    pub release_timestamp: SemExecuteReleaseTimestamp,
    pub reduction: SemExecuteReduction,
    pub reduction_format: SemExecuteReductionFormat,
}

impl Mthd for SemExecute {
    const ADDR: u16 = 0x0000006c;
    const CLASS: u16 = 0x0000c36f;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.operation as u32;
        assert!(field_u32 < (1 << 3));
        val |= field_u32;

        let field_u32 = self.acquire_switch_tsg as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 12;

        let field_u32 = self.release_wfi as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 20;

        let field_u32 = self.payload_size as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 24;

        let field_u32 = self.release_timestamp as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 25;

        let field_u32 = self.reduction as u32;
        assert!(field_u32 < (1 << 4));
        val |= field_u32 << 27;

        let field_u32 = self.reduction_format as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 31;

        val
    }
}

#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum WfiScope {
    CurrentVeid = 0x00000000,
    All = 0x00000001,
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct Wfi {
    pub scope: WfiScope,
}

impl Mthd for Wfi {
    const ADDR: u16 = 0x00000078;
    const CLASS: u16 = 0x0000c36f;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.scope as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32;

        val
    }
}

pub use clc06f::CrcCheck;

#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum YieldOp {
    Nop = 0x00000000,
    RunlistTimeslice = 0x00000002,
    Tsg = 0x00000003,
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct Yield {
    pub op: YieldOp,
}

impl Mthd for Yield {
    const ADDR: u16 = 0x00000080;
    const CLASS: u16 = 0x0000c36f;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.op as u32;
        assert!(field_u32 < (1 << 2));
        val |= field_u32;

        val
    }
}

#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum ClearFaultedType {
    PbdmaFaulted = 0x00000000,
    EngFaulted = 0x00000001,
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct ClearFaulted {
    pub chid: u32,
    pub type_: ClearFaultedType,
}

impl Mthd for ClearFaulted {
    const ADDR: u16 = 0x00000084;
    const CLASS: u16 = 0x0000c36f;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.chid;
        assert!(field_u32 < (1 << 12));
        val |= field_u32;

        let field_u32 = self.type_ as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 31;

        val
    }
}
