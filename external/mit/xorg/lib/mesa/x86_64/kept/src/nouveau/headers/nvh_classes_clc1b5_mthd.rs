use crate::ArrayMthd;
use crate::Mthd;

use crate::classes::clb0b5::mthd as clb0b5;

// parsed class NVC1B5

pub use clb0b5::Nop;

pub use clb0b5::PmTrigger;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetSemaphoreA {
    pub upper: u32,
}

impl Mthd for SetSemaphoreA {
    const ADDR: u16 = 0x00000240;
    const CLASS: u16 = 0x0000c1b5;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.upper;
        assert!(field_u32 < (1 << 17));
        val |= field_u32;

        val
    }
}

pub use clb0b5::SetSemaphoreB;

pub use clb0b5::SetSemaphorePayload;

pub use clb0b5::SetRenderEnableA;

pub use clb0b5::SetRenderEnableB;

pub use clb0b5::SetRenderEnableC;
pub use clb0b5::SetRenderEnableCMode;

pub use clb0b5::SetSrcPhysMode;
pub use clb0b5::SetSrcPhysModeTarget;

pub use clb0b5::SetDstPhysMode;
pub use clb0b5::SetDstPhysModeTarget;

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
}
#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum LaunchDmaSemaphoreReductionSign {
    Signed = 0x00000000,
    Unsigned = 0x00000001,
}
#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum LaunchDmaSrcBypassL2 {
    UsePteSetting = 0x00000000,
    ForceVolatile = 0x00000001,
}
#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum LaunchDmaDstBypassL2 {
    UsePteSetting = 0x00000000,
    ForceVolatile = 0x00000001,
}
#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum LaunchDmaVprmode {
    VprNone = 0x00000000,
    VprVid2Vid = 0x00000001,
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
    pub force_rmwdisable: bool,
    pub src_type: LaunchDmaSrcType,
    pub dst_type: LaunchDmaDstType,
    pub semaphore_reduction: LaunchDmaSemaphoreReduction,
    pub semaphore_reduction_sign: LaunchDmaSemaphoreReductionSign,
    pub semaphore_reduction_enable: bool,
    pub src_bypass_l2: LaunchDmaSrcBypassL2,
    pub dst_bypass_l2: LaunchDmaDstBypassL2,
    pub vprmode: LaunchDmaVprmode,
    pub reserved_start_of_copy: u32,
    pub reserved_err_code: u32,
}

impl Mthd for LaunchDma {
    const ADDR: u16 = 0x00000300;
    const CLASS: u16 = 0x0000c1b5;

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

        let field_u32 = self.src_bypass_l2 as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 20;

        let field_u32 = self.dst_bypass_l2 as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 21;

        let field_u32 = self.vprmode as u32;
        assert!(field_u32 < (1 << 2));
        val |= field_u32 << 22;

        let field_u32 = self.reserved_start_of_copy;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 24;

        let field_u32 = self.reserved_err_code;
        assert!(field_u32 < (1 << 4));
        val |= field_u32 << 28;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct OffsetInUpper {
    pub upper: u32,
}

impl Mthd for OffsetInUpper {
    const ADDR: u16 = 0x00000400;
    const CLASS: u16 = 0x0000c1b5;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.upper;
        assert!(field_u32 < (1 << 17));
        val |= field_u32;

        val
    }
}

pub use clb0b5::OffsetInLower;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct OffsetOutUpper {
    pub upper: u32,
}

impl Mthd for OffsetOutUpper {
    const ADDR: u16 = 0x00000408;
    const CLASS: u16 = 0x0000c1b5;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.upper;
        assert!(field_u32 < (1 << 17));
        val |= field_u32;

        val
    }
}

pub use clb0b5::OffsetOutLower;

pub use clb0b5::PitchIn;

pub use clb0b5::PitchOut;

pub use clb0b5::LineLengthIn;

pub use clb0b5::LineCount;

pub use clb0b5::SetRemapConstA;

pub use clb0b5::SetRemapConstB;

pub use clb0b5::SetRemapComponents;
pub use clb0b5::SetRemapComponentsComponentSize;
pub use clb0b5::SetRemapComponentsDstW;
pub use clb0b5::SetRemapComponentsDstX;
pub use clb0b5::SetRemapComponentsDstY;
pub use clb0b5::SetRemapComponentsDstZ;
pub use clb0b5::SetRemapComponentsNumDstComponents;
pub use clb0b5::SetRemapComponentsNumSrcComponents;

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

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetDstBlockSize {
    pub width: SetDstBlockSizeWidth,
    pub height: SetDstBlockSizeHeight,
    pub depth: SetDstBlockSizeDepth,
    pub gob_height: SetDstBlockSizeGobHeight,
}

impl Mthd for SetDstBlockSize {
    const ADDR: u16 = 0x0000070C;
    const CLASS: u16 = 0x0000c1b5;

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

        val
    }
}

pub use clb0b5::SetDstWidth;

pub use clb0b5::SetDstHeight;

pub use clb0b5::SetDstDepth;

pub use clb0b5::SetDstLayer;

pub use clb0b5::SetDstOrigin;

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

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetSrcBlockSize {
    pub width: SetSrcBlockSizeWidth,
    pub height: SetSrcBlockSizeHeight,
    pub depth: SetSrcBlockSizeDepth,
    pub gob_height: SetSrcBlockSizeGobHeight,
}

impl Mthd for SetSrcBlockSize {
    const ADDR: u16 = 0x00000728;
    const CLASS: u16 = 0x0000c1b5;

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

        val
    }
}

pub use clb0b5::SetSrcWidth;

pub use clb0b5::SetSrcHeight;

pub use clb0b5::SetSrcDepth;

pub use clb0b5::SetSrcLayer;

pub use clb0b5::SetSrcOrigin;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SrcOriginX {
    pub value: u32,
}

impl Mthd for SrcOriginX {
    const ADDR: u16 = 0x00000744;
    const CLASS: u16 = 0x0000c1b5;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.value;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SrcOriginY {
    pub value: u32,
}

impl Mthd for SrcOriginY {
    const ADDR: u16 = 0x00000748;
    const CLASS: u16 = 0x0000c1b5;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.value;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct DstOriginX {
    pub value: u32,
}

impl Mthd for DstOriginX {
    const ADDR: u16 = 0x0000074C;
    const CLASS: u16 = 0x0000c1b5;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.value;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct DstOriginY {
    pub value: u32,
}

impl Mthd for DstOriginY {
    const ADDR: u16 = 0x00000750;
    const CLASS: u16 = 0x0000c1b5;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.value;

        val |= field_u32;

        val
    }
}

pub use clb0b5::PmTriggerEnd;
