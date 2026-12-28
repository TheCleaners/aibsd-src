use crate::ArrayMthd;
use crate::Mthd;

use crate::classes::clc6b5::mthd as clc6b5;

// parsed class NVC7B5

pub use clc6b5::Nop;

pub use clc6b5::PmTrigger;

#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum SetMonitoredFenceTypeType {
    MonitoredFence = 0x00000000,
    MonitoredFenceExt = 0x00000001,
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetMonitoredFenceType {
    pub type_: SetMonitoredFenceTypeType,
}

impl Mthd for SetMonitoredFenceType {
    const ADDR: u16 = 0x0000021C;
    const CLASS: u16 = 0x0000c7b5;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.type_ as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetMonitoredFenceSignalAddrBaseUpper {
    pub upper: u32,
}

impl Mthd for SetMonitoredFenceSignalAddrBaseUpper {
    const ADDR: u16 = 0x00000220;
    const CLASS: u16 = 0x0000c7b5;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.upper;
        assert!(field_u32 < (1 << 17));
        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetMonitoredFenceSignalAddrBaseLower {
    pub lower: u32,
}

impl Mthd for SetMonitoredFenceSignalAddrBaseLower {
    const ADDR: u16 = 0x00000224;
    const CLASS: u16 = 0x0000c7b5;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.lower;

        val |= field_u32;

        val
    }
}

pub use clc6b5::SetSemaphoreA;

pub use clc6b5::SetSemaphoreB;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetSemaphorePayload {
    pub payload: u32,
    pub upper_payload: u32,
}

impl Mthd for SetSemaphorePayload {
    const ADDR: u16 = 0x00000248;
    const CLASS: u16 = 0x0000c7b5;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.payload;

        val |= field_u32;

        let field_u32 = self.upper_payload;

        val |= field_u32;

        val
    }
}

pub use clc6b5::SetRenderEnableA;

pub use clc6b5::SetRenderEnableB;

pub use clc6b5::SetRenderEnableC;
pub use clc6b5::SetRenderEnableCMode;

pub use clc6b5::SetSrcPhysMode;
pub use clc6b5::SetSrcPhysModeTarget;

pub use clc6b5::SetDstPhysMode;
pub use clc6b5::SetDstPhysModeTarget;

#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum LaunchDmaDataTransferType {
    None = 0x00000000,
    Pipelined = 0x00000001,
    NonPipelined = 0x00000002,
}
#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum LaunchDmaFlushType {
    Sys = 0x00000000,
    Gl = 0x00000001,
}
#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum LaunchDmaSemaphoreType {
    None = 0x00000000,
    ReleaseSemaphoreNoTimestamp = 0x00000001,
    ReleaseSemaphoreWithTimestamp = 0x00000002,
    ReleaseConditionalIntrSemaphore = 0x00000003,
}
#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum LaunchDmaInterruptType {
    None = 0x00000000,
    Blocking = 0x00000001,
    NonBlocking = 0x00000002,
}
#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum LaunchDmaSrcMemoryLayout {
    Blocklinear = 0x00000000,
    Pitch = 0x00000001,
}
#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum LaunchDmaDstMemoryLayout {
    Blocklinear = 0x00000000,
    Pitch = 0x00000001,
}
#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum LaunchDmaSrcType {
    Virtual = 0x00000000,
    Physical = 0x00000001,
}
#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum LaunchDmaDstType {
    Virtual = 0x00000000,
    Physical = 0x00000001,
}
#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum LaunchDmaSemaphoreReduction {
    Imin = 0x00000000,
    Imax = 0x00000001,
    Ixor = 0x00000002,
    Iand = 0x00000003,
    Ior = 0x00000004,
    Iadd = 0x00000005,
    Inc = 0x00000006,
    Dec = 0x00000007,
    Invalida = 0x00000008,
    Invalidb = 0x00000009,
    Fadd = 0x0000000a,
    Fmin = 0x0000000b,
    Fmax = 0x0000000c,
    Invalidc = 0x0000000d,
    Invalidd = 0x0000000e,
    Invalide = 0x0000000f,
}
#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum LaunchDmaSemaphoreReductionSign {
    Signed = 0x00000000,
    Unsigned = 0x00000001,
}
#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum LaunchDmaVprmode {
    VprNone = 0x00000000,
    VprVid2Vid = 0x00000001,
}
#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum LaunchDmaSemaphorePayloadSize {
    OneWord = 0x00000000,
    TwoWord = 0x00000001,
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct LaunchDma {
    pub data_transfer_type: LaunchDmaDataTransferType,
    pub flush_enable: bool,
    pub flush_type: LaunchDmaFlushType,
    pub semaphore_type: LaunchDmaSemaphoreType,
    pub interrupt_type: LaunchDmaInterruptType,
    pub src_memory_layout: LaunchDmaSrcMemoryLayout,
    pub dst_memory_layout: LaunchDmaDstMemoryLayout,
    pub multi_line_enable: bool,
    pub remap_enable: bool,
    pub force_rmwdisable: bool,
    pub src_type: LaunchDmaSrcType,
    pub dst_type: LaunchDmaDstType,
    pub semaphore_reduction: LaunchDmaSemaphoreReduction,
    pub semaphore_reduction_sign: LaunchDmaSemaphoreReductionSign,
    pub semaphore_reduction_enable: bool,
    pub vprmode: LaunchDmaVprmode,
    pub reserved_start_of_copy: u32,
    pub disable_plc: bool,
    pub semaphore_payload_size: LaunchDmaSemaphorePayloadSize,
    pub reserved_err_code: u32,
}

