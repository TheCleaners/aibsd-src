use crate::ArrayMthd;
use crate::Mthd;

use crate::classes::cla040::mthd as cla040;

// parsed class NVA140

pub use cla040::SetObject;

pub use cla040::NoOperation;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetNotifyA {
    pub address_upper: u32,
}

impl Mthd for SetNotifyA {
    const ADDR: u16 = 0x0104;
    const CLASS: u16 = 0xa140;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.address_upper;
        assert!(field_u32 < (1 << 25));
        val |= field_u32;

        val
    }
}

pub use cla040::SetNotifyB;

pub use cla040::Notify;
pub use cla040::NotifyType;

pub use cla040::WaitForIdle;

pub use cla040::SetGlobalRenderEnableA;

pub use cla040::SetGlobalRenderEnableB;

pub use cla040::SetGlobalRenderEnableC;
pub use cla040::SetGlobalRenderEnableCMode;

pub use cla040::SendGoIdle;

pub use cla040::PmTrigger;

pub use cla040::PmTriggerWfi;

pub use cla040::SetInstrumentationMethodHeader;

pub use cla040::SetInstrumentationMethodData;

pub use cla040::LineLengthIn;

pub use cla040::LineCount;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct OffsetOutUpper {
    pub value: u32,
}

impl Mthd for OffsetOutUpper {
    const ADDR: u16 = 0x0188;
    const CLASS: u16 = 0xa140;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.value;
        assert!(field_u32 < (1 << 25));
        val |= field_u32;

        val
    }
}

pub use cla040::OffsetOut;

pub use cla040::PitchOut;

pub use cla040::SetDstBlockSize;
pub use cla040::SetDstBlockSizeDepth;
pub use cla040::SetDstBlockSizeHeight;
pub use cla040::SetDstBlockSizeWidth;

pub use cla040::SetDstWidth;

pub use cla040::SetDstHeight;

pub use cla040::SetDstDepth;

pub use cla040::SetDstLayer;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetDstOriginBytesX {
    pub v: u32,
}

impl Mthd for SetDstOriginBytesX {
    const ADDR: u16 = 0x01a8;
    const CLASS: u16 = 0xa140;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.v;
        assert!(field_u32 < (1 << 21));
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
    const CLASS: u16 = 0xa140;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.v;
        assert!(field_u32 < (1 << 17));
        val |= field_u32;

        val
    }
}

pub use cla040::LaunchDma;
pub use cla040::LaunchDmaCompletionType;
pub use cla040::LaunchDmaDstMemoryLayout;
pub use cla040::LaunchDmaInterruptType;
pub use cla040::LaunchDmaReductionFormat;
pub use cla040::LaunchDmaReductionOp;
pub use cla040::LaunchDmaSemaphoreStructSize;

pub use cla040::LoadInlineData;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetI2MSemaphoreA {
    pub offset_upper: u32,
}

impl Mthd for SetI2MSemaphoreA {
    const ADDR: u16 = 0x01dc;
    const CLASS: u16 = 0xa140;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset_upper;
        assert!(field_u32 < (1 << 25));
        val |= field_u32;

        val
    }
}

pub use cla040::SetI2MSemaphoreB;

pub use cla040::SetI2MSemaphoreC;

pub use cla040::SetI2MSpareNoop00;

pub use cla040::SetI2MSpareNoop01;

pub use cla040::SetI2MSpareNoop02;

pub use cla040::SetI2MSpareNoop03;

pub use cla040::SetFalcon00;

pub use cla040::SetFalcon01;

pub use cla040::SetFalcon02;

pub use cla040::SetFalcon03;

pub use cla040::SetFalcon04;

pub use cla040::SetFalcon05;

pub use cla040::SetFalcon06;

pub use cla040::SetFalcon07;

pub use cla040::SetFalcon08;

pub use cla040::SetFalcon09;

pub use cla040::SetFalcon10;

pub use cla040::SetFalcon11;

pub use cla040::SetFalcon12;

pub use cla040::SetFalcon13;

pub use cla040::SetFalcon14;

pub use cla040::SetFalcon15;

pub use cla040::SetFalcon16;

pub use cla040::SetFalcon17;

pub use cla040::SetFalcon18;

pub use cla040::SetFalcon19;

pub use cla040::SetFalcon20;

pub use cla040::SetFalcon21;

pub use cla040::SetFalcon22;

pub use cla040::SetFalcon23;

pub use cla040::SetFalcon24;

pub use cla040::SetFalcon25;

pub use cla040::SetFalcon26;

pub use cla040::SetFalcon27;

pub use cla040::SetFalcon28;

pub use cla040::SetFalcon29;

pub use cla040::SetFalcon30;

pub use cla040::SetFalcon31;

pub use cla040::SetRenderEnableA;

pub use cla040::SetRenderEnableB;

pub use cla040::SetRenderEnableC;
pub use cla040::SetRenderEnableCMode;

pub use cla040::SetRenderEnableOverride;
pub use cla040::SetRenderEnableOverrideMode;

pub use cla040::SetMmeShadowScratch;
