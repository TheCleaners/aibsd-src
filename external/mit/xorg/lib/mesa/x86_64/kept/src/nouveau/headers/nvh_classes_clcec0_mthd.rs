use crate::ArrayMthd;
use crate::Mthd;

use crate::classes::clcdc0::mthd as clcdc0;

// parsed class NVCEC0

pub use clcdc0::SetObject;

pub use clcdc0::NoOperation;

pub use clcdc0::SetNotifyA;

pub use clcdc0::SetNotifyB;

pub use clcdc0::Notify;
pub use clcdc0::NotifyType;

pub use clcdc0::WaitForIdle;

pub use clcdc0::LoadMmeInstructionRamPointer;

pub use clcdc0::LoadMmeInstructionRam;

pub use clcdc0::LoadMmeStartAddressRamPointer;

pub use clcdc0::LoadMmeStartAddressRam;

pub use clcdc0::SetMmeShadowRamControl;
pub use clcdc0::SetMmeShadowRamControlMode;

pub use clcdc0::SetGlobalRenderEnableA;

pub use clcdc0::SetGlobalRenderEnableB;

pub use clcdc0::SetGlobalRenderEnableC;
pub use clcdc0::SetGlobalRenderEnableCMode;

pub use clcdc0::SendGoIdle;

pub use clcdc0::PmTrigger;

pub use clcdc0::PmTriggerWfi;

pub use clcdc0::FeAtomicSequenceBegin;

pub use clcdc0::FeAtomicSequenceEnd;

pub use clcdc0::SetInstrumentationMethodHeader;

pub use clcdc0::SetInstrumentationMethodData;

pub use clcdc0::SetReportSemaphorePayloadLower;

pub use clcdc0::SetReportSemaphorePayloadUpper;

pub use clcdc0::SetReportSemaphoreAddressLower;

pub use clcdc0::SetReportSemaphoreAddressUpper;

pub use clcdc0::ReportSemaphoreExecute;
pub use clcdc0::ReportSemaphoreExecuteOperation;
pub use clcdc0::ReportSemaphoreExecuteReductionFormat;
pub use clcdc0::ReportSemaphoreExecuteReductionOp;
pub use clcdc0::ReportSemaphoreExecuteStructureSize;
pub use clcdc0::ReportSemaphoreExecuteTrapType;

pub use clcdc0::LineLengthIn;

pub use clcdc0::LineCount;

pub use clcdc0::OffsetOutUpper;

pub use clcdc0::OffsetOut;

pub use clcdc0::PitchOut;

pub use clcdc0::LaunchDma;
pub use clcdc0::LaunchDmaCompletionType;
pub use clcdc0::LaunchDmaDstMemoryLayout;
pub use clcdc0::LaunchDmaInterruptType;
pub use clcdc0::LaunchDmaReductionFormat;
pub use clcdc0::LaunchDmaReductionOp;
pub use clcdc0::LaunchDmaSemaphoreStructSize;

pub use clcdc0::LoadInlineData;

pub use clcdc0::SetI2MSemaphoreA;

pub use clcdc0::SetI2MSemaphoreB;

pub use clcdc0::SetI2MSemaphoreC;

pub use clcdc0::SetSmScgControl;

pub use clcdc0::SetMmeSwitchState;

pub use clcdc0::SetI2MSpareNoop00;

pub use clcdc0::SetI2MSpareNoop01;

pub use clcdc0::SetI2MSpareNoop02;

pub use clcdc0::SetI2MSpareNoop03;

pub use clcdc0::SetValidSpanOverflowAreaA;

pub use clcdc0::SetValidSpanOverflowAreaB;

pub use clcdc0::SetValidSpanOverflowAreaC;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct UpdateAllComputeControl {
    pub valid: bool,
    pub stick_in_compute_in_graphics_mode: bool,
}

impl Mthd for UpdateAllComputeControl {
    const ADDR: u16 = 0x020c;
    const CLASS: u16 = 0xcec0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.valid as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32;

        let field_u32 = self.stick_in_compute_in_graphics_mode as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 4;

        val
    }
}

pub use clcdc0::PerfmonTransfer;

pub use clcdc0::InvalidateShaderCaches;

pub use clcdc0::SetReservedSwMethod00;

pub use clcdc0::SetReservedSwMethod01;

pub use clcdc0::SetReservedSwMethod02;

pub use clcdc0::SetReservedSwMethod03;

pub use clcdc0::SetReservedSwMethod04;

pub use clcdc0::SetReservedSwMethod05;

pub use clcdc0::SetReservedSwMethod06;

pub use clcdc0::SetReservedSwMethod07;

pub use clcdc0::InvalidateTextureHeaderCacheNoWfi;
pub use clcdc0::InvalidateTextureHeaderCacheNoWfiLines;

pub use clcdc0::SetCwdRefCounter;

pub use clcdc0::SetReservedSwMethod08;

pub use clcdc0::SetReservedSwMethod09;

pub use clcdc0::SetReservedSwMethod10;