impl Mthd for LaunchDma {
    const ADDR: u16 = 0x00000300;
    const CLASS: u16 = 0x0000c7b5;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.data_transfer_type as u32;
        assert!(field_u32 < (1 << 2));
        val |= field_u32;

        let field_u32 = self.flush_enable as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 2;

        let field_u32 = self.flush_type as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 25;

        let field_u32 = self.semaphore_type as u32;
        assert!(field_u32 < (1 << 2));
        val |= field_u32 << 3;

        let field_u32 = self.interrupt_type as u32;
        assert!(field_u32 < (1 << 2));
        val |= field_u32 << 5;

        let field_u32 = self.src_memory_layout as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 7;

        let field_u32 = self.dst_memory_layout as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 8;

        let field_u32 = self.multi_line_enable as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 9;

        let field_u32 = self.remap_enable as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 10;

        let field_u32 = self.force_rmwdisable as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 11;

        let field_u32 = self.src_type as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 12;

        let field_u32 = self.dst_type as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 13;

        let field_u32 = self.semaphore_reduction as u32;
        assert!(field_u32 < (1 << 4));
        val |= field_u32 << 14;

        let field_u32 = self.semaphore_reduction_sign as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 18;

        let field_u32 = self.semaphore_reduction_enable as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 19;

        let field_u32 = self.vprmode as u32;
        assert!(field_u32 < (1 << 2));
        val |= field_u32 << 22;

        let field_u32 = self.reserved_start_of_copy;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 24;

        let field_u32 = self.disable_plc as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 26;

        let field_u32 = self.semaphore_payload_size as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 27;

        let field_u32 = self.reserved_err_code;
        assert!(field_u32 < (1 << 4));
        val |= field_u32 << 28;

        val
    }
}

pub use clc6b5::OffsetInUpper;

pub use clc6b5::OffsetInLower;

pub use clc6b5::OffsetOutUpper;

pub use clc6b5::OffsetOutLower;

pub use clc6b5::PitchIn;

pub use clc6b5::PitchOut;

pub use clc6b5::LineLengthIn;

pub use clc6b5::LineCount;

pub use clc6b5::SetRemapConstA;

pub use clc6b5::SetRemapConstB;

pub use clc6b5::SetRemapComponents;
pub use clc6b5::SetRemapComponentsComponentSize;
pub use clc6b5::SetRemapComponentsDstW;
pub use clc6b5::SetRemapComponentsDstX;
pub use clc6b5::SetRemapComponentsDstY;
pub use clc6b5::SetRemapComponentsDstZ;
pub use clc6b5::SetRemapComponentsNumDstComponents;
pub use clc6b5::SetRemapComponentsNumSrcComponents;

pub use clc6b5::SetDstBlockSize;
pub use clc6b5::SetDstBlockSizeDepth;
pub use clc6b5::SetDstBlockSizeGobHeight;
pub use clc6b5::SetDstBlockSizeHeight;
pub use clc6b5::SetDstBlockSizeWidth;

pub use clc6b5::SetDstWidth;

pub use clc6b5::SetDstHeight;

pub use clc6b5::SetDstDepth;

pub use clc6b5::SetDstLayer;

pub use clc6b5::SetDstOrigin;

pub use clc6b5::SetSrcBlockSize;
pub use clc6b5::SetSrcBlockSizeDepth;
pub use clc6b5::SetSrcBlockSizeGobHeight;
pub use clc6b5::SetSrcBlockSizeHeight;
pub use clc6b5::SetSrcBlockSizeWidth;

pub use clc6b5::SetSrcWidth;

pub use clc6b5::SetSrcHeight;

pub use clc6b5::SetSrcDepth;

pub use clc6b5::SetSrcLayer;

pub use clc6b5::SetSrcOrigin;

pub use clc6b5::SrcOriginX;

pub use clc6b5::SrcOriginY;

pub use clc6b5::DstOriginX;

pub use clc6b5::DstOriginY;

pub use clc6b5::PmTriggerEnd;
