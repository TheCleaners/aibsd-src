use crate::ArrayMthd;
use crate::Mthd;

use crate::classes::cl91c0::mthd as cl91c0;

// parsed class NVA1C0

pub use cl91c0::SetObject;

pub use cl91c0::NoOperation;

pub use cl91c0::SetNotifyA;

pub use cl91c0::SetNotifyB;

pub use cl91c0::Notify;
pub use cl91c0::NotifyType;

pub use cl91c0::WaitForIdle;

pub use cl91c0::SetGlobalRenderEnableA;

pub use cl91c0::SetGlobalRenderEnableB;

pub use cl91c0::SetGlobalRenderEnableC;
pub use cl91c0::SetGlobalRenderEnableCMode;

pub use cl91c0::SendGoIdle;

pub use cl91c0::PmTrigger;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct PmTriggerWfi {
    pub v: u32,
}

impl Mthd for PmTriggerWfi {
    const ADDR: u16 = 0x0144;
    const CLASS: u16 = 0xa1c0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.v;

        val |= field_u32;

        val
    }
}

pub use cl91c0::SetInstrumentationMethodHeader;

pub use cl91c0::SetInstrumentationMethodData;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct LineLengthIn {
    pub value: u32,
}

impl Mthd for LineLengthIn {
    const ADDR: u16 = 0x0180;
    const CLASS: u16 = 0xa1c0;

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
    const ADDR: u16 = 0x0184;
    const CLASS: u16 = 0xa1c0;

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
    pub value: u32,
}

impl Mthd for OffsetOutUpper {
    const ADDR: u16 = 0x0188;
    const CLASS: u16 = 0xa1c0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.value;
        assert!(field_u32 < (1 << 8));
        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct OffsetOut {
    pub value: u32,
}

impl Mthd for OffsetOut {
    const ADDR: u16 = 0x018c;
    const CLASS: u16 = 0xa1c0;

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
    const ADDR: u16 = 0x0190;
    const CLASS: u16 = 0xa1c0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.value;

        val |= field_u32;

        val
    }
}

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

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetDstBlockSize {
    pub width: SetDstBlockSizeWidth,
    pub height: SetDstBlockSizeHeight,
    pub depth: SetDstBlockSizeDepth,
}

impl Mthd for SetDstBlockSize {
    const ADDR: u16 = 0x0194;
    const CLASS: u16 = 0xa1c0;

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

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetDstWidth {
    pub v: u32,
}

impl Mthd for SetDstWidth {
    const ADDR: u16 = 0x0198;
    const CLASS: u16 = 0xa1c0;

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
    const ADDR: u16 = 0x019c;
    const CLASS: u16 = 0xa1c0;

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
    const ADDR: u16 = 0x01a0;
    const CLASS: u16 = 0xa1c0;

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
    const ADDR: u16 = 0x01a4;
    const CLASS: u16 = 0xa1c0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.v;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetDstOriginBytesX {
    pub v: u32,
}

impl Mthd for SetDstOriginBytesX {
    const ADDR: u16 = 0x01a8;
    const CLASS: u16 = 0xa1c0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.v;
        assert!(field_u32 < (1 << 20));
        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetDstOriginSamplesY {
    pub v: u32,
}

impl Mthd for SetDstOriginSamplesY {
    const ADDR: u16 = 0x01ac;
    const CLASS: u16 = 0xa1c0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.v;
        assert!(field_u32 < (1 << 16));
        val |= field_u32;

