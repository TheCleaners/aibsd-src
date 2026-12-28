use crate::ArrayMthd;
use crate::Mthd;

use crate::classes::cl90b5::mthd as cl90b5;

// parsed class NVA0B5

pub use cl90b5::Nop;

pub use cl90b5::PmTrigger;

pub use cl90b5::SetSemaphoreA;

pub use cl90b5::SetSemaphoreB;

pub use cl90b5::SetSemaphorePayload;

pub use cl90b5::SetRenderEnableA;

pub use cl90b5::SetRenderEnableB;

pub use cl90b5::SetRenderEnableC;
pub use cl90b5::SetRenderEnableCMode;

#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum SetSrcPhysModeTarget {
    LocalFb = 0x00000000,
    CoherentSysmem = 0x00000001,
    NoncoherentSysmem = 0x00000002,
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetSrcPhysMode {
    pub target: SetSrcPhysModeTarget,
}

impl Mthd for SetSrcPhysMode {
    const ADDR: u16 = 0x00000260;
    const CLASS: u16 = 0x0000a0b5;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.target as u32;
        assert!(field_u32 < (1 << 2));
        val |= field_u32;

        val
    }
}

#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum SetDstPhysModeTarget {
    LocalFb = 0x00000000,
    CoherentSysmem = 0x00000001,
    NoncoherentSysmem = 0x00000002,
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetDstPhysMode {
    pub target: SetDstPhysModeTarget,
}

impl Mthd for SetDstPhysMode {
    const ADDR: u16 = 0x00000264;
    const CLASS: u16 = 0x0000a0b5;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.target as u32;
        assert!(field_u32 < (1 << 2));
        val |= field_u32;

        val
    }
}

#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum LaunchDmaDataTransferType {
    None = 0x00000000,
    Pipelined = 0x00000001,
    NonPipelined = 0x00000002,
}
#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum LaunchDmaSemaphoreType {
    None = 0x00000000,
    ReleaseOneWordSemaphore = 0x00000001,
    ReleaseFourWordSemaphore = 0x00000002,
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
pub enum LaunchDmaBypassL2 {
    UsePteSetting = 0x00000000,
    ForceVolatile = 0x00000001,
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
    Fadd = 0x0000000a,
    Fmin = 0x0000000b,
    Fmax = 0x0000000c,
    Fmul = 0x0000000d,
    Imul = 0x0000000e,
}
#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum LaunchDmaSemaphoreReductionSign {
    Signed = 0x00000000,
    Unsigned = 0x00000001,
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct LaunchDma {
    pub data_transfer_type: LaunchDmaDataTransferType,
    pub flush_enable: bool,
    pub semaphore_type: LaunchDmaSemaphoreType,
    pub interrupt_type: LaunchDmaInterruptType,
    pub src_memory_layout: LaunchDmaSrcMemoryLayout,
    pub dst_memory_layout: LaunchDmaDstMemoryLayout,
    pub multi_line_enable: bool,
    pub remap_enable: bool,
    pub bypass_l2: LaunchDmaBypassL2,
    pub src_type: LaunchDmaSrcType,
    pub dst_type: LaunchDmaDstType,
    pub semaphore_reduction: LaunchDmaSemaphoreReduction,
    pub semaphore_reduction_sign: LaunchDmaSemaphoreReductionSign,
    pub semaphore_reduction_enable: bool,
}

impl Mthd for LaunchDma {
    const ADDR: u16 = 0x00000300;
    const CLASS: u16 = 0x0000a0b5;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.data_transfer_type as u32;
        assert!(field_u32 < (1 << 2));
        val |= field_u32;

        let field_u32 = self.flush_enable as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 2;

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

        let field_u32 = self.bypass_l2 as u32;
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

        val
    }
}

pub use cl90b5::OffsetInUpper;

pub use cl90b5::OffsetInLower;

pub use cl90b5::OffsetOutUpper;

pub use cl90b5::OffsetOutLower;

pub use cl90b5::PitchIn;

pub use cl90b5::PitchOut;

pub use cl90b5::LineLengthIn;

pub use cl90b5::LineCount;

pub use cl90b5::SetRemapConstA;

pub use cl90b5::SetRemapConstB;

pub use cl90b5::SetRemapComponents;
pub use cl90b5::SetRemapComponentsComponentSize;
pub use cl90b5::SetRemapComponentsDstW;
pub use cl90b5::SetRemapComponentsDstX;
pub use cl90b5::SetRemapComponentsDstY;
pub use cl90b5::SetRemapComponentsDstZ;
pub use cl90b5::SetRemapComponentsNumDstComponents;
pub use cl90b5::SetRemapComponentsNumSrcComponents;

pub use cl90b5::SetDstBlockSize;
pub use cl90b5::SetDstBlockSizeDepth;
pub use cl90b5::SetDstBlockSizeGobHeight;
pub use cl90b5::SetDstBlockSizeHeight;
pub use cl90b5::SetDstBlockSizeWidth;

pub use cl90b5::SetDstWidth;

pub use cl90b5::SetDstHeight;

pub use cl90b5::SetDstDepth;

pub use cl90b5::SetDstLayer;

pub use cl90b5::SetDstOrigin;

pub use cl90b5::SetSrcBlockSize;
pub use cl90b5::SetSrcBlockSizeDepth;
pub use cl90b5::SetSrcBlockSizeGobHeight;
pub use cl90b5::SetSrcBlockSizeHeight;
pub use cl90b5::SetSrcBlockSizeWidth;

pub use cl90b5::SetSrcWidth;

pub use cl90b5::SetSrcHeight;

pub use cl90b5::SetSrcDepth;

pub use cl90b5::SetSrcLayer;

pub use cl90b5::SetSrcOrigin;

pub use cl90b5::PmTriggerEnd;
