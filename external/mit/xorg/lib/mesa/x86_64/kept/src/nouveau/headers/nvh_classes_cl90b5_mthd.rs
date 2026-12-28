use crate::ArrayMthd;
use crate::Mthd;

use crate::classes::cl85b5::mthd as cl85b5;

// parsed class NV90B5

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct LlCmd1 {
    pub src_max_gobline_pad_policy: u32,
    pub dst_max_gobline_pad_policy: u32,
    pub src_noncrossing_boundary: u32,
    pub dst_noncrossing_boundary: u32,
    pub p2_p_1_line_traversal: u32,
    pub no_write_b14: u32,
    pub select_out_b15: u32,
    pub no_write_b15: u32,
    pub copy_type_swiz: u32,
    pub copy_type_bigmem: u32,
    pub burstsize_src: u32,
    pub burstsize_dst: u32,
    pub gobwidth_src: u32,
    pub gobwidth_dst: u32,
    pub pipelined_reads: u32,
    pub src_ctxdma: u32,
    pub dst_ctxdma: u32,
}

impl Mthd for LlCmd1 {
    const ADDR: u16 = 0x00000000;
    const CLASS: u16 = 0x000090b5;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.src_max_gobline_pad_policy;
        assert!(field_u32 < (1 << 2));
        val |= field_u32;

        let field_u32 = self.dst_max_gobline_pad_policy;
        assert!(field_u32 < (1 << 2));
        val |= field_u32 << 2;

        let field_u32 = self.src_noncrossing_boundary;
        assert!(field_u32 < (1 << 4));
        val |= field_u32 << 4;

        let field_u32 = self.dst_noncrossing_boundary;
        assert!(field_u32 < (1 << 4));
        val |= field_u32 << 8;

        let field_u32 = self.p2_p_1_line_traversal;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 12;

        let field_u32 = self.no_write_b14;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 17;

        let field_u32 = self.select_out_b15;
        assert!(field_u32 < (1 << 5));
        val |= field_u32 << 18;

        let field_u32 = self.no_write_b15;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 23;

        let field_u32 = self.copy_type_swiz;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 9;

        let field_u32 = self.copy_type_bigmem;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 10;

        let field_u32 = self.burstsize_src;
        assert!(field_u32 < (1 << 3));
        val |= field_u32 << 11;

        let field_u32 = self.burstsize_dst;
        assert!(field_u32 < (1 << 3));
        val |= field_u32 << 14;

        let field_u32 = self.gobwidth_src;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 17;

        let field_u32 = self.gobwidth_dst;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 18;

        let field_u32 = self.pipelined_reads;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 19;

        let field_u32 = self.src_ctxdma;
        assert!(field_u32 < (1 << 3));
        val |= field_u32 << 20;

        let field_u32 = self.dst_ctxdma;
        assert!(field_u32 < (1 << 3));
        val |= field_u32 << 23;

        val
    }
}

pub use cl85b5::Nop;

pub use cl85b5::PmTrigger;

#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum SetApplicationIdId {
    Normal = 0x00000001,
    LowLevelClass = 0x00000003,
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetApplicationId {
    pub id: SetApplicationIdId,
}

impl Mthd for SetApplicationId {
    const ADDR: u16 = 0x00000200;
    const CLASS: u16 = 0x000090b5;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.id as u32;

        val |= field_u32;

        val
    }
}

pub use cl85b5::SetWatchdogTimer;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetSemaphoreA {
    pub upper: u32,
}

impl Mthd for SetSemaphoreA {
    const ADDR: u16 = 0x00000240;
    const CLASS: u16 = 0x000090b5;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.upper;
        assert!(field_u32 < (1 << 8));
        val |= field_u32;

        val
    }
}

pub use cl85b5::SetSemaphoreB;

pub use cl85b5::SetSemaphorePayload;

#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum AddressingModeSrcType {
    Virtual = 0x00000000,
    Physical = 0x00000001,
}
#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum AddressingModeSrcTarget {
    LocalFb = 0x00000000,
    CoherentSysmem = 0x00000001,
    NoncoherentSysmem = 0x00000002,
}
#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum AddressingModeDstType {
    Virtual = 0x00000000,
    Physical = 0x00000001,
}
#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum AddressingModeDstTarget {
    LocalFb = 0x00000000,
    CoherentSysmem = 0x00000001,
    NoncoherentSysmem = 0x00000002,
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct AddressingMode {
    pub src_type: AddressingModeSrcType,
    pub src_target: AddressingModeSrcTarget,
    pub dst_type: AddressingModeDstType,
    pub dst_target: AddressingModeDstTarget,
}