        val
    }
}

#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum LaunchDmaDstMemoryLayout {
    Blocklinear = 0x00000000,
    Pitch = 0x00000001,
}
#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum LaunchDmaCompletionType {
    FlushDisable = 0x00000000,
    FlushOnly = 0x00000001,
    ReleaseSemaphore = 0x00000002,
}
#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum LaunchDmaInterruptType {
    None = 0x00000000,
    Interrupt = 0x00000001,
}
#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum LaunchDmaSemaphoreStructSize {
    FourWords = 0x00000000,
    OneWord = 0x00000001,
}
#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum LaunchDmaReductionOp {
    RedAdd = 0x00000000,
    RedMin = 0x00000001,
    RedMax = 0x00000002,
    RedInc = 0x00000003,
    RedDec = 0x00000004,
    RedAnd = 0x00000005,
    RedOr = 0x00000006,
    RedXor = 0x00000007,
}
#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum LaunchDmaReductionFormat {
    Unsigned32 = 0x00000000,
    Signed32 = 0x00000001,
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct LaunchDma {
    pub dst_memory_layout: LaunchDmaDstMemoryLayout,
    pub completion_type: LaunchDmaCompletionType,
    pub interrupt_type: LaunchDmaInterruptType,
    pub semaphore_struct_size: LaunchDmaSemaphoreStructSize,
    pub reduction_enable: bool,
    pub reduction_op: LaunchDmaReductionOp,
    pub reduction_format: LaunchDmaReductionFormat,
    pub sysmembar_disable: bool,
}

impl Mthd for LaunchDma {
    const ADDR: u16 = 0x01b0;
    const CLASS: u16 = 0xa1c0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.dst_memory_layout as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32;

        let field_u32 = self.completion_type as u32;
        assert!(field_u32 < (1 << 2));
        val |= field_u32 << 4;

        let field_u32 = self.interrupt_type as u32;
        assert!(field_u32 < (1 << 2));
        val |= field_u32 << 8;

        let field_u32 = self.semaphore_struct_size as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 12;

        let field_u32 = self.reduction_enable as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 1;

        let field_u32 = self.reduction_op as u32;
        assert!(field_u32 < (1 << 3));
        val |= field_u32 << 13;

        let field_u32 = self.reduction_format as u32;
        assert!(field_u32 < (1 << 2));
        val |= field_u32 << 2;

        let field_u32 = self.sysmembar_disable as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 6;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct LoadInlineData {
    pub v: u32,
}

impl Mthd for LoadInlineData {
    const ADDR: u16 = 0x01b4;
    const CLASS: u16 = 0xa1c0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.v;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetI2MSemaphoreA {
    pub offset_upper: u32,
}

impl Mthd for SetI2MSemaphoreA {
    const ADDR: u16 = 0x01dc;
    const CLASS: u16 = 0xa1c0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset_upper;
        assert!(field_u32 < (1 << 8));
        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetI2MSemaphoreB {
    pub offset_lower: u32,
}

impl Mthd for SetI2MSemaphoreB {
    const ADDR: u16 = 0x01e0;
    const CLASS: u16 = 0xa1c0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset_lower;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetI2MSemaphoreC {
    pub payload: u32,
}

impl Mthd for SetI2MSemaphoreC {
    const ADDR: u16 = 0x01e4;
    const CLASS: u16 = 0xa1c0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.payload;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetI2MSpareNoop00 {
    pub v: u32,
}

impl Mthd for SetI2MSpareNoop00 {
    const ADDR: u16 = 0x01f0;
    const CLASS: u16 = 0xa1c0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.v;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetI2MSpareNoop01 {
    pub v: u32,
}

impl Mthd for SetI2MSpareNoop01 {
    const ADDR: u16 = 0x01f4;
    const CLASS: u16 = 0xa1c0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.v;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetI2MSpareNoop02 {
    pub v: u32,
}

impl Mthd for SetI2MSpareNoop02 {
    const ADDR: u16 = 0x01f8;
    const CLASS: u16 = 0xa1c0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.v;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetI2MSpareNoop03 {
    pub v: u32,
}

impl Mthd for SetI2MSpareNoop03 {
    const ADDR: u16 = 0x01fc;
    const CLASS: u16 = 0xa1c0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.v;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetValidSpanOverflowAreaA {
    pub address_upper: u32,
}

impl Mthd for SetValidSpanOverflowAreaA {
    const ADDR: u16 = 0x0200;
    const CLASS: u16 = 0xa1c0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.address_upper;
        assert!(field_u32 < (1 << 8));
        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetValidSpanOverflowAreaB {
    pub address_lower: u32,
}

impl Mthd for SetValidSpanOverflowAreaB {
    const ADDR: u16 = 0x0204;
    const CLASS: u16 = 0xa1c0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.address_lower;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetValidSpanOverflowAreaC {
    pub size: u32,
}

impl Mthd for SetValidSpanOverflowAreaC {
    const ADDR: u16 = 0x0208;
    const CLASS: u16 = 0xa1c0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.size;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetCoalesceWaitingPeriodUnit {
    pub clocks: u32,
}

impl Mthd for SetCoalesceWaitingPeriodUnit {
    const ADDR: u16 = 0x020c;
    const CLASS: u16 = 0xa1c0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.clocks;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct PerfmonTransfer {
    pub v: u32,
}

impl Mthd for PerfmonTransfer {
    const ADDR: u16 = 0x0210;
    const CLASS: u16 = 0xa1c0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.v;

