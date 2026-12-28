use crate::ArrayMthd;
use crate::Mthd;

use crate::classes::clc1c0::mthd as clc1c0;

// parsed class NVA0C0

pub use clc1c0::SetObject;

pub use clc1c0::NoOperation;

pub use clc1c0::SetNotifyA;

pub use clc1c0::SetNotifyB;

pub use clc1c0::Notify;
pub use clc1c0::NotifyType;

pub use clc1c0::WaitForIdle;

pub use clc1c0::SetGlobalRenderEnableA;

pub use clc1c0::SetGlobalRenderEnableB;

pub use clc1c0::SetGlobalRenderEnableC;
pub use clc1c0::SetGlobalRenderEnableCMode;

pub use clc1c0::SendGoIdle;

pub use clc1c0::PmTrigger;

pub use clc1c0::PmTriggerWfi;

pub use clc1c0::SetInstrumentationMethodHeader;

pub use clc1c0::SetInstrumentationMethodData;

pub use clc1c0::LineLengthIn;

pub use clc1c0::LineCount;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct OffsetOutUpper {
    pub value: u32,
}

impl Mthd for OffsetOutUpper {
    const ADDR: u16 = 0x0188;
    const CLASS: u16 = 0xa0c0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.value;
        assert!(field_u32 < (1 << 8));
        val |= field_u32;

        val
    }
}

pub use clc1c0::OffsetOut;

pub use clc1c0::PitchOut;

pub use clc1c0::SetDstBlockSize;
pub use clc1c0::SetDstBlockSizeDepth;
pub use clc1c0::SetDstBlockSizeHeight;
pub use clc1c0::SetDstBlockSizeWidth;

pub use clc1c0::SetDstWidth;

pub use clc1c0::SetDstHeight;

pub use clc1c0::SetDstDepth;

pub use clc1c0::SetDstLayer;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetDstOriginBytesX {
    pub v: u32,
}

impl Mthd for SetDstOriginBytesX {
    const ADDR: u16 = 0x01a8;
    const CLASS: u16 = 0xa0c0;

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
    const CLASS: u16 = 0xa0c0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.v;
        assert!(field_u32 < (1 << 16));
        val |= field_u32;

        val
    }
}

pub use clc1c0::LaunchDma;
pub use clc1c0::LaunchDmaCompletionType;
pub use clc1c0::LaunchDmaDstMemoryLayout;
pub use clc1c0::LaunchDmaInterruptType;
pub use clc1c0::LaunchDmaReductionFormat;
pub use clc1c0::LaunchDmaReductionOp;
pub use clc1c0::LaunchDmaSemaphoreStructSize;

pub use clc1c0::LoadInlineData;

pub use clc1c0::SetI2MSemaphoreA;

pub use clc1c0::SetI2MSemaphoreB;

pub use clc1c0::SetI2MSemaphoreC;

pub use clc1c0::SetI2MSpareNoop00;

pub use clc1c0::SetI2MSpareNoop01;

pub use clc1c0::SetI2MSpareNoop02;

pub use clc1c0::SetI2MSpareNoop03;

pub use clc1c0::PerfmonTransfer;

pub use clc1c0::SetShaderSharedMemoryWindow;

pub use clc1c0::InvalidateShaderCaches;

pub use clc1c0::SetCwdControl;
pub use clc1c0::SetCwdControlSmSelection;

pub use clc1c0::InvalidateTextureHeaderCacheNoWfi;
pub use clc1c0::InvalidateTextureHeaderCacheNoWfiLines;

pub use clc1c0::SetCwdRefCounter;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct InvalidateConstantBufferCacheA {
    pub address_upper: u32,
}

impl Mthd for InvalidateConstantBufferCacheA {
    const ADDR: u16 = 0x0274;
    const CLASS: u16 = 0xa0c0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.address_upper;
        assert!(field_u32 < (1 << 8));
        val |= field_u32;

        val
    }
}

pub use clc1c0::InvalidateConstantBufferCacheB;

pub use clc1c0::InvalidateConstantBufferCacheC;

pub use clc1c0::SetComputeClassVersion;

pub use clc1c0::CheckComputeClassVersion;

pub use clc1c0::SetQmdVersion;

pub use clc1c0::CheckQmdVersion;

pub use clc1c0::SetCwdSlotCount;

pub use clc1c0::SendPcasA;

pub use clc1c0::SendPcasB;

pub use clc1c0::SendSignalingPcasB;

pub use clc1c0::SetShaderLocalMemoryNonThrottledA;

pub use clc1c0::SetShaderLocalMemoryNonThrottledB;

pub use clc1c0::SetShaderLocalMemoryNonThrottledC;

pub use clc1c0::SetShaderLocalMemoryThrottledA;

pub use clc1c0::SetShaderLocalMemoryThrottledB;

pub use clc1c0::SetShaderLocalMemoryThrottledC;

pub use clc1c0::SetSpaVersion;

pub use clc1c0::SetFalcon00;

pub use clc1c0::SetFalcon01;

pub use clc1c0::SetFalcon02;

pub use clc1c0::SetFalcon03;

pub use clc1c0::SetFalcon04;

pub use clc1c0::SetFalcon05;

pub use clc1c0::SetFalcon06;

pub use clc1c0::SetFalcon07;

pub use clc1c0::SetFalcon08;

pub use clc1c0::SetFalcon09;

pub use clc1c0::SetFalcon10;

pub use clc1c0::SetFalcon11;

pub use clc1c0::SetFalcon12;

pub use clc1c0::SetFalcon13;

pub use clc1c0::SetFalcon14;

pub use clc1c0::SetFalcon15;

pub use clc1c0::SetFalcon16;

