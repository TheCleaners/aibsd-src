use crate::ArrayMthd;
use crate::Mthd;

use crate::classes::cla1c0::mthd as cla1c0;

// parsed class NVB0C0

pub use cla1c0::SetObject;

pub use cla1c0::NoOperation;

pub use cla1c0::SetNotifyA;

pub use cla1c0::SetNotifyB;

pub use cla1c0::Notify;
pub use cla1c0::NotifyType;

pub use cla1c0::WaitForIdle;

pub use cla1c0::SetGlobalRenderEnableA;

pub use cla1c0::SetGlobalRenderEnableB;

pub use cla1c0::SetGlobalRenderEnableC;
pub use cla1c0::SetGlobalRenderEnableCMode;

pub use cla1c0::SendGoIdle;

pub use cla1c0::PmTrigger;

pub use cla1c0::PmTriggerWfi;

pub use cla1c0::SetInstrumentationMethodHeader;

pub use cla1c0::SetInstrumentationMethodData;

pub use cla1c0::LineLengthIn;

pub use cla1c0::LineCount;

pub use cla1c0::OffsetOutUpper;

pub use cla1c0::OffsetOut;

pub use cla1c0::PitchOut;

pub use cla1c0::SetDstBlockSize;
pub use cla1c0::SetDstBlockSizeDepth;
pub use cla1c0::SetDstBlockSizeHeight;
pub use cla1c0::SetDstBlockSizeWidth;

pub use cla1c0::SetDstWidth;

pub use cla1c0::SetDstHeight;

pub use cla1c0::SetDstDepth;

pub use cla1c0::SetDstLayer;

pub use cla1c0::SetDstOriginBytesX;

pub use cla1c0::SetDstOriginSamplesY;

pub use cla1c0::LaunchDma;
pub use cla1c0::LaunchDmaCompletionType;
pub use cla1c0::LaunchDmaDstMemoryLayout;
pub use cla1c0::LaunchDmaInterruptType;
pub use cla1c0::LaunchDmaReductionFormat;
pub use cla1c0::LaunchDmaReductionOp;
pub use cla1c0::LaunchDmaSemaphoreStructSize;

pub use cla1c0::LoadInlineData;

pub use cla1c0::SetI2MSemaphoreA;

pub use cla1c0::SetI2MSemaphoreB;

pub use cla1c0::SetI2MSemaphoreC;

pub use cla1c0::SetI2MSpareNoop00;

pub use cla1c0::SetI2MSpareNoop01;

pub use cla1c0::SetI2MSpareNoop02;

pub use cla1c0::SetI2MSpareNoop03;

pub use cla1c0::SetValidSpanOverflowAreaA;

pub use cla1c0::SetValidSpanOverflowAreaB;

pub use cla1c0::SetValidSpanOverflowAreaC;

pub use cla1c0::SetCoalesceWaitingPeriodUnit;

pub use cla1c0::PerfmonTransfer;

pub use cla1c0::SetShaderSharedMemoryWindow;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetSelectMaxwellTextureHeaders {
    pub v: bool,
}

impl Mthd for SetSelectMaxwellTextureHeaders {
    const ADDR: u16 = 0x0218;
    const CLASS: u16 = 0xb0c0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.v as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32;

        val
    }
}

pub use cla1c0::InvalidateShaderCaches;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetReservedSwMethod00 {
    pub v: u32,
}

impl Mthd for SetReservedSwMethod00 {
    const ADDR: u16 = 0x0220;
    const CLASS: u16 = 0xb0c0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.v;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetReservedSwMethod01 {
    pub v: u32,
}

impl Mthd for SetReservedSwMethod01 {
    const ADDR: u16 = 0x0224;
    const CLASS: u16 = 0xb0c0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.v;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetReservedSwMethod02 {
    pub v: u32,
}

impl Mthd for SetReservedSwMethod02 {
    const ADDR: u16 = 0x0228;
    const CLASS: u16 = 0xb0c0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.v;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetReservedSwMethod03 {
    pub v: u32,
}

impl Mthd for SetReservedSwMethod03 {
    const ADDR: u16 = 0x022c;
    const CLASS: u16 = 0xb0c0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.v;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetReservedSwMethod04 {
    pub v: u32,
}

impl Mthd for SetReservedSwMethod04 {
    const ADDR: u16 = 0x0230;
    const CLASS: u16 = 0xb0c0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.v;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetReservedSwMethod05 {
    pub v: u32,
}

impl Mthd for SetReservedSwMethod05 {
    const ADDR: u16 = 0x0234;
    const CLASS: u16 = 0xb0c0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.v;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetReservedSwMethod06 {
    pub v: u32,
}

impl Mthd for SetReservedSwMethod06 {
    const ADDR: u16 = 0x0238;
    const CLASS: u16 = 0xb0c0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.v;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetReservedSwMethod07 {
    pub v: u32,
}

impl Mthd for SetReservedSwMethod07 {
    const ADDR: u16 = 0x023c;
    const CLASS: u16 = 0xb0c0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.v;