impl Mthd for AddressingMode {
    const ADDR: u16 = 0x00000250;
    const CLASS: u16 = 0x000090b5;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.src_type as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32;

        let field_u32 = self.src_target as u32;
        assert!(field_u32 < (1 << 2));
        val |= field_u32 << 4;

        let field_u32 = self.dst_type as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 8;

        let field_u32 = self.dst_target as u32;
        assert!(field_u32 < (1 << 2));
        val |= field_u32 << 12;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetRenderEnableA {
    pub upper: u32,
}

impl Mthd for SetRenderEnableA {
    const ADDR: u16 = 0x00000254;
    const CLASS: u16 = 0x000090b5;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.upper;
        assert!(field_u32 < (1 << 8));
        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetRenderEnableB {
    pub lower: u32,
}

impl Mthd for SetRenderEnableB {
    const ADDR: u16 = 0x00000258;
    const CLASS: u16 = 0x000090b5;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.lower;

        val |= field_u32;

        val
    }
}

#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum SetRenderEnableCMode {
    False = 0x00000000,
    True = 0x00000001,
    Conditional = 0x00000002,
    RenderIfEqual = 0x00000003,
    RenderIfNotEqual = 0x00000004,
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetRenderEnableC {
    pub mode: SetRenderEnableCMode,
}

impl Mthd for SetRenderEnableC {
    const ADDR: u16 = 0x0000025C;
    const CLASS: u16 = 0x000090b5;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.mode as u32;
        assert!(field_u32 < (1 << 3));
        val |= field_u32;

        val
    }
}

pub use cl85b5::LaunchDma;
pub use cl85b5::LaunchDmaDataTransferType;
pub use cl85b5::LaunchDmaDstMemoryLayout;
pub use cl85b5::LaunchDmaInterruptType;
pub use cl85b5::LaunchDmaSemaphoreType;
pub use cl85b5::LaunchDmaSrcMemoryLayout;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct OffsetInUpper {
    pub upper: u32,
}

impl Mthd for OffsetInUpper {
    const ADDR: u16 = 0x00000400;
    const CLASS: u16 = 0x000090b5;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.upper;
        assert!(field_u32 < (1 << 8));
        val |= field_u32;

        val
    }
}

pub use cl85b5::OffsetInLower;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct OffsetOutUpper {
    pub upper: u32,
}

impl Mthd for OffsetOutUpper {
    const ADDR: u16 = 0x00000408;
    const CLASS: u16 = 0x000090b5;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.upper;
        assert!(field_u32 < (1 << 8));
        val |= field_u32;

        val
    }
}

pub use cl85b5::OffsetOutLower;

pub use cl85b5::PitchIn;

pub use cl85b5::PitchOut;

pub use cl85b5::LineLengthIn;

pub use cl85b5::LineCount;

pub use cl85b5::SetRemapConstA;

pub use cl85b5::SetRemapConstB;

pub use cl85b5::SetRemapComponents;
pub use cl85b5::SetRemapComponentsComponentSize;
pub use cl85b5::SetRemapComponentsDstW;
pub use cl85b5::SetRemapComponentsDstX;
pub use cl85b5::SetRemapComponentsDstY;
pub use cl85b5::SetRemapComponentsDstZ;
pub use cl85b5::SetRemapComponentsNumDstComponents;
pub use cl85b5::SetRemapComponentsNumSrcComponents;

pub use cl85b5::SetDstBlockSize;
pub use cl85b5::SetDstBlockSizeDepth;
pub use cl85b5::SetDstBlockSizeGobHeight;
pub use cl85b5::SetDstBlockSizeHeight;
pub use cl85b5::SetDstBlockSizeWidth;

pub use cl85b5::SetDstWidth;

pub use cl85b5::SetDstHeight;

pub use cl85b5::SetDstDepth;

pub use cl85b5::SetDstLayer;

pub use cl85b5::SetDstOrigin;

pub use cl85b5::SetSrcBlockSize;
pub use cl85b5::SetSrcBlockSizeDepth;
pub use cl85b5::SetSrcBlockSizeGobHeight;
pub use cl85b5::SetSrcBlockSizeHeight;
pub use cl85b5::SetSrcBlockSizeWidth;

pub use cl85b5::SetSrcWidth;

pub use cl85b5::SetSrcHeight;

pub use cl85b5::SetSrcDepth;

pub use cl85b5::SetSrcLayer;

pub use cl85b5::SetSrcOrigin;

pub use cl85b5::PmTriggerEnd;