        val |= field_u32;

        val
    }
}

pub use cl91c0::SetShaderSharedMemoryWindow;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct InvalidateShaderCaches {
    pub instruction: bool,
    pub data: bool,
    pub constant: bool,
    pub locks: bool,
    pub flush_data: bool,
}

impl Mthd for InvalidateShaderCaches {
    const ADDR: u16 = 0x021c;
    const CLASS: u16 = 0xa1c0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.instruction as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32;

        let field_u32 = self.data as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 4;

        let field_u32 = self.constant as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 12;

        let field_u32 = self.locks as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 1;

        let field_u32 = self.flush_data as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 2;

        val
    }
}

#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum SetCwdControlSmSelection {
    LoadBalanced = 0x00000000,
    RoundRobin = 0x00000001,
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetCwdControl {
    pub sm_selection: SetCwdControlSmSelection,
}

impl Mthd for SetCwdControl {
    const ADDR: u16 = 0x0240;
    const CLASS: u16 = 0xa1c0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.sm_selection as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32;

        val
    }
}

pub use cl91c0::InvalidateTextureHeaderCacheNoWfi;
pub use cl91c0::InvalidateTextureHeaderCacheNoWfiLines;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetCwdRefCounter {
    pub select: u32,
    pub value: u32,
}

impl Mthd for SetCwdRefCounter {
    const ADDR: u16 = 0x0248;
    const CLASS: u16 = 0xa1c0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.select;
        assert!(field_u32 < (1 << 6));
        val |= field_u32;

        let field_u32 = self.value;
        assert!(field_u32 < (1 << 16));
        val |= field_u32 << 8;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct InvalidateConstantBufferCacheA {
    pub address_upper: u32,
}

impl Mthd for InvalidateConstantBufferCacheA {
    const ADDR: u16 = 0x0274;
    const CLASS: u16 = 0xa1c0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.address_upper;
        assert!(field_u32 < (1 << 8));
        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct InvalidateConstantBufferCacheB {
    pub address_lower: u32,
}

impl Mthd for InvalidateConstantBufferCacheB {
    const ADDR: u16 = 0x0278;
    const CLASS: u16 = 0xa1c0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.address_lower;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct InvalidateConstantBufferCacheC {
    pub byte_count: u32,
    pub thru_l2: bool,
}

impl Mthd for InvalidateConstantBufferCacheC {
    const ADDR: u16 = 0x027c;
    const CLASS: u16 = 0xa1c0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.byte_count;
        assert!(field_u32 < (1 << 17));
        val |= field_u32;

        let field_u32 = self.thru_l2 as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 31;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetComputeClassVersion {
    pub current: u32,
    pub oldest_supported: u32,
}

impl Mthd for SetComputeClassVersion {
    const ADDR: u16 = 0x0280;
    const CLASS: u16 = 0xa1c0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.current;
        assert!(field_u32 < (1 << 16));
        val |= field_u32;

        let field_u32 = self.oldest_supported;
        assert!(field_u32 < (1 << 16));
        val |= field_u32 << 16;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct CheckComputeClassVersion {
    pub current: u32,
    pub oldest_supported: u32,
}

impl Mthd for CheckComputeClassVersion {
    const ADDR: u16 = 0x0284;
    const CLASS: u16 = 0xa1c0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.current;
        assert!(field_u32 < (1 << 16));
        val |= field_u32;

