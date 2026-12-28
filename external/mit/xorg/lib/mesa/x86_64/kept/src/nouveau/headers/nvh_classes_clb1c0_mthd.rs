use crate::ArrayMthd;
use crate::Mthd;

use crate::classes::clb0c0::mthd as clb0c0;

// parsed class NVB1C0

pub use clb0c0::SetObject;

pub use clb0c0::NoOperation;

pub use clb0c0::SetNotifyA;

pub use clb0c0::SetNotifyB;

pub use clb0c0::Notify;
pub use clb0c0::NotifyType;

pub use clb0c0::WaitForIdle;

pub use clb0c0::SetGlobalRenderEnableA;

pub use clb0c0::SetGlobalRenderEnableB;

pub use clb0c0::SetGlobalRenderEnableC;
pub use clb0c0::SetGlobalRenderEnableCMode;

pub use clb0c0::SendGoIdle;

pub use clb0c0::PmTrigger;

pub use clb0c0::PmTriggerWfi;

pub use clb0c0::SetInstrumentationMethodHeader;

pub use clb0c0::SetInstrumentationMethodData;

pub use clb0c0::LineLengthIn;

pub use clb0c0::LineCount;

pub use clb0c0::OffsetOutUpper;

pub use clb0c0::OffsetOut;

pub use clb0c0::PitchOut;

pub use clb0c0::SetDstBlockSize;
pub use clb0c0::SetDstBlockSizeDepth;
pub use clb0c0::SetDstBlockSizeHeight;
pub use clb0c0::SetDstBlockSizeWidth;

pub use clb0c0::SetDstWidth;

pub use clb0c0::SetDstHeight;

pub use clb0c0::SetDstDepth;

pub use clb0c0::SetDstLayer;

pub use clb0c0::SetDstOriginBytesX;

pub use clb0c0::SetDstOriginSamplesY;

pub use clb0c0::LaunchDma;
pub use clb0c0::LaunchDmaCompletionType;
pub use clb0c0::LaunchDmaDstMemoryLayout;
pub use clb0c0::LaunchDmaInterruptType;
pub use clb0c0::LaunchDmaReductionFormat;
pub use clb0c0::LaunchDmaReductionOp;
pub use clb0c0::LaunchDmaSemaphoreStructSize;

pub use clb0c0::LoadInlineData;

pub use clb0c0::SetI2MSemaphoreA;

pub use clb0c0::SetI2MSemaphoreB;

pub use clb0c0::SetI2MSemaphoreC;

pub use clb0c0::SetI2MSpareNoop00;

pub use clb0c0::SetI2MSpareNoop01;

pub use clb0c0::SetI2MSpareNoop02;

pub use clb0c0::SetI2MSpareNoop03;

pub use clb0c0::SetValidSpanOverflowAreaA;

pub use clb0c0::SetValidSpanOverflowAreaB;

pub use clb0c0::SetValidSpanOverflowAreaC;

pub use clb0c0::SetCoalesceWaitingPeriodUnit;

pub use clb0c0::PerfmonTransfer;

pub use clb0c0::SetShaderSharedMemoryWindow;

pub use clb0c0::SetSelectMaxwellTextureHeaders;

pub use clb0c0::InvalidateShaderCaches;

pub use clb0c0::SetReservedSwMethod00;

pub use clb0c0::SetReservedSwMethod01;

pub use clb0c0::SetReservedSwMethod02;

pub use clb0c0::SetReservedSwMethod03;

pub use clb0c0::SetReservedSwMethod04;

pub use clb0c0::SetReservedSwMethod05;

pub use clb0c0::SetReservedSwMethod06;

pub use clb0c0::SetReservedSwMethod07;

pub use clb0c0::SetCwdControl;
pub use clb0c0::SetCwdControlSmSelection;

pub use clb0c0::InvalidateTextureHeaderCacheNoWfi;
pub use clb0c0::InvalidateTextureHeaderCacheNoWfiLines;

pub use clb0c0::SetCwdRefCounter;

pub use clb0c0::SetReservedSwMethod08;

pub use clb0c0::SetReservedSwMethod09;

pub use clb0c0::SetReservedSwMethod10;

pub use clb0c0::SetReservedSwMethod11;

pub use clb0c0::SetReservedSwMethod12;

pub use clb0c0::SetReservedSwMethod13;

pub use clb0c0::SetReservedSwMethod14;

pub use clb0c0::SetReservedSwMethod15;

