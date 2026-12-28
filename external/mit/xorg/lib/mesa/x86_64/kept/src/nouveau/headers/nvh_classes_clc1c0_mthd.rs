use crate::ArrayMthd;
use crate::Mthd;

use crate::classes::clb1c0::mthd as clb1c0;

// parsed class NVC1C0

pub use clb1c0::SetObject;

pub use clb1c0::NoOperation;

pub use clb1c0::SetNotifyA;

pub use clb1c0::SetNotifyB;

pub use clb1c0::Notify;
pub use clb1c0::NotifyType;

pub use clb1c0::WaitForIdle;

pub use clb1c0::SetGlobalRenderEnableA;

pub use clb1c0::SetGlobalRenderEnableB;

pub use clb1c0::SetGlobalRenderEnableC;
pub use clb1c0::SetGlobalRenderEnableCMode;

pub use clb1c0::SendGoIdle;

pub use clb1c0::PmTrigger;

pub use clb1c0::PmTriggerWfi;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct FeAtomicSequenceBegin {
    pub v: u32,
}

impl Mthd for FeAtomicSequenceBegin {
    const ADDR: u16 = 0x0148;
    const CLASS: u16 = 0xc1c0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.v;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct FeAtomicSequenceEnd {
    pub v: u32,
}

impl Mthd for FeAtomicSequenceEnd {
    const ADDR: u16 = 0x014c;
    const CLASS: u16 = 0xc1c0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.v;

        val |= field_u32;

        val
    }
}

pub use clb1c0::SetInstrumentationMethodHeader;

pub use clb1c0::SetInstrumentationMethodData;

pub use clb1c0::LineLengthIn;

pub use clb1c0::LineCount;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct OffsetOutUpper {
    pub value: u32,
}

impl Mthd for OffsetOutUpper {
    const ADDR: u16 = 0x0188;
    const CLASS: u16 = 0xc1c0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.value;
        assert!(field_u32 < (1 << 17));
        val |= field_u32;

        val
    }
}

pub use clb1c0::OffsetOut;

pub use clb1c0::PitchOut;

pub use clb1c0::SetDstBlockSize;
pub use clb1c0::SetDstBlockSizeDepth;
pub use clb1c0::SetDstBlockSizeHeight;
pub use clb1c0::SetDstBlockSizeWidth;

pub use clb1c0::SetDstWidth;

pub use clb1c0::SetDstHeight;

pub use clb1c0::SetDstDepth;

pub use clb1c0::SetDstLayer;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetDstOriginBytesX {
    pub v: u32,
}

impl Mthd for SetDstOriginBytesX {
    const ADDR: u16 = 0x01a8;
    const CLASS: u16 = 0xc1c0;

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
    const CLASS: u16 = 0xc1c0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.v;
        assert!(field_u32 < (1 << 17));
        val |= field_u32;

        val
    }
}

pub use clb1c0::LaunchDma;
pub use clb1c0::LaunchDmaCompletionType;
pub use clb1c0::LaunchDmaDstMemoryLayout;
pub use clb1c0::LaunchDmaInterruptType;
pub use clb1c0::LaunchDmaReductionFormat;
pub use clb1c0::LaunchDmaReductionOp;
pub use clb1c0::LaunchDmaSemaphoreStructSize;

pub use clb1c0::LoadInlineData;

pub use clb1c0::SetI2MSemaphoreA;

pub use clb1c0::SetI2MSemaphoreB;

pub use clb1c0::SetI2MSemaphoreC;

pub use clb1c0::SetI2MSpareNoop00;

pub use clb1c0::SetI2MSpareNoop01;

pub use clb1c0::SetI2MSpareNoop02;

pub use clb1c0::SetI2MSpareNoop03;

pub use clb1c0::SetValidSpanOverflowAreaA;

pub use clb1c0::SetValidSpanOverflowAreaB;

pub use clb1c0::SetValidSpanOverflowAreaC;

pub use clb1c0::SetCoalesceWaitingPeriodUnit;

pub use clb1c0::PerfmonTransfer;

pub use clb1c0::SetShaderSharedMemoryWindow;

pub use clb1c0::SetSelectMaxwellTextureHeaders;

pub use clb1c0::InvalidateShaderCaches;

pub use clb1c0::SetReservedSwMethod00;

pub use clb1c0::SetReservedSwMethod01;

pub use clb1c0::SetReservedSwMethod02;