        let field_u32 = self.oldest_supported;
        assert!(field_u32 < (1 << 16));
        val |= field_u32 << 16;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetQmdVersion {
    pub current: u32,
    pub oldest_supported: u32,
}

impl Mthd for SetQmdVersion {
    const ADDR: u16 = 0x0288;
    const CLASS: u16 = 0xa1c0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.current;
        assert!(field_u32 < (1 << 16));
        val |= field_u32;

        let field_u32 = self.oldest_supported;
        assert!(field_u32 < (1 << 16));
        val |= field_u32 << 16;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct CheckQmdVersion {
    pub current: u32,
    pub oldest_supported: u32,
}

impl Mthd for CheckQmdVersion {
    const ADDR: u16 = 0x0290;
    const CLASS: u16 = 0xa1c0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.current;
        assert!(field_u32 < (1 << 16));
        val |= field_u32;

        let field_u32 = self.oldest_supported;
        assert!(field_u32 < (1 << 16));
        val |= field_u32 << 16;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetCwdSlotCount {
    pub v: u32,
}

impl Mthd for SetCwdSlotCount {
    const ADDR: u16 = 0x02b0;
    const CLASS: u16 = 0xa1c0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.v;
        assert!(field_u32 < (1 << 8));
        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SendPcasA {
    pub qmd_address_shifted8: u32,
}

impl Mthd for SendPcasA {
    const ADDR: u16 = 0x02b4;
    const CLASS: u16 = 0xa1c0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.qmd_address_shifted8;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SendPcasB {
    pub from: u32,
    pub delta: u32,
}

impl Mthd for SendPcasB {
    const ADDR: u16 = 0x02b8;
    const CLASS: u16 = 0xa1c0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.from;
        assert!(field_u32 < (1 << 24));
        val |= field_u32;

        let field_u32 = self.delta;
        assert!(field_u32 < (1 << 8));
        val |= field_u32 << 24;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SendSignalingPcasB {
    pub invalidate: bool,
    pub schedule: bool,
}

impl Mthd for SendSignalingPcasB {
    const ADDR: u16 = 0x02bc;
    const CLASS: u16 = 0xa1c0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.invalidate as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32;

        let field_u32 = self.schedule as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 1;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetGlobalLoadViaTexture {
    pub enable: bool,
    pub header_index: u32,
}

impl Mthd for SetGlobalLoadViaTexture {
    const ADDR: u16 = 0x02c4;
    const CLASS: u16 = 0xa1c0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.enable as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32;

        let field_u32 = self.header_index;
        assert!(field_u32 < (1 << 20));
        val |= field_u32 << 4;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetShaderLocalMemoryNonThrottledA {
    pub size_upper: u32,
}

impl Mthd for SetShaderLocalMemoryNonThrottledA {
    const ADDR: u16 = 0x02e4;
    const CLASS: u16 = 0xa1c0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.size_upper;
        assert!(field_u32 < (1 << 8));
        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetShaderLocalMemoryNonThrottledB {
    pub size_lower: u32,
}

impl Mthd for SetShaderLocalMemoryNonThrottledB {
    const ADDR: u16 = 0x02e8;
    const CLASS: u16 = 0xa1c0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.size_lower;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetShaderLocalMemoryNonThrottledC {
    pub max_sm_count: u32,
}

impl Mthd for SetShaderLocalMemoryNonThrottledC {
    const ADDR: u16 = 0x02ec;
    const CLASS: u16 = 0xa1c0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.max_sm_count;
        assert!(field_u32 < (1 << 9));
        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetShaderLocalMemoryThrottledA {
    pub size_upper: u32,
}

impl Mthd for SetShaderLocalMemoryThrottledA {
    const ADDR: u16 = 0x02f0;
    const CLASS: u16 = 0xa1c0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.size_upper;
        assert!(field_u32 < (1 << 8));
        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetShaderLocalMemoryThrottledB {
    pub size_lower: u32,
}

impl Mthd for SetShaderLocalMemoryThrottledB {
    const ADDR: u16 = 0x02f4;
    const CLASS: u16 = 0xa1c0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.size_lower;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetShaderLocalMemoryThrottledC {
    pub max_sm_count: u32,
}

impl Mthd for SetShaderLocalMemoryThrottledC {
    const ADDR: u16 = 0x02f8;
    const CLASS: u16 = 0xa1c0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.max_sm_count;
        assert!(field_u32 < (1 << 9));
        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetSpaVersion {
    pub minor: u32,
    pub major: u32,
}

impl Mthd for SetSpaVersion {
    const ADDR: u16 = 0x0310;
    const CLASS: u16 = 0xa1c0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.minor;
        assert!(field_u32 < (1 << 8));
        val |= field_u32;