        val |= field_u32;

        val
    }
}

pub use cla1c0::SetCwdControl;
pub use cla1c0::SetCwdControlSmSelection;

pub use cla1c0::InvalidateTextureHeaderCacheNoWfi;
pub use cla1c0::InvalidateTextureHeaderCacheNoWfiLines;

pub use cla1c0::SetCwdRefCounter;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetReservedSwMethod08 {
    pub v: u32,
}

impl Mthd for SetReservedSwMethod08 {
    const ADDR: u16 = 0x024c;
    const CLASS: u16 = 0xb0c0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.v;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetReservedSwMethod09 {
    pub v: u32,
}

impl Mthd for SetReservedSwMethod09 {
    const ADDR: u16 = 0x0250;
    const CLASS: u16 = 0xb0c0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.v;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetReservedSwMethod10 {
    pub v: u32,
}

impl Mthd for SetReservedSwMethod10 {
    const ADDR: u16 = 0x0254;
    const CLASS: u16 = 0xb0c0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.v;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetReservedSwMethod11 {
    pub v: u32,
}

impl Mthd for SetReservedSwMethod11 {
    const ADDR: u16 = 0x0258;
    const CLASS: u16 = 0xb0c0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.v;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetReservedSwMethod12 {
    pub v: u32,
}

impl Mthd for SetReservedSwMethod12 {
    const ADDR: u16 = 0x025c;
    const CLASS: u16 = 0xb0c0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.v;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetReservedSwMethod13 {
    pub v: u32,
}

impl Mthd for SetReservedSwMethod13 {
    const ADDR: u16 = 0x0260;
    const CLASS: u16 = 0xb0c0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.v;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetReservedSwMethod14 {
    pub v: u32,
}

impl Mthd for SetReservedSwMethod14 {
    const ADDR: u16 = 0x0264;
    const CLASS: u16 = 0xb0c0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.v;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetReservedSwMethod15 {
    pub v: u32,
}

impl Mthd for SetReservedSwMethod15 {
    const ADDR: u16 = 0x0268;
    const CLASS: u16 = 0xb0c0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.v;

        val |= field_u32;