pub use clb1c0::SetReservedSwMethod03;

pub use clb1c0::SetReservedSwMethod04;

pub use clb1c0::SetReservedSwMethod05;

pub use clb1c0::SetReservedSwMethod06;

pub use clb1c0::SetReservedSwMethod07;

pub use clb1c0::SetCwdControl;
pub use clb1c0::SetCwdControlSmSelection;

pub use clb1c0::InvalidateTextureHeaderCacheNoWfi;
pub use clb1c0::InvalidateTextureHeaderCacheNoWfiLines;

pub use clb1c0::SetCwdRefCounter;

pub use clb1c0::SetReservedSwMethod08;

pub use clb1c0::SetReservedSwMethod09;

pub use clb1c0::SetReservedSwMethod10;

pub use clb1c0::SetReservedSwMethod11;

pub use clb1c0::SetReservedSwMethod12;

pub use clb1c0::SetReservedSwMethod13;

pub use clb1c0::SetReservedSwMethod14;

pub use clb1c0::SetReservedSwMethod15;

pub use clb1c0::SetGwcScgType;
pub use clb1c0::SetGwcScgTypeScgType;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetScgControl {
    pub compute1_max_sm_count: u32,
    pub compute1_min_sm_count: u32,
    pub disable_compute1_limit_in_all_compute: bool,
}

impl Mthd for SetScgControl {
    const ADDR: u16 = 0x0270;
    const CLASS: u16 = 0xc1c0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.compute1_max_sm_count;
        assert!(field_u32 < (1 << 9));
        val |= field_u32;

        let field_u32 = self.compute1_min_sm_count;
        assert!(field_u32 < (1 << 9));
        val |= field_u32 << 12;

        let field_u32 = self.disable_compute1_limit_in_all_compute as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 24;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct InvalidateConstantBufferCacheA {
    pub address_upper: u32,
}

impl Mthd for InvalidateConstantBufferCacheA {
    const ADDR: u16 = 0x0274;
    const CLASS: u16 = 0xc1c0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.address_upper;
        assert!(field_u32 < (1 << 17));
        val |= field_u32;

        val
    }
}

pub use clb1c0::InvalidateConstantBufferCacheB;

pub use clb1c0::InvalidateConstantBufferCacheC;

pub use clb1c0::SetComputeClassVersion;

pub use clb1c0::CheckComputeClassVersion;

pub use clb1c0::SetQmdVersion;

pub use clb1c0::SetWfiConfig;

pub use clb1c0::CheckQmdVersion;

pub use clb1c0::WaitForIdleScgType;

pub use clb1c0::InvalidateSkedCaches;

pub use clb1c0::SetScgRenderEnableControl;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetShaderSharedMemoryWindowA {
    pub base_address_upper: u32,
}

impl Mthd for SetShaderSharedMemoryWindowA {
    const ADDR: u16 = 0x02a0;
    const CLASS: u16 = 0xc1c0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.base_address_upper;
        assert!(field_u32 < (1 << 17));
        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetShaderSharedMemoryWindowB {
    pub base_address: u32,
}

impl Mthd for SetShaderSharedMemoryWindowB {
    const ADDR: u16 = 0x02a4;
    const CLASS: u16 = 0xc1c0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.base_address;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct ScgHysteresisControl {
    pub use_timeout_once: bool,
    pub use_null_timeout_once: bool,
}

impl Mthd for ScgHysteresisControl {
    const ADDR: u16 = 0x02a8;
    const CLASS: u16 = 0xc1c0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.use_timeout_once as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32;

        let field_u32 = self.use_null_timeout_once as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 1;

        val
    }
}

pub use clb1c0::SetCwdSlotCount;

pub use clb1c0::SendPcasA;

pub use clb1c0::SendPcasB;

pub use clb1c0::SendSignalingPcasB;

pub use clb1c0::SetShaderLocalMemoryNonThrottledA;

pub use clb1c0::SetShaderLocalMemoryNonThrottledB;

pub use clb1c0::SetShaderLocalMemoryNonThrottledC;

pub use clb1c0::SetShaderLocalMemoryThrottledA;

pub use clb1c0::SetShaderLocalMemoryThrottledB;

pub use clb1c0::SetShaderLocalMemoryThrottledC;

pub use clb1c0::SetSpaVersion;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetInlineQmdAddressA {
    pub qmd_address_shifted8_upper: u32,
}

impl Mthd for SetInlineQmdAddressA {
    const ADDR: u16 = 0x0318;
    const CLASS: u16 = 0xc1c0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.qmd_address_shifted8_upper;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetInlineQmdAddressB {
    pub qmd_address_shifted8_lower: u32,
}

impl Mthd for SetInlineQmdAddressB {
    const ADDR: u16 = 0x031c;
    const CLASS: u16 = 0xc1c0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.qmd_address_shifted8_lower;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct LoadInlineQmdData {
    pub v: u32,
}

impl ArrayMthd for LoadInlineQmdData {
    const CLASS: u16 = 0xc1c0;