        let field_u32 = self.major;
        assert!(field_u32 < (1 << 8));
        val |= field_u32 << 8;

        val
    }
}

pub use cl91c0::SetFalcon00;

pub use cl91c0::SetFalcon01;

pub use cl91c0::SetFalcon02;

pub use cl91c0::SetFalcon03;

pub use cl91c0::SetFalcon04;

pub use cl91c0::SetFalcon05;

pub use cl91c0::SetFalcon06;

pub use cl91c0::SetFalcon07;

pub use cl91c0::SetFalcon08;

pub use cl91c0::SetFalcon09;

pub use cl91c0::SetFalcon10;

pub use cl91c0::SetFalcon11;

pub use cl91c0::SetFalcon12;

pub use cl91c0::SetFalcon13;

pub use cl91c0::SetFalcon14;

pub use cl91c0::SetFalcon15;

pub use cl91c0::SetFalcon16;

pub use cl91c0::SetFalcon17;

pub use cl91c0::SetFalcon18;

pub use cl91c0::SetFalcon19;

pub use cl91c0::SetFalcon20;

pub use cl91c0::SetFalcon21;

pub use cl91c0::SetFalcon22;

pub use cl91c0::SetFalcon23;

pub use cl91c0::SetFalcon24;

pub use cl91c0::SetFalcon25;

pub use cl91c0::SetFalcon26;

pub use cl91c0::SetFalcon27;

pub use cl91c0::SetFalcon28;

pub use cl91c0::SetFalcon29;

pub use cl91c0::SetFalcon30;

pub use cl91c0::SetFalcon31;

pub use cl91c0::SetShaderLocalMemoryWindow;

pub use cl91c0::SetShaderLocalMemoryA;

pub use cl91c0::SetShaderLocalMemoryB;

pub use cl91c0::SetShaderCacheControl;

pub use cl91c0::SetSmTimeoutInterval;

pub use cl91c0::SetSpareNoop12;

pub use cl91c0::SetSpareNoop13;

pub use cl91c0::SetSpareNoop14;

pub use cl91c0::SetSpareNoop15;

pub use cl91c0::SetSpareNoop00;

pub use cl91c0::SetSpareNoop01;

pub use cl91c0::SetSpareNoop02;

pub use cl91c0::SetSpareNoop03;

pub use cl91c0::SetSpareNoop04;

pub use cl91c0::SetSpareNoop05;

pub use cl91c0::SetSpareNoop06;

pub use cl91c0::SetSpareNoop07;

pub use cl91c0::SetSpareNoop08;

pub use cl91c0::SetSpareNoop09;

pub use cl91c0::SetSpareNoop10;

pub use cl91c0::SetSpareNoop11;

pub use cl91c0::InvalidateTextureDataCacheNoWfi;
pub use cl91c0::InvalidateTextureDataCacheNoWfiLines;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct ActivatePerfSettingsForComputeContext {
    pub all: bool,
}

impl Mthd for ActivatePerfSettingsForComputeContext {
    const ADDR: u16 = 0x12a8;
    const CLASS: u16 = 0xa1c0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.all as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32;

        val
    }
}

pub use cl91c0::InvalidateSamplerCache;
pub use cl91c0::InvalidateSamplerCacheLines;

pub use cl91c0::InvalidateTextureHeaderCache;
pub use cl91c0::InvalidateTextureHeaderCacheLines;

#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum InvalidateTextureDataCacheLines {
    All = 0x00000000,
    One = 0x00000001,
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct InvalidateTextureDataCache {
    pub lines: InvalidateTextureDataCacheLines,
    pub tag: u32,
}

impl Mthd for InvalidateTextureDataCache {
    const ADDR: u16 = 0x1338;
    const CLASS: u16 = 0xa1c0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.lines as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32;