#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum SetGwcScgTypeScgType {
    GraphicsCompute0 = 0x00000000,
    Compute1 = 0x00000001,
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetGwcScgType {
    pub scg_type: SetGwcScgTypeScgType,
}

impl Mthd for SetGwcScgType {
    const ADDR: u16 = 0x026c;
    const CLASS: u16 = 0xb1c0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.scg_type as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetScgControl {
    pub compute1_max_sm_count: u32,
}

impl Mthd for SetScgControl {
    const ADDR: u16 = 0x0270;
    const CLASS: u16 = 0xb1c0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.compute1_max_sm_count;
        assert!(field_u32 < (1 << 9));
        val |= field_u32;

        val
    }
}

pub use clb0c0::InvalidateConstantBufferCacheA;

pub use clb0c0::InvalidateConstantBufferCacheB;

pub use clb0c0::InvalidateConstantBufferCacheC;

pub use clb0c0::SetComputeClassVersion;

pub use clb0c0::CheckComputeClassVersion;

pub use clb0c0::SetQmdVersion;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetWfiConfig {
    pub enable_scg_type_wfi: bool,
}

impl Mthd for SetWfiConfig {
    const ADDR: u16 = 0x028c;
    const CLASS: u16 = 0xb1c0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.enable_scg_type_wfi as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32;

        val
    }
}

pub use clb0c0::CheckQmdVersion;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct WaitForIdleScgType {
    pub v: u32,
}

impl Mthd for WaitForIdleScgType {
    const ADDR: u16 = 0x0294;
    const CLASS: u16 = 0xb1c0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.v;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct InvalidateSkedCaches {
    pub v: u32,
}

impl Mthd for InvalidateSkedCaches {
    const ADDR: u16 = 0x0298;
    const CLASS: u16 = 0xb1c0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.v;
        assert!(field_u32 < (1 << 1));
        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetScgRenderEnableControl {
    pub compute1_uses_render_enable: bool,
}

impl Mthd for SetScgRenderEnableControl {
    const ADDR: u16 = 0x029c;
    const CLASS: u16 = 0xb1c0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.compute1_uses_render_enable as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32;

        val
    }
}

pub use clb0c0::SetCwdSlotCount;

pub use clb0c0::SendPcasA;

pub use clb0c0::SendPcasB;

pub use clb0c0::SendSignalingPcasB;

pub use clb0c0::SetShaderLocalMemoryNonThrottledA;

pub use clb0c0::SetShaderLocalMemoryNonThrottledB;

pub use clb0c0::SetShaderLocalMemoryNonThrottledC;

pub use clb0c0::SetShaderLocalMemoryThrottledA;

pub use clb0c0::SetShaderLocalMemoryThrottledB;

pub use clb0c0::SetShaderLocalMemoryThrottledC;

pub use clb0c0::SetSpaVersion;

pub use clb0c0::SetFalcon00;

pub use clb0c0::SetFalcon01;

pub use clb0c0::SetFalcon02;

pub use clb0c0::SetFalcon03;

pub use clb0c0::SetFalcon04;

pub use clb0c0::SetFalcon05;

pub use clb0c0::SetFalcon06;

pub use clb0c0::SetFalcon07;

pub use clb0c0::SetFalcon08;

pub use clb0c0::SetFalcon09;

pub use clb0c0::SetFalcon10;

pub use clb0c0::SetFalcon11;

pub use clb0c0::SetFalcon12;

pub use clb0c0::SetFalcon13;

pub use clb0c0::SetFalcon14;

pub use clb0c0::SetFalcon15;

pub use clb0c0::SetFalcon16;

pub use clb0c0::SetFalcon17;

pub use clb0c0::SetFalcon18;

pub use clb0c0::SetFalcon19;

pub use clb0c0::SetFalcon20;

pub use clb0c0::SetFalcon21;

pub use clb0c0::SetFalcon22;

pub use clb0c0::SetFalcon23;

pub use clb0c0::SetFalcon24;

pub use clb0c0::SetFalcon25;

pub use clb0c0::SetFalcon26;

pub use clb0c0::SetFalcon27;

pub use clb0c0::SetFalcon28;

pub use clb0c0::SetFalcon29;

pub use clb0c0::SetFalcon30;

pub use clb0c0::SetFalcon31;

pub use clb0c0::SetShaderLocalMemoryWindow;

pub use clb0c0::SetShaderLocalMemoryA;

pub use clb0c0::SetShaderLocalMemoryB;

pub use clb0c0::SetShaderCacheControl;

pub use clb0c0::SetSmTimeoutInterval;

pub use clb0c0::SetSpareNoop12;

pub use clb0c0::SetSpareNoop13;

pub use clb0c0::SetSpareNoop14;

pub use clb0c0::SetSpareNoop15;

pub use clb0c0::SetSpareNoop00;

pub use clb0c0::SetSpareNoop01;

pub use clb0c0::SetSpareNoop02;

pub use clb0c0::SetSpareNoop03;

pub use clb0c0::SetSpareNoop04;

pub use clb0c0::SetSpareNoop05;

pub use clb0c0::SetSpareNoop06;

pub use clb0c0::SetSpareNoop07;

pub use clb0c0::SetSpareNoop08;

pub use clb0c0::SetSpareNoop09;

pub use clb0c0::SetSpareNoop10;

pub use clb0c0::SetSpareNoop11;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct InvalidateSamplerCacheAll {
    pub v: u32,
}

impl Mthd for InvalidateSamplerCacheAll {
    const ADDR: u16 = 0x120c;
    const CLASS: u16 = 0xb1c0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.v;
        assert!(field_u32 < (1 << 1));
        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct InvalidateTextureHeaderCacheAll {
    pub v: u32,
}

impl Mthd for InvalidateTextureHeaderCacheAll {
    const ADDR: u16 = 0x1210;
    const CLASS: u16 = 0xb1c0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.v;
        assert!(field_u32 < (1 << 1));
        val |= field_u32;

