use crate::ArrayMthd;
use crate::Mthd;

// parsed class NV85B5

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct Nop {
    pub parameter: u32,
}

impl Mthd for Nop {
    const ADDR: u16 = 0x00000100;
    const CLASS: u16 = 0x000085b5;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.parameter;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct PmTrigger {
    pub v: u32,
}

impl Mthd for PmTrigger {
    const ADDR: u16 = 0x00000140;
    const CLASS: u16 = 0x000085b5;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.v;

        val |= field_u32;

        val
    }
}

#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum SetApplicationIdId {
    Normal = 0x00000001,
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetApplicationId {
    pub id: SetApplicationIdId,
}

impl Mthd for SetApplicationId {
    const ADDR: u16 = 0x00000200;
    const CLASS: u16 = 0x000085b5;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.id as u32;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetWatchdogTimer {
    pub timer: u32,
}

impl Mthd for SetWatchdogTimer {
    const ADDR: u16 = 0x00000204;
    const CLASS: u16 = 0x000085b5;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.timer;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetSemaphoreA {
    pub upper: u32,
    pub ctx_dma: u32,
}

impl Mthd for SetSemaphoreA {
    const ADDR: u16 = 0x00000240;
    const CLASS: u16 = 0x000085b5;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.upper;
        assert!(field_u32 < (1 << 8));
        val |= field_u32;

        let field_u32 = self.ctx_dma;
        assert!(field_u32 < (1 << 4));
        val |= field_u32 << 28;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetSemaphoreB {
    pub lower: u32,
}

impl Mthd for SetSemaphoreB {
    const ADDR: u16 = 0x00000244;
    const CLASS: u16 = 0x000085b5;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.lower;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetSemaphorePayload {
    pub payload: u32,
}

impl Mthd for SetSemaphorePayload {
    const ADDR: u16 = 0x00000248;
    const CLASS: u16 = 0x000085b5;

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
}

impl Mthd for LaunchDma {
    const ADDR: u16 = 0x00000300;
    const CLASS: u16 = 0x000085b5;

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

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct OffsetInUpper {
    pub upper: u32,
    pub ctx_dma: u32,
}

impl Mthd for OffsetInUpper {
    const ADDR: u16 = 0x00000400;
    const CLASS: u16 = 0x000085b5;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.upper;
        assert!(field_u32 < (1 << 8));
        val |= field_u32;

        let field_u32 = self.ctx_dma;
        assert!(field_u32 < (1 << 4));
        val |= field_u32 << 28;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct OffsetInLower {
    pub value: u32,
}

impl Mthd for OffsetInLower {
    const ADDR: u16 = 0x00000404;
    const CLASS: u16 = 0x000085b5;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.value;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct OffsetOutUpper {
    pub upper: u32,
    pub ctx_dma: u32,
}

impl Mthd for OffsetOutUpper {
    const ADDR: u16 = 0x00000408;
    const CLASS: u16 = 0x000085b5;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.upper;
        assert!(field_u32 < (1 << 8));
        val |= field_u32;

        let field_u32 = self.ctx_dma;
        assert!(field_u32 < (1 << 4));
        val |= field_u32 << 28;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct OffsetOutLower {
    pub value: u32,
}

impl Mthd for OffsetOutLower {
    const ADDR: u16 = 0x0000040C;
    const CLASS: u16 = 0x000085b5;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.value;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct PitchIn {
    pub value: u32,
}

impl Mthd for PitchIn {
    const ADDR: u16 = 0x00000410;
    const CLASS: u16 = 0x000085b5;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.value;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct PitchOut {
    pub value: u32,
}

impl Mthd for PitchOut {
    const ADDR: u16 = 0x00000414;
    const CLASS: u16 = 0x000085b5;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.value;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct LineLengthIn {
    pub value: u32,
}

impl Mthd for LineLengthIn {
    const ADDR: u16 = 0x00000418;
    const CLASS: u16 = 0x000085b5;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.value;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct LineCount {
    pub value: u32,
}

impl Mthd for LineCount {
    const ADDR: u16 = 0x0000041C;
    const CLASS: u16 = 0x000085b5;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.value;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetRemapConstA {
    pub v: u32,
}

impl Mthd for SetRemapConstA {
    const ADDR: u16 = 0x00000700;
    const CLASS: u16 = 0x000085b5;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.v;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetRemapConstB {
    pub v: u32,
}

impl Mthd for SetRemapConstB {
    const ADDR: u16 = 0x00000704;
    const CLASS: u16 = 0x000085b5;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.v;

        val |= field_u32;