        let field_u32 = self.tag;
        assert!(field_u32 < (1 << 22));
        val |= field_u32 << 4;

        val
    }
}

pub use cl91c0::InvalidateSamplerCacheNoWfi;
pub use cl91c0::InvalidateSamplerCacheNoWfiLines;

pub use cl91c0::SetShaderExceptions;

pub use cl91c0::SetRenderEnableA;

pub use cl91c0::SetRenderEnableB;

pub use cl91c0::SetRenderEnableC;
pub use cl91c0::SetRenderEnableCMode;

pub use cl91c0::SetTexSamplerPoolA;

pub use cl91c0::SetTexSamplerPoolB;

pub use cl91c0::SetTexSamplerPoolC;

pub use cl91c0::SetTexHeaderPoolA;

pub use cl91c0::SetTexHeaderPoolB;

pub use cl91c0::SetTexHeaderPoolC;

pub use cl91c0::SetProgramRegionA;

pub use cl91c0::SetProgramRegionB;

#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum SetShaderControlDefaultPartial {
    Zero = 0x00000000,
    Infinity = 0x00000001,
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetShaderControl {
    pub default_partial: SetShaderControlDefaultPartial,
}

impl Mthd for SetShaderControl {
    const ADDR: u16 = 0x1690;
    const CLASS: u16 = 0xa1c0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.default_partial as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct InvalidateShaderCachesNoWfi {
    pub instruction: bool,
    pub global_data: bool,
    pub constant: bool,
}

impl Mthd for InvalidateShaderCachesNoWfi {
    const ADDR: u16 = 0x1698;
    const CLASS: u16 = 0xa1c0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.instruction as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32;

        let field_u32 = self.global_data as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 4;

        let field_u32 = self.constant as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 12;

        val
    }
}

pub use cl91c0::SetRenderEnableOverride;
pub use cl91c0::SetRenderEnableOverrideMode;

pub use cl91c0::PipeNop;

pub use cl91c0::SetSpare00;

pub use cl91c0::SetSpare01;

pub use cl91c0::SetSpare02;

pub use cl91c0::SetSpare03;

pub use cl91c0::SetReportSemaphoreA;

pub use cl91c0::SetReportSemaphoreB;

pub use cl91c0::SetReportSemaphoreC;

#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum SetReportSemaphoreDOperation {
    Release = 0x00000000,
    Trap = 0x00000003,
}
#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum SetReportSemaphoreDStructureSize {
    FourWords = 0x00000000,
    OneWord = 0x00000001,
}
#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum SetReportSemaphoreDReductionOp {
    RedAdd = 0x00000000,
    RedMin = 0x00000001,
    RedMax = 0x00000002,
    RedInc = 0x00000003,
    RedDec = 0x00000004,
    RedAnd = 0x00000005,
    RedOr = 0x00000006,
    RedXor = 0x00000007,
}
#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum SetReportSemaphoreDReductionFormat {
    Unsigned32 = 0x00000000,
    Signed32 = 0x00000001,
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetReportSemaphoreD {
    pub operation: SetReportSemaphoreDOperation,
    pub awaken_enable: bool,
    pub structure_size: SetReportSemaphoreDStructureSize,
    pub flush_disable: bool,
    pub reduction_enable: bool,
    pub reduction_op: SetReportSemaphoreDReductionOp,
    pub reduction_format: SetReportSemaphoreDReductionFormat,
}

impl Mthd for SetReportSemaphoreD {
    const ADDR: u16 = 0x1b0c;
    const CLASS: u16 = 0xa1c0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.operation as u32;
        assert!(field_u32 < (1 << 2));
        val |= field_u32;

        let field_u32 = self.awaken_enable as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 20;

        let field_u32 = self.structure_size as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 28;

        let field_u32 = self.flush_disable as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 2;