pub use clc1c0::SetFalcon17;

pub use clc1c0::SetFalcon18;

pub use clc1c0::SetFalcon19;

pub use clc1c0::SetFalcon20;

pub use clc1c0::SetFalcon21;

pub use clc1c0::SetFalcon22;

pub use clc1c0::SetFalcon23;

pub use clc1c0::SetFalcon24;

pub use clc1c0::SetFalcon25;

pub use clc1c0::SetFalcon26;

pub use clc1c0::SetFalcon27;

pub use clc1c0::SetFalcon28;

pub use clc1c0::SetFalcon29;

pub use clc1c0::SetFalcon30;

pub use clc1c0::SetFalcon31;

pub use clc1c0::SetShaderLocalMemoryWindow;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetShaderLocalMemoryA {
    pub address_upper: u32,
}

impl Mthd for SetShaderLocalMemoryA {
    const ADDR: u16 = 0x0790;
    const CLASS: u16 = 0xa0c0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.address_upper;
        assert!(field_u32 < (1 << 8));
        val |= field_u32;

        val
    }
}

pub use clc1c0::SetShaderLocalMemoryB;

pub use clc1c0::SetShaderCacheControl;

pub use clc1c0::SetSmTimeoutInterval;

pub use clc1c0::SetSpareNoop12;

pub use clc1c0::SetSpareNoop13;

pub use clc1c0::SetSpareNoop14;

pub use clc1c0::SetSpareNoop15;

pub use clc1c0::SetSpareNoop00;

pub use clc1c0::SetSpareNoop01;

pub use clc1c0::SetSpareNoop02;

pub use clc1c0::SetSpareNoop03;

pub use clc1c0::SetSpareNoop04;

pub use clc1c0::SetSpareNoop05;

pub use clc1c0::SetSpareNoop06;

pub use clc1c0::SetSpareNoop07;

pub use clc1c0::SetSpareNoop08;

pub use clc1c0::SetSpareNoop09;

pub use clc1c0::SetSpareNoop10;

pub use clc1c0::SetSpareNoop11;

pub use clc1c0::InvalidateTextureDataCacheNoWfi;
pub use clc1c0::InvalidateTextureDataCacheNoWfiLines;

pub use clc1c0::InvalidateSamplerCache;
pub use clc1c0::InvalidateSamplerCacheLines;

pub use clc1c0::InvalidateTextureHeaderCache;
pub use clc1c0::InvalidateTextureHeaderCacheLines;

pub use clc1c0::InvalidateTextureDataCache;
pub use clc1c0::InvalidateTextureDataCacheLines;

pub use clc1c0::InvalidateSamplerCacheNoWfi;
pub use clc1c0::InvalidateSamplerCacheNoWfiLines;

pub use clc1c0::SetShaderExceptions;

pub use clc1c0::SetRenderEnableA;

pub use clc1c0::SetRenderEnableB;

pub use clc1c0::SetRenderEnableC;
pub use clc1c0::SetRenderEnableCMode;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetTexSamplerPoolA {
    pub offset_upper: u32,
}

impl Mthd for SetTexSamplerPoolA {
    const ADDR: u16 = 0x155c;
    const CLASS: u16 = 0xa0c0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset_upper;
        assert!(field_u32 < (1 << 8));
        val |= field_u32;

        val
    }
}

pub use clc1c0::SetTexSamplerPoolB;

pub use clc1c0::SetTexSamplerPoolC;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetTexHeaderPoolA {
    pub offset_upper: u32,
}

impl Mthd for SetTexHeaderPoolA {
    const ADDR: u16 = 0x1574;
    const CLASS: u16 = 0xa0c0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset_upper;
        assert!(field_u32 < (1 << 8));
        val |= field_u32;

        val
    }
}

pub use clc1c0::SetTexHeaderPoolB;

pub use clc1c0::SetTexHeaderPoolC;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetProgramRegionA {
    pub address_upper: u32,
}

impl Mthd for SetProgramRegionA {
    const ADDR: u16 = 0x1608;
    const CLASS: u16 = 0xa0c0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.address_upper;
        assert!(field_u32 < (1 << 8));
        val |= field_u32;

        val
    }
}

pub use clc1c0::SetProgramRegionB;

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
    const CLASS: u16 = 0xa0c0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.default_partial as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32;

        val
    }
}

pub use clc1c0::InvalidateShaderCachesNoWfi;

pub use clc1c0::SetRenderEnableOverride;
pub use clc1c0::SetRenderEnableOverrideMode;

pub use clc1c0::PipeNop;

pub use clc1c0::SetSpare00;

pub use clc1c0::SetSpare01;

pub use clc1c0::SetSpare02;

pub use clc1c0::SetSpare03;

pub use clc1c0::SetReportSemaphoreA;

pub use clc1c0::SetReportSemaphoreB;

pub use clc1c0::SetReportSemaphoreC;

pub use clc1c0::SetReportSemaphoreD;
pub use clc1c0::SetReportSemaphoreDOperation;
pub use clc1c0::SetReportSemaphoreDReductionFormat;
pub use clc1c0::SetReportSemaphoreDReductionOp;
pub use clc1c0::SetReportSemaphoreDStructureSize;

pub use clc1c0::SetBindlessTexture;

pub use clc1c0::SetTrapHandler;

pub use clc1c0::SetShaderPerformanceCounterValue;

pub use clc1c0::SetShaderPerformanceCounterEvent;

pub use clc1c0::SetShaderPerformanceCounterControlA;

pub use clc1c0::SetShaderPerformanceCounterControlB;

pub use clc1c0::SetShaderPerformanceCounterTrapControl;

pub use clc1c0::SetMmeShadowScratch;