    fn addr(i: usize) -> u16 {
        (0x0320 + i * 4).try_into().unwrap()
    }

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.v;

        val |= field_u32;

        val
    }
}

pub use clb1c0::SetFalcon00;

pub use clb1c0::SetFalcon01;

pub use clb1c0::SetFalcon02;

pub use clb1c0::SetFalcon03;

pub use clb1c0::SetFalcon04;

pub use clb1c0::SetFalcon05;

pub use clb1c0::SetFalcon06;

pub use clb1c0::SetFalcon07;

pub use clb1c0::SetFalcon08;

pub use clb1c0::SetFalcon09;

pub use clb1c0::SetFalcon10;

pub use clb1c0::SetFalcon11;

pub use clb1c0::SetFalcon12;

pub use clb1c0::SetFalcon13;

pub use clb1c0::SetFalcon14;

pub use clb1c0::SetFalcon15;

pub use clb1c0::SetFalcon16;

pub use clb1c0::SetFalcon17;

pub use clb1c0::SetFalcon18;

pub use clb1c0::SetFalcon19;

pub use clb1c0::SetFalcon20;

pub use clb1c0::SetFalcon21;

pub use clb1c0::SetFalcon22;

pub use clb1c0::SetFalcon23;

pub use clb1c0::SetFalcon24;

pub use clb1c0::SetFalcon25;

pub use clb1c0::SetFalcon26;

pub use clb1c0::SetFalcon27;

pub use clb1c0::SetFalcon28;

pub use clb1c0::SetFalcon29;

pub use clb1c0::SetFalcon30;

pub use clb1c0::SetFalcon31;

pub use clb1c0::SetShaderLocalMemoryWindow;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetShaderLocalMemoryA {
    pub address_upper: u32,
}

impl Mthd for SetShaderLocalMemoryA {
    const ADDR: u16 = 0x0790;
    const CLASS: u16 = 0xc1c0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.address_upper;
        assert!(field_u32 < (1 << 17));
        val |= field_u32;

        val
    }
}

pub use clb1c0::SetShaderLocalMemoryB;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetShaderLocalMemoryWindowA {
    pub base_address_upper: u32,
}

impl Mthd for SetShaderLocalMemoryWindowA {
    const ADDR: u16 = 0x07b0;
    const CLASS: u16 = 0xc1c0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.base_address_upper;
        assert!(field_u32 < (1 << 17));
        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetShaderLocalMemoryWindowB {
    pub base_address: u32,
}

impl Mthd for SetShaderLocalMemoryWindowB {
    const ADDR: u16 = 0x07b4;
    const CLASS: u16 = 0xc1c0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.base_address;

        val |= field_u32;