        let field_u32 = self.reduction_enable as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 3;

        let field_u32 = self.reduction_op as u32;
        assert!(field_u32 < (1 << 3));
        val |= field_u32 << 9;

        let field_u32 = self.reduction_format as u32;
        assert!(field_u32 < (1 << 2));
        val |= field_u32 << 17;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetBindlessTexture {
    pub constant_buffer_slot_select: u32,
}

impl Mthd for SetBindlessTexture {
    const ADDR: u16 = 0x2608;
    const CLASS: u16 = 0xa1c0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.constant_buffer_slot_select;
        assert!(field_u32 < (1 << 3));
        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetTrapHandler {
    pub offset: u32,
}

impl Mthd for SetTrapHandler {
    const ADDR: u16 = 0x260c;
    const CLASS: u16 = 0xa1c0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;

        val |= field_u32;

        val
    }
}

pub use cl91c0::SetShaderPerformanceCounterValue;

pub use cl91c0::SetShaderPerformanceCounterEvent;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetShaderPerformanceCounterControlA {
    pub event0: u32,
    pub bit_select0: u32,
    pub event1: u32,
    pub bit_select1: u32,
    pub event2: u32,
    pub bit_select2: u32,
    pub event3: u32,
    pub bit_select3: u32,
    pub event4: u32,
    pub bit_select4: u32,
    pub event5: u32,
    pub bit_select5: u32,
    pub spare: u32,
}

impl ArrayMthd for SetShaderPerformanceCounterControlA {
    const CLASS: u16 = 0xa1c0;

    fn addr(i: usize) -> u16 {
        (0x339c + i * 4).try_into().unwrap()
    }

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.event0;
        assert!(field_u32 < (1 << 2));
        val |= field_u32;

        let field_u32 = self.bit_select0;
        assert!(field_u32 < (1 << 3));
        val |= field_u32 << 2;

        let field_u32 = self.event1;
        assert!(field_u32 < (1 << 2));
        val |= field_u32 << 5;

        let field_u32 = self.bit_select1;
        assert!(field_u32 < (1 << 3));
        val |= field_u32 << 7;

        let field_u32 = self.event2;
        assert!(field_u32 < (1 << 2));
        val |= field_u32 << 10;

        let field_u32 = self.bit_select2;
        assert!(field_u32 < (1 << 3));
        val |= field_u32 << 12;

        let field_u32 = self.event3;
        assert!(field_u32 < (1 << 2));
        val |= field_u32 << 15;

        let field_u32 = self.bit_select3;
        assert!(field_u32 < (1 << 3));
        val |= field_u32 << 17;

        let field_u32 = self.event4;
        assert!(field_u32 < (1 << 2));
        val |= field_u32 << 20;

        let field_u32 = self.bit_select4;
        assert!(field_u32 < (1 << 3));
        val |= field_u32 << 22;

        let field_u32 = self.event5;
        assert!(field_u32 < (1 << 2));
        val |= field_u32 << 25;

        let field_u32 = self.bit_select5;
        assert!(field_u32 < (1 << 3));
        val |= field_u32 << 27;

        let field_u32 = self.spare;
        assert!(field_u32 < (1 << 2));
        val |= field_u32 << 30;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetShaderPerformanceCounterControlB {
    pub edge: u32,
    pub mode: u32,
    pub windowed: u32,
    pub func: u32,
}

impl ArrayMthd for SetShaderPerformanceCounterControlB {
    const CLASS: u16 = 0xa1c0;

    fn addr(i: usize) -> u16 {
        (0x33bc + i * 4).try_into().unwrap()
    }

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.edge;
        assert!(field_u32 < (1 << 1));
        val |= field_u32;

        let field_u32 = self.mode;
        assert!(field_u32 < (1 << 2));
        val |= field_u32 << 1;

        let field_u32 = self.windowed;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 3;

        let field_u32 = self.func;
        assert!(field_u32 < (1 << 16));
        val |= field_u32 << 4;

        val
    }
}

pub use cl91c0::SetShaderPerformanceCounterTrapControl;

pub use cl91c0::SetMmeShadowScratch;