pub use clcdc0::SetReservedSwMethod11;

pub use clcdc0::SetReservedSwMethod12;

pub use clcdc0::SetReservedSwMethod13;

pub use clcdc0::SetReservedSwMethod14;

pub use clcdc0::SetReservedSwMethod15;

pub use clcdc0::SetComputeClassVersion;

pub use clcdc0::CheckComputeClassVersion;

pub use clcdc0::SetQmdVersion;

pub use clcdc0::InvalidateSkedCaches;

pub use clcdc0::SetShaderSharedMemoryWindowA;

pub use clcdc0::SetShaderSharedMemoryWindowB;

pub use clcdc0::SetCwdSlotCount;

pub use clcdc0::SendPcasA;

pub use clcdc0::SendPcasB;

pub use clcdc0::SendSignalingPcasB;

pub use clcdc0::SendSignalingPcas2B;
pub use clcdc0::SendSignalingPcas2BPcasAction;

pub use clcdc0::SetSkedCacheControl;

pub use clcdc0::SetShaderLocalMemoryNonThrottledA;

pub use clcdc0::SetShaderLocalMemoryNonThrottledB;

pub use clcdc0::SetShaderLocalMemoryNonThrottledC;

pub use clcdc0::SetSpaVersion;

pub use clcdc0::SetInlineQmdAddressA;
pub use clcdc0::SetInlineQmdAddressAInlineSize;

pub use clcdc0::SetInlineQmdAddressB;

pub use clcdc0::LoadInlineQmdData;

pub use clcdc0::SetFalcon00;

pub use clcdc0::SetFalcon01;

pub use clcdc0::SetFalcon02;

pub use clcdc0::SetFalcon03;

pub use clcdc0::SetFalcon04;

pub use clcdc0::SetFalcon05;

pub use clcdc0::SetFalcon06;

pub use clcdc0::SetFalcon07;

pub use clcdc0::SetFalcon08;

pub use clcdc0::SetFalcon09;

pub use clcdc0::SetFalcon10;

pub use clcdc0::SetFalcon11;

pub use clcdc0::SetFalcon12;

pub use clcdc0::SetFalcon13;

pub use clcdc0::SetFalcon14;

pub use clcdc0::SetFalcon15;

pub use clcdc0::SetMmeMemAddressA;

pub use clcdc0::SetMmeMemAddressB;

pub use clcdc0::SetMmeDataRamAddress;

pub use clcdc0::MmeDmaRead;

pub use clcdc0::MmeDmaReadFifoed;

pub use clcdc0::MmeDmaWrite;

pub use clcdc0::MmeDmaReduction;
pub use clcdc0::MmeDmaReductionReductionFormat;
pub use clcdc0::MmeDmaReductionReductionOp;
pub use clcdc0::MmeDmaReductionReductionSize;

pub use clcdc0::MmeDmaSysmembar;

pub use clcdc0::MmeDmaSync;

pub use clcdc0::EventStartTrigger;

pub use clcdc0::EventStopTrigger;

pub use clcdc0::SetShaderLocalMemoryA;

pub use clcdc0::SetShaderLocalMemoryB;

pub use clcdc0::SetTextureHeaderVersion;

pub use clcdc0::SetShaderLocalMemoryWindowA;

pub use clcdc0::SetShaderLocalMemoryWindowB;

pub use clcdc0::SetMonitoredFenceSignalAddressBaseA;

pub use clcdc0::SetMonitoredFenceSignalAddressBaseB;

pub use clcdc0::ThrottleSm;

pub use clcdc0::SetShaderCacheControl;

pub use clcdc0::SetScgComputeSchedulingParameters;

pub use clcdc0::SetSmTimeoutInterval;

pub use clcdc0::MmeDmaWriteMethodBarrier;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetWfiFilterState {
    pub filter_host_wfi: bool,
}

impl Mthd for SetWfiFilterState {
    const ADDR: u16 = 0x0f10;
    const CLASS: u16 = 0xcec0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.filter_host_wfi as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32;

        val
    }
}

pub use clcdc0::EventStopTriggerWfi;

pub use clcdc0::InvalidateTextureDataCacheNoWfi;
pub use clcdc0::InvalidateTextureDataCacheNoWfiLines;

pub use clcdc0::ActivatePerfSettingsForComputeContext;

pub use clcdc0::InvalidateSamplerCache;
pub use clcdc0::InvalidateSamplerCacheLines;

pub use clcdc0::InvalidateTextureHeaderCache;
pub use clcdc0::InvalidateTextureHeaderCacheLines;

pub use clcdc0::InvalidateTextureDataCache;
pub use clcdc0::InvalidateTextureDataCacheLines;

pub use clcdc0::InvalidateSamplerCacheNoWfi;
pub use clcdc0::InvalidateSamplerCacheNoWfiLines;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct InvalidateSamplerCacheByTag {
    pub tag: u32,
}