        val
    }
}

pub use cla1c0::InvalidateConstantBufferCacheA;

pub use cla1c0::InvalidateConstantBufferCacheB;

pub use cla1c0::InvalidateConstantBufferCacheC;

pub use cla1c0::SetComputeClassVersion;

pub use cla1c0::CheckComputeClassVersion;

pub use cla1c0::SetQmdVersion;

pub use cla1c0::CheckQmdVersion;

pub use cla1c0::SetCwdSlotCount;

pub use cla1c0::SendPcasA;

pub use cla1c0::SendPcasB;

pub use cla1c0::SendSignalingPcasB;

pub use cla1c0::SetShaderLocalMemoryNonThrottledA;

pub use cla1c0::SetShaderLocalMemoryNonThrottledB;

pub use cla1c0::SetShaderLocalMemoryNonThrottledC;

pub use cla1c0::SetShaderLocalMemoryThrottledA;

pub use cla1c0::SetShaderLocalMemoryThrottledB;

pub use cla1c0::SetShaderLocalMemoryThrottledC;

pub use cla1c0::SetSpaVersion;

pub use cla1c0::SetFalcon00;

pub use cla1c0::SetFalcon01;

pub use cla1c0::SetFalcon02;

pub use cla1c0::SetFalcon03;

pub use cla1c0::SetFalcon04;

pub use cla1c0::SetFalcon05;

pub use cla1c0::SetFalcon06;

pub use cla1c0::SetFalcon07;

pub use cla1c0::SetFalcon08;

pub use cla1c0::SetFalcon09;

pub use cla1c0::SetFalcon10;

pub use cla1c0::SetFalcon11;

pub use cla1c0::SetFalcon12;

pub use cla1c0::SetFalcon13;

pub use cla1c0::SetFalcon14;

pub use cla1c0::SetFalcon15;

pub use cla1c0::SetFalcon16;

pub use cla1c0::SetFalcon17;

pub use cla1c0::SetFalcon18;

pub use cla1c0::SetFalcon19;

pub use cla1c0::SetFalcon20;

pub use cla1c0::SetFalcon21;

pub use cla1c0::SetFalcon22;

pub use cla1c0::SetFalcon23;

pub use cla1c0::SetFalcon24;

pub use cla1c0::SetFalcon25;

pub use cla1c0::SetFalcon26;

pub use cla1c0::SetFalcon27;

pub use cla1c0::SetFalcon28;

pub use cla1c0::SetFalcon29;

pub use cla1c0::SetFalcon30;

pub use cla1c0::SetFalcon31;

pub use cla1c0::SetShaderLocalMemoryWindow;

pub use cla1c0::SetShaderLocalMemoryA;

pub use cla1c0::SetShaderLocalMemoryB;

pub use cla1c0::SetShaderCacheControl;

pub use cla1c0::SetSmTimeoutInterval;

pub use cla1c0::SetSpareNoop12;

pub use cla1c0::SetSpareNoop13;

pub use cla1c0::SetSpareNoop14;

pub use cla1c0::SetSpareNoop15;

pub use cla1c0::SetSpareNoop00;

pub use cla1c0::SetSpareNoop01;

pub use cla1c0::SetSpareNoop02;

pub use cla1c0::SetSpareNoop03;

pub use cla1c0::SetSpareNoop04;

pub use cla1c0::SetSpareNoop05;

pub use cla1c0::SetSpareNoop06;

pub use cla1c0::SetSpareNoop07;

pub use cla1c0::SetSpareNoop08;

pub use cla1c0::SetSpareNoop09;

pub use cla1c0::SetSpareNoop10;

pub use cla1c0::SetSpareNoop11;

pub use cla1c0::InvalidateTextureDataCacheNoWfi;
pub use cla1c0::InvalidateTextureDataCacheNoWfiLines;

pub use cla1c0::ActivatePerfSettingsForComputeContext;

pub use cla1c0::InvalidateSamplerCache;
pub use cla1c0::InvalidateSamplerCacheLines;

pub use cla1c0::InvalidateTextureHeaderCache;
pub use cla1c0::InvalidateTextureHeaderCacheLines;

pub use cla1c0::InvalidateTextureDataCache;
pub use cla1c0::InvalidateTextureDataCacheLines;

pub use cla1c0::InvalidateSamplerCacheNoWfi;
pub use cla1c0::InvalidateSamplerCacheNoWfiLines;

pub use cla1c0::SetShaderExceptions;

pub use cla1c0::SetRenderEnableA;

pub use cla1c0::SetRenderEnableB;

pub use cla1c0::SetRenderEnableC;
pub use cla1c0::SetRenderEnableCMode;

pub use cla1c0::SetTexSamplerPoolA;

pub use cla1c0::SetTexSamplerPoolB;

pub use cla1c0::SetTexSamplerPoolC;

pub use cla1c0::SetTexHeaderPoolA;

pub use cla1c0::SetTexHeaderPoolB;

pub use cla1c0::SetTexHeaderPoolC;

pub use cla1c0::SetProgramRegionA;

pub use cla1c0::SetProgramRegionB;

pub use cla1c0::InvalidateShaderCachesNoWfi;

pub use cla1c0::SetRenderEnableOverride;
pub use cla1c0::SetRenderEnableOverrideMode;

pub use cla1c0::PipeNop;

pub use cla1c0::SetSpare00;

pub use cla1c0::SetSpare01;

pub use cla1c0::SetSpare02;

pub use cla1c0::SetSpare03;

pub use cla1c0::SetReportSemaphoreA;

pub use cla1c0::SetReportSemaphoreB;

pub use cla1c0::SetReportSemaphoreC;

pub use cla1c0::SetReportSemaphoreD;
pub use cla1c0::SetReportSemaphoreDOperation;
pub use cla1c0::SetReportSemaphoreDReductionFormat;
pub use cla1c0::SetReportSemaphoreDReductionOp;
pub use cla1c0::SetReportSemaphoreDStructureSize;

pub use cla1c0::SetBindlessTexture;

pub use cla1c0::SetTrapHandler;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetShaderPerformanceCounterValueUpper {
    pub v: u32,
}

impl ArrayMthd for SetShaderPerformanceCounterValueUpper {
    const CLASS: u16 = 0xb0c0;

    fn addr(i: usize) -> u16 {
        (0x333c + i * 4).try_into().unwrap()
    }

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.v;

        val |= field_u32;

        val
    }
}

pub use cla1c0::SetShaderPerformanceCounterValue;

pub use cla1c0::SetShaderPerformanceCounterEvent;

pub use cla1c0::SetShaderPerformanceCounterControlA;

pub use cla1c0::SetShaderPerformanceCounterControlB;

pub use cla1c0::SetShaderPerformanceCounterTrapControl;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct StartShaderPerformanceCounter {
    pub counter_mask: u32,
}

impl Mthd for StartShaderPerformanceCounter {
    const ADDR: u16 = 0x33e0;
    const CLASS: u16 = 0xb0c0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.counter_mask;
        assert!(field_u32 < (1 << 8));
        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct StopShaderPerformanceCounter {
    pub counter_mask: u32,
}

impl Mthd for StopShaderPerformanceCounter {
    const ADDR: u16 = 0x33e4;
    const CLASS: u16 = 0xb0c0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.counter_mask;
        assert!(field_u32 < (1 << 8));
        val |= field_u32;

        val
    }
}

pub use cla1c0::SetMmeShadowScratch;
