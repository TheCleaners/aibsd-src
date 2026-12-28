use crate::ArrayMthd;
use crate::Mthd;

use crate::classes::clc9b5::mthd as clc9b5;

// parsed class NVCAB5

pub use clc9b5::Nop;

pub use clc9b5::PmTrigger;

pub use clc9b5::SetMonitoredFenceType;
pub use clc9b5::SetMonitoredFenceTypeType;

pub use clc9b5::SetMonitoredFenceSignalAddrBaseUpper;

pub use clc9b5::SetMonitoredFenceSignalAddrBaseLower;

pub use clc9b5::SetSemaphoreA;

pub use clc9b5::SetSemaphoreB;

pub use clc9b5::SetSemaphorePayload;

pub use clc9b5::SetRenderEnableA;

pub use clc9b5::SetRenderEnableB;

pub use clc9b5::SetRenderEnableC;
pub use clc9b5::SetRenderEnableCMode;

pub use clc9b5::SetSrcPhysMode;
pub use clc9b5::SetSrcPhysModeTarget;

pub use clc9b5::SetDstPhysMode;
pub use clc9b5::SetDstPhysModeTarget;

#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum LaunchDmaDataTransferType {
    None = 0x00000000,
    Pipelined = 0x00000001,
    NonPipelined = 0x00000002,
    Prefetch = 0x00000003,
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
pub enum LaunchDmaCopyType {
    Prot2Prot = 0x00000000,
    Secure = 0x00000001,
    Nonprot2Nonprot = 0x00000002,
    Reserved = 0x00000003,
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
    pub src_type: LaunchDmaSrcType,
    pub dst_type: LaunchDmaDstType,
    pub semaphore_reduction: LaunchDmaSemaphoreReduction,
    pub semaphore_reduction_sign: LaunchDmaSemaphoreReductionSign,
    pub semaphore_reduction_enable: bool,
    pub copy_type: LaunchDmaCopyType,
    pub vprmode: LaunchDmaVprmode,
    pub memory_scrub_enable: bool,
    pub reserved_start_of_copy: u32,
    pub disable_plc: bool,
    pub semaphore_payload_size: LaunchDmaSemaphorePayloadSize,
    pub reserved_err_code: u32,
}

impl Mthd for LaunchDma {
    const ADDR: u16 = 0x00000300;
    const CLASS: u16 = 0x0000cab5;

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

        let field_u32 = self.copy_type as u32;
        assert!(field_u32 < (1 << 2));
        val |= field_u32 << 20;

        let field_u32 = self.vprmode as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 22;

        let field_u32 = self.memory_scrub_enable as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 23;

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

pub use clc9b5::OffsetInUpper;

pub use clc9b5::OffsetInLower;

pub use clc9b5::OffsetOutUpper;

pub use clc9b5::OffsetOutLower;

pub use clc9b5::PitchIn;

pub use clc9b5::PitchOut;

pub use clc9b5::LineLengthIn;

pub use clc9b5::LineCount;

pub use clc9b5::SetSecureCopyMode;
pub use clc9b5::SetSecureCopyModeMode;

pub use clc9b5::SetDecryptAuthTagCompareAddrUpper;

pub use clc9b5::SetDecryptAuthTagCompareAddrLower;

pub use clc9b5::SetEncryptAuthTagAddrUpper;

pub use clc9b5::SetEncryptAuthTagAddrLower;

pub use clc9b5::SetEncryptIvAddrUpper;

pub use clc9b5::SetEncryptIvAddrLower;

pub use clc9b5::SetMemoryScrubParameters;

pub use clc9b5::SetRemapConstA;

pub use clc9b5::SetRemapConstB;

pub use clc9b5::SetRemapComponents;
pub use clc9b5::SetRemapComponentsComponentSize;
pub use clc9b5::SetRemapComponentsDstW;
pub use clc9b5::SetRemapComponentsDstX;
pub use clc9b5::SetRemapComponentsDstY;
pub use clc9b5::SetRemapComponentsDstZ;
pub use clc9b5::SetRemapComponentsNumDstComponents;
pub use clc9b5::SetRemapComponentsNumSrcComponents;

#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum SetDstBlockSizeWidth {
    OneGob = 0x00000000,
}
#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum SetDstBlockSizeHeight {
    OneGob = 0x00000000,
    TwoGobs = 0x00000001,
    FourGobs = 0x00000002,
    EightGobs = 0x00000003,
    SixteenGobs = 0x00000004,
    ThirtytwoGobs = 0x00000005,
}
#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum SetDstBlockSizeDepth {
    OneGob = 0x00000000,
    TwoGobs = 0x00000001,
    FourGobs = 0x00000002,
    EightGobs = 0x00000003,
    SixteenGobs = 0x00000004,
    ThirtytwoGobs = 0x00000005,
}
#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum SetDstBlockSizeGobHeight {
    GobHeightFermi8 = 0x00000001,
}
#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum SetDstBlockSizeKindBpp {
    Bl32 = 0x00000000,
    Bl8 = 0x00000001,
    Bl16 = 0x00000002,
    Bl24 = 0x00000003,
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetDstBlockSize {
    pub width: SetDstBlockSizeWidth,
    pub height: SetDstBlockSizeHeight,
    pub depth: SetDstBlockSizeDepth,
    pub gob_height: SetDstBlockSizeGobHeight,
    pub kind_bpp: SetDstBlockSizeKindBpp,
}