impl Mthd for InvalidateSamplerCacheByTag {
    const ADDR: u16 = 0x1458;
    const CLASS: u16 = 0xcec0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.tag;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct InvalidateTextureHeaderCacheByTag {
    pub tag: u32,
}

impl Mthd for InvalidateTextureHeaderCacheByTag {
    const ADDR: u16 = 0x145c;
    const CLASS: u16 = 0xcec0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.tag;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct InvalidateTextureDataCacheByTag {
    pub tag: u32,
}

impl Mthd for InvalidateTextureDataCacheByTag {
    const ADDR: u16 = 0x1460;
    const CLASS: u16 = 0xcec0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.tag;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetMmeTaskEventState {
    pub flush_macro: u32,
    pub tsg_event_enable: bool,
    pub host_wfi_enable: bool,
    pub fe_compute_method_wfi_enable: bool,
    pub fe_subch_switch_wfi_enable: bool,
}

impl Mthd for SetMmeTaskEventState {
    const ADDR: u16 = 0x1464;
    const CLASS: u16 = 0xcec0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.flush_macro;
        assert!(field_u32 < (1 << 8));
        val |= field_u32;

        let field_u32 = self.tsg_event_enable as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 8;

        let field_u32 = self.host_wfi_enable as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 9;

        let field_u32 = self.fe_compute_method_wfi_enable as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 10;

        let field_u32 = self.fe_subch_switch_wfi_enable as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 11;

        val
    }
}

pub use clcdc0::SetShaderExceptions;

pub use clcdc0::SetRenderEnableA;

pub use clcdc0::SetRenderEnableB;

pub use clcdc0::SetRenderEnableC;
pub use clcdc0::SetRenderEnableCMode;

pub use clcdc0::SetTexSamplerPoolA;

pub use clcdc0::SetTexSamplerPoolB;

pub use clcdc0::SetTexSamplerPoolC;

pub use clcdc0::SetTexHeaderPoolA;

pub use clcdc0::SetTexHeaderPoolB;

pub use clcdc0::SetTexHeaderPoolC;

pub use clcdc0::InvalidateShaderCachesNoWfi;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct InvalidateSamplerCacheByTagNoWfi {
    pub tag: u32,
}

impl Mthd for InvalidateSamplerCacheByTagNoWfi {
    const ADDR: u16 = 0x1930;
    const CLASS: u16 = 0xcec0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.tag;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct InvalidateTextureHeaderCacheByTagNoWfi {
    pub tag: u32,
}

impl Mthd for InvalidateTextureHeaderCacheByTagNoWfi {
    const ADDR: u16 = 0x1934;
    const CLASS: u16 = 0xcec0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.tag;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct InvalidateTextureDataCacheByTagNoWfi {
    pub tag: u32,
}

impl Mthd for InvalidateTextureDataCacheByTagNoWfi {
    const ADDR: u16 = 0x1938;
    const CLASS: u16 = 0xcec0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.tag;

        val |= field_u32;

        val
    }
}

pub use clcdc0::SetRenderEnableOverride;
pub use clcdc0::SetRenderEnableOverrideMode;

pub use clcdc0::PipeNop;

pub use clcdc0::SetSpare00;

pub use clcdc0::SetSpare01;

pub use clcdc0::SetSpare02;

pub use clcdc0::SetSpare03;

pub use clcdc0::SetReportSemaphoreA;

pub use clcdc0::SetReportSemaphoreB;

pub use clcdc0::SetReportSemaphoreC;

pub use clcdc0::SetReportSemaphoreD;
pub use clcdc0::SetReportSemaphoreDOperation;
pub use clcdc0::SetReportSemaphoreDReductionFormat;
pub use clcdc0::SetReportSemaphoreDReductionOp;
pub use clcdc0::SetReportSemaphoreDStructureSize;

pub use clcdc0::SetTrapHandlerA;

pub use clcdc0::SetTrapHandlerB;

pub use clcdc0::SetBindlessTexture;

pub use clcdc0::SetShaderPerformanceSnapshotCounterValue;

pub use clcdc0::SetShaderPerformanceSnapshotCounterValueUpper;

pub use clcdc0::EnableShaderPerformanceSnapshotCounter;

pub use clcdc0::DisableShaderPerformanceSnapshotCounter;

pub use clcdc0::SetShaderPerformanceCounterValueUpper;

pub use clcdc0::SetShaderPerformanceCounterValue;

pub use clcdc0::SetShaderPerformanceCounterEvent;

pub use clcdc0::SetShaderPerformanceCounterControlA;

pub use clcdc0::SetShaderPerformanceCounterControlB;

pub use clcdc0::SetShaderPerformanceCounterTrapControl;

pub use clcdc0::StartShaderPerformanceCounter;

pub use clcdc0::StopShaderPerformanceCounter;

pub use clcdc0::SetShaderPerformanceCounterSctlFilter;

pub use clcdc0::SetShaderPerformanceCounterCoreMioFilter;

pub use clcdc0::SetMmeShadowScratch;

pub use clcdc0::CallMmeMacro;

pub use clcdc0::CallMmeData;