        val
    }
}

pub use clb1c0::SetShaderCacheControl;

pub use clb1c0::SetSmTimeoutInterval;

pub use clb1c0::SetSpareNoop12;

pub use clb1c0::SetSpareNoop13;

pub use clb1c0::SetSpareNoop14;

pub use clb1c0::SetSpareNoop15;

pub use clb1c0::SetSpareNoop00;

pub use clb1c0::SetSpareNoop01;

pub use clb1c0::SetSpareNoop02;

pub use clb1c0::SetSpareNoop03;

pub use clb1c0::SetSpareNoop04;

pub use clb1c0::SetSpareNoop05;

pub use clb1c0::SetSpareNoop06;

pub use clb1c0::SetSpareNoop07;

pub use clb1c0::SetSpareNoop08;

pub use clb1c0::SetSpareNoop09;

pub use clb1c0::SetSpareNoop10;

pub use clb1c0::SetSpareNoop11;

pub use clb1c0::InvalidateSamplerCacheAll;

pub use clb1c0::InvalidateTextureHeaderCacheAll;

pub use clb1c0::InvalidateTextureDataCacheNoWfi;
pub use clb1c0::InvalidateTextureDataCacheNoWfiLines;

pub use clb1c0::ActivatePerfSettingsForComputeContext;

pub use clb1c0::InvalidateSamplerCache;
pub use clb1c0::InvalidateSamplerCacheLines;

pub use clb1c0::InvalidateTextureHeaderCache;
pub use clb1c0::InvalidateTextureHeaderCacheLines;

pub use clb1c0::InvalidateTextureDataCache;
pub use clb1c0::InvalidateTextureDataCacheLines;

pub use clb1c0::InvalidateSamplerCacheNoWfi;
pub use clb1c0::InvalidateSamplerCacheNoWfiLines;

pub use clb1c0::SetShaderExceptions;

pub use clb1c0::SetRenderEnableA;

pub use clb1c0::SetRenderEnableB;

pub use clb1c0::SetRenderEnableC;
pub use clb1c0::SetRenderEnableCMode;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetTexSamplerPoolA {
    pub offset_upper: u32,
}

impl Mthd for SetTexSamplerPoolA {
    const ADDR: u16 = 0x155c;
    const CLASS: u16 = 0xc1c0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset_upper;
        assert!(field_u32 < (1 << 17));
        val |= field_u32;

        val
    }
}

pub use clb1c0::SetTexSamplerPoolB;

pub use clb1c0::SetTexSamplerPoolC;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetTexHeaderPoolA {
    pub offset_upper: u32,
}

impl Mthd for SetTexHeaderPoolA {
    const ADDR: u16 = 0x1574;
    const CLASS: u16 = 0xc1c0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset_upper;
        assert!(field_u32 < (1 << 17));
        val |= field_u32;

        val
    }
}

pub use clb1c0::SetTexHeaderPoolB;

pub use clb1c0::SetTexHeaderPoolC;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetProgramRegionA {
    pub address_upper: u32,
}

impl Mthd for SetProgramRegionA {
    const ADDR: u16 = 0x1608;
    const CLASS: u16 = 0xc1c0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.address_upper;
        assert!(field_u32 < (1 << 17));
        val |= field_u32;

        val
    }
}

pub use clb1c0::SetProgramRegionB;

pub use clb1c0::InvalidateShaderCachesNoWfi;

pub use clb1c0::SetRenderEnableOverride;
pub use clb1c0::SetRenderEnableOverrideMode;

pub use clb1c0::PipeNop;

pub use clb1c0::SetSpare00;

pub use clb1c0::SetSpare01;

pub use clb1c0::SetSpare02;

pub use clb1c0::SetSpare03;

pub use clb1c0::SetReportSemaphoreA;

pub use clb1c0::SetReportSemaphoreB;

pub use clb1c0::SetReportSemaphoreC;

pub use clb1c0::SetReportSemaphoreD;
pub use clb1c0::SetReportSemaphoreDOperation;
pub use clb1c0::SetReportSemaphoreDReductionFormat;
pub use clb1c0::SetReportSemaphoreDReductionOp;
pub use clb1c0::SetReportSemaphoreDStructureSize;

pub use clb1c0::SetBindlessTexture;

pub use clb1c0::SetTrapHandler;

pub use clb1c0::SetShaderPerformanceCounterValueUpper;

pub use clb1c0::SetShaderPerformanceCounterValue;

pub use clb1c0::SetShaderPerformanceCounterEvent;

pub use clb1c0::SetShaderPerformanceCounterControlA;

pub use clb1c0::SetShaderPerformanceCounterControlB;

pub use clb1c0::SetShaderPerformanceCounterTrapControl;

pub use clb1c0::StartShaderPerformanceCounter;

pub use clb1c0::StopShaderPerformanceCounter;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetShaderPerformanceCounterSctlFilter {
    pub v: u32,
}

impl Mthd for SetShaderPerformanceCounterSctlFilter {
    const ADDR: u16 = 0x33e8;
    const CLASS: u16 = 0xc1c0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.v;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetShaderPerformanceCounterCoreMioFilter {
    pub v: u32,
}

impl Mthd for SetShaderPerformanceCounterCoreMioFilter {
    const ADDR: u16 = 0x33ec;
    const CLASS: u16 = 0xc1c0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.v;

        val |= field_u32;

        val
    }
}

pub use clb1c0::SetMmeShadowScratch;