        val
    }
}

#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum SetRemapComponentsDstX {
    SrcX = 0x00000000,
    SrcY = 0x00000001,
    SrcZ = 0x00000002,
    SrcW = 0x00000003,
    ConstA = 0x00000004,
    ConstB = 0x00000005,
    NoWrite = 0x00000006,
}
#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum SetRemapComponentsDstY {
    SrcX = 0x00000000,
    SrcY = 0x00000001,
    SrcZ = 0x00000002,
    SrcW = 0x00000003,
    ConstA = 0x00000004,
    ConstB = 0x00000005,
    NoWrite = 0x00000006,
}
#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum SetRemapComponentsDstZ {
    SrcX = 0x00000000,
    SrcY = 0x00000001,
    SrcZ = 0x00000002,
    SrcW = 0x00000003,
    ConstA = 0x00000004,
    ConstB = 0x00000005,
    NoWrite = 0x00000006,
}
#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum SetRemapComponentsDstW {
    SrcX = 0x00000000,
    SrcY = 0x00000001,
    SrcZ = 0x00000002,
    SrcW = 0x00000003,
    ConstA = 0x00000004,
    ConstB = 0x00000005,
    NoWrite = 0x00000006,
}
#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum SetRemapComponentsComponentSize {
    One = 0x00000000,
    Two = 0x00000001,
    Three = 0x00000002,
    Four = 0x00000003,
}
#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum SetRemapComponentsNumSrcComponents {
    One = 0x00000000,
    Two = 0x00000001,
    Three = 0x00000002,
    Four = 0x00000003,
}
#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum SetRemapComponentsNumDstComponents {
    One = 0x00000000,
    Two = 0x00000001,
    Three = 0x00000002,
    Four = 0x00000003,
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetRemapComponents {
    pub dst_x: SetRemapComponentsDstX,
    pub dst_y: SetRemapComponentsDstY,
    pub dst_z: SetRemapComponentsDstZ,
    pub dst_w: SetRemapComponentsDstW,
    pub component_size: SetRemapComponentsComponentSize,
    pub num_src_components: SetRemapComponentsNumSrcComponents,
    pub num_dst_components: SetRemapComponentsNumDstComponents,
}

impl Mthd for SetRemapComponents {
    const ADDR: u16 = 0x00000708;
    const CLASS: u16 = 0x000085b5;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.dst_x as u32;
        assert!(field_u32 < (1 << 3));
        val |= field_u32;

        let field_u32 = self.dst_y as u32;
        assert!(field_u32 < (1 << 3));
        val |= field_u32 << 4;

        let field_u32 = self.dst_z as u32;
        assert!(field_u32 < (1 << 3));
        val |= field_u32 << 8;

        let field_u32 = self.dst_w as u32;
        assert!(field_u32 < (1 << 3));
        val |= field_u32 << 12;

        let field_u32 = self.component_size as u32;
        assert!(field_u32 < (1 << 2));
        val |= field_u32 << 16;

        let field_u32 = self.num_src_components as u32;
        assert!(field_u32 < (1 << 2));
        val |= field_u32 << 20;

        let field_u32 = self.num_dst_components as u32;
        assert!(field_u32 < (1 << 2));
        val |= field_u32 << 24;

        val
    }
}

#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum SetDstBlockSizeWidth {
    QuarterGob = 0x0000000e,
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
    GobHeightTesla4 = 0x00000000,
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
    const CLASS: u16 = 0x000085b5;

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

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetDstWidth {
    pub v: u32,
}

impl Mthd for SetDstWidth {
    const ADDR: u16 = 0x00000710;
    const CLASS: u16 = 0x000085b5;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.v;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetDstHeight {
    pub v: u32,
}

impl Mthd for SetDstHeight {
    const ADDR: u16 = 0x00000714;
    const CLASS: u16 = 0x000085b5;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.v;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetDstDepth {
    pub v: u32,
}

impl Mthd for SetDstDepth {
    const ADDR: u16 = 0x00000718;
    const CLASS: u16 = 0x000085b5;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.v;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetDstLayer {
    pub v: u32,
}

impl Mthd for SetDstLayer {
    const ADDR: u16 = 0x0000071C;
    const CLASS: u16 = 0x000085b5;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.v;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetDstOrigin {
    pub x: u32,
    pub y: u32,
}

impl Mthd for SetDstOrigin {
    const ADDR: u16 = 0x00000720;
    const CLASS: u16 = 0x000085b5;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.x;
        assert!(field_u32 < (1 << 16));
        val |= field_u32;

        let field_u32 = self.y;
        assert!(field_u32 < (1 << 16));
        val |= field_u32 << 16;

        val
    }
}

#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum SetSrcBlockSizeWidth {
    QuarterGob = 0x0000000e,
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
    GobHeightTesla4 = 0x00000000,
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
    const CLASS: u16 = 0x000085b5;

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

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetSrcWidth {
    pub v: u32,
}

impl Mthd for SetSrcWidth {
    const ADDR: u16 = 0x0000072C;
    const CLASS: u16 = 0x000085b5;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.v;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetSrcHeight {
    pub v: u32,
}

impl Mthd for SetSrcHeight {
    const ADDR: u16 = 0x00000730;
    const CLASS: u16 = 0x000085b5;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.v;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetSrcDepth {
    pub v: u32,
}

impl Mthd for SetSrcDepth {
    const ADDR: u16 = 0x00000734;
    const CLASS: u16 = 0x000085b5;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.v;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetSrcLayer {
    pub v: u32,
}

impl Mthd for SetSrcLayer {
    const ADDR: u16 = 0x00000738;
    const CLASS: u16 = 0x000085b5;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.v;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetSrcOrigin {
    pub x: u32,
    pub y: u32,
}

impl Mthd for SetSrcOrigin {
    const ADDR: u16 = 0x0000073C;
    const CLASS: u16 = 0x000085b5;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.x;
        assert!(field_u32 < (1 << 16));
        val |= field_u32;

        let field_u32 = self.y;
        assert!(field_u32 < (1 << 16));
        val |= field_u32 << 16;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct PmTriggerEnd {
    pub v: u32,
}

impl Mthd for PmTriggerEnd {
    const ADDR: u16 = 0x00001114;
    const CLASS: u16 = 0x000085b5;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.v;

        val |= field_u32;

        val
    }
}