impl Mthd for SetDstBlockSize {
    const ADDR: u16 = 0x0000070C;
    const CLASS: u16 = 0x0000cab5;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.width as u32;
        assert!(field_u32 < (1 << 4));
        val |= field_u32;

        let field_u32 = self.height as u32;
        assert!(field_u32 < (1 << 4));
        val |= field_u32 << 4;

        let field_u32 = self.depth as u32;
        assert!(field_u32 < (1 << 4));
        val |= field_u32 << 8;

        let field_u32 = self.gob_height as u32;
        assert!(field_u32 < (1 << 4));
        val |= field_u32 << 12;

        let field_u32 = self.kind_bpp as u32;
        assert!(field_u32 < (1 << 2));
        val |= field_u32 << 16;

        val
    }
}

pub use clc9b5::SetDstWidth;

pub use clc9b5::SetDstHeight;

pub use clc9b5::SetDstDepth;

pub use clc9b5::SetDstLayer;

pub use clc9b5::SetDstOrigin;

#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum SetSrcBlockSizeWidth {
    OneGob = 0x00000000,
}
#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum SetSrcBlockSizeHeight {
    OneGob = 0x00000000,
    TwoGobs = 0x00000001,
    FourGobs = 0x00000002,
    EightGobs = 0x00000003,
    SixteenGobs = 0x00000004,
    ThirtytwoGobs = 0x00000005,
}
#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum SetSrcBlockSizeDepth {
    OneGob = 0x00000000,
    TwoGobs = 0x00000001,
    FourGobs = 0x00000002,
    EightGobs = 0x00000003,
    SixteenGobs = 0x00000004,
    ThirtytwoGobs = 0x00000005,
}
#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum SetSrcBlockSizeGobHeight {
    GobHeightFermi8 = 0x00000001,
}
#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum SetSrcBlockSizeKindBpp {
    Bl32 = 0x00000000,
    Bl8 = 0x00000001,
    Bl16 = 0x00000002,
    Bl24 = 0x00000003,
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetSrcBlockSize {
    pub width: SetSrcBlockSizeWidth,
    pub height: SetSrcBlockSizeHeight,
    pub depth: SetSrcBlockSizeDepth,
    pub gob_height: SetSrcBlockSizeGobHeight,
    pub kind_bpp: SetSrcBlockSizeKindBpp,
}

impl Mthd for SetSrcBlockSize {
    const ADDR: u16 = 0x00000728;
    const CLASS: u16 = 0x0000cab5;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.width as u32;
        assert!(field_u32 < (1 << 4));
        val |= field_u32;

        let field_u32 = self.height as u32;
        assert!(field_u32 < (1 << 4));
        val |= field_u32 << 4;

        let field_u32 = self.depth as u32;
        assert!(field_u32 < (1 << 4));
        val |= field_u32 << 8;

        let field_u32 = self.gob_height as u32;
        assert!(field_u32 < (1 << 4));
        val |= field_u32 << 12;

        let field_u32 = self.kind_bpp as u32;
        assert!(field_u32 < (1 << 2));
        val |= field_u32 << 16;

        val
    }
}

pub use clc9b5::SetSrcWidth;

pub use clc9b5::SetSrcHeight;

pub use clc9b5::SetSrcDepth;

pub use clc9b5::SetSrcLayer;

pub use clc9b5::SetSrcOrigin;

pub use clc9b5::SrcOriginX;

pub use clc9b5::SrcOriginY;

pub use clc9b5::DstOriginX;

pub use clc9b5::DstOriginY;

pub use clc9b5::PmTriggerEnd;