        val
    }
}

pub use clb0c0::InvalidateTextureDataCacheNoWfi;
pub use clb0c0::InvalidateTextureDataCacheNoWfiLines;

pub use clb0c0::ActivatePerfSettingsForComputeContext;

pub use clb0c0::InvalidateSamplerCache;
pub use clb0c0::InvalidateSamplerCacheLines;

pub use clb0c0::InvalidateTextureHeaderCache;
pub use clb0c0::InvalidateTextureHeaderCacheLines;

pub use clb0c0::InvalidateTextureDataCache;
pub use clb0c0::InvalidateTextureDataCacheLines;

pub use clb0c0::InvalidateSamplerCacheNoWfi;
pub use clb0c0::InvalidateSamplerCacheNoWfiLines;

pub use clb0c0::SetShaderExceptions;

pub use clb0c0::SetRenderEnableA;

pub use clb0c0::SetRenderEnableB;

pub use clb0c0::SetRenderEnableC;
pub use clb0c0::SetRenderEnableCMode;

pub use clb0c0::SetTexSamplerPoolA;

pub use clb0c0::SetTexSamplerPoolB;

pub use clb0c0::SetTexSamplerPoolC;

pub use clb0c0::SetTexHeaderPoolA;

pub use clb0c0::SetTexHeaderPoolB;

pub use clb0c0::SetTexHeaderPoolC;

pub use clb0c0::SetProgramRegionA;

pub use clb0c0::SetProgramRegionB;

pub use clb0c0::InvalidateShaderCachesNoWfi;

pub use clb0c0::SetRenderEnableOverride;
pub use clb0c0::SetRenderEnableOverrideMode;

pub use clb0c0::PipeNop;

pub use clb0c0::SetSpare00;

pub use clb0c0::SetSpare01;

pub use clb0c0::SetSpare02;

pub use clb0c0::SetSpare03;

pub use clb0c0::SetReportSemaphoreA;

pub use clb0c0::SetReportSemaphoreB;

pub use clb0c0::SetReportSemaphoreC;

pub use clb0c0::SetReportSemaphoreD;
pub use clb0c0::SetReportSemaphoreDOperation;
pub use clb0c0::SetReportSemaphoreDReductionFormat;
pub use clb0c0::SetReportSemaphoreDReductionOp;
pub use clb0c0::SetReportSemaphoreDStructureSize;

pub use clb0c0::SetBindlessTexture;

pub use clb0c0::SetTrapHandler;

pub use clb0c0::SetShaderPerformanceCounterValueUpper;

pub use clb0c0::SetShaderPerformanceCounterValue;

pub use clb0c0::SetShaderPerformanceCounterEvent;

pub use clb0c0::SetShaderPerformanceCounterControlA;

pub use clb0c0::SetShaderPerformanceCounterControlB;

pub use clb0c0::SetShaderPerformanceCounterTrapControl;

pub use clb0c0::StartShaderPerformanceCounter;

pub use clb0c0::StopShaderPerformanceCounter;

pub use clb0c0::SetMmeShadowScratch;
