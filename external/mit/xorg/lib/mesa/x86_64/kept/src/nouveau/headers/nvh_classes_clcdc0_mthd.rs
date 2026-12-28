use crate::ArrayMthd;
use crate::Mthd;

use crate::classes::clcbc0::mthd as clcbc0;

// parsed class NVCDC0

pub use clcbc0::SetObject;

pub use clcbc0::NoOperation;

pub use clcbc0::SetNotifyA;

pub use clcbc0::SetNotifyB;

pub use clcbc0::Notify;
pub use clcbc0::NotifyType;

pub use clcbc0::WaitForIdle;

pub use clcbc0::LoadMmeInstructionRamPointer;

pub use clcbc0::LoadMmeInstructionRam;

pub use clcbc0::LoadMmeStartAddressRamPointer;

pub use clcbc0::LoadMmeStartAddressRam;

pub use clcbc0::SetMmeShadowRamControl;
pub use clcbc0::SetMmeShadowRamControlMode;

pub use clcbc0::SetGlobalRenderEnableA;

pub use clcbc0::SetGlobalRenderEnableB;

pub use clcbc0::SetGlobalRenderEnableC;
pub use clcbc0::SetGlobalRenderEnableCMode;

pub use clcbc0::SendGoIdle;

pub use clcbc0::PmTrigger;

pub use clcbc0::PmTriggerWfi;

pub use clcbc0::FeAtomicSequenceBegin;

pub use clcbc0::FeAtomicSequenceEnd;

pub use clcbc0::SetInstrumentationMethodHeader;

pub use clcbc0::SetInstrumentationMethodData;

pub use clcbc0::SetReportSemaphorePayloadLower;

pub use clcbc0::SetReportSemaphorePayloadUpper;

pub use clcbc0::SetReportSemaphoreAddressLower;

pub use clcbc0::SetReportSemaphoreAddressUpper;

pub use clcbc0::ReportSemaphoreExecute;
pub use clcbc0::ReportSemaphoreExecuteOperation;
pub use clcbc0::ReportSemaphoreExecuteReductionFormat;
pub use clcbc0::ReportSemaphoreExecuteReductionOp;
pub use clcbc0::ReportSemaphoreExecuteStructureSize;
pub use clcbc0::ReportSemaphoreExecuteTrapType;

pub use clcbc0::LineLengthIn;

pub use clcbc0::LineCount;

pub use clcbc0::OffsetOutUpper;

pub use clcbc0::OffsetOut;

pub use clcbc0::PitchOut;

pub use clcbc0::LaunchDma;
pub use clcbc0::LaunchDmaCompletionType;
pub use clcbc0::LaunchDmaDstMemoryLayout;
pub use clcbc0::LaunchDmaInterruptType;
pub use clcbc0::LaunchDmaReductionFormat;
pub use clcbc0::LaunchDmaReductionOp;
pub use clcbc0::LaunchDmaSemaphoreStructSize;

pub use clcbc0::LoadInlineData;

pub use clcbc0::SetI2MSemaphoreA;

pub use clcbc0::SetI2MSemaphoreB;

pub use clcbc0::SetI2MSemaphoreC;

pub use clcbc0::SetSmScgControl;

pub use clcbc0::SetMmeSwitchState;

pub use clcbc0::SetI2MSpareNoop00;

pub use clcbc0::SetI2MSpareNoop01;

pub use clcbc0::SetI2MSpareNoop02;

pub use clcbc0::SetI2MSpareNoop03;

pub use clcbc0::SetValidSpanOverflowAreaA;

pub use clcbc0::SetValidSpanOverflowAreaB;

pub use clcbc0::SetValidSpanOverflowAreaC;

pub use clcbc0::PerfmonTransfer;

pub use clcbc0::InvalidateShaderCaches;

pub use clcbc0::SetReservedSwMethod00;

pub use clcbc0::SetReservedSwMethod01;

pub use clcbc0::SetReservedSwMethod02;

pub use clcbc0::SetReservedSwMethod03;

pub use clcbc0::SetReservedSwMethod04;

pub use clcbc0::SetReservedSwMethod05;

pub use clcbc0::SetReservedSwMethod06;

pub use clcbc0::SetReservedSwMethod07;

pub use clcbc0::InvalidateTextureHeaderCacheNoWfi;
pub use clcbc0::InvalidateTextureHeaderCacheNoWfiLines;

pub use clcbc0::SetCwdRefCounter;

pub use clcbc0::SetReservedSwMethod08;

pub use clcbc0::SetReservedSwMethod09;

pub use clcbc0::SetReservedSwMethod10;

pub use clcbc0::SetReservedSwMethod11;

pub use clcbc0::SetReservedSwMethod12;

pub use clcbc0::SetReservedSwMethod13;

pub use clcbc0::SetReservedSwMethod14;

pub use clcbc0::SetReservedSwMethod15;

pub use clcbc0::SetComputeClassVersion;

pub use clcbc0::CheckComputeClassVersion;

pub use clcbc0::SetQmdVersion;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct InvalidateSkedCaches {
    pub force_ignore_veid: bool,
}

impl Mthd for InvalidateSkedCaches {
    const ADDR: u16 = 0x0298;
    const CLASS: u16 = 0xcdc0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.force_ignore_veid as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32;

        val
    }
}

pub use clcbc0::SetShaderSharedMemoryWindowA;

pub use clcbc0::SetShaderSharedMemoryWindowB;

pub use clcbc0::SetCwdSlotCount;

pub use clcbc0::SendPcasA;

pub use clcbc0::SendPcasB;

pub use clcbc0::SendSignalingPcasB;

pub use clcbc0::SendSignalingPcas2B;
pub use clcbc0::SendSignalingPcas2BPcasAction;

pub use clcbc0::SetSkedCacheControl;

pub use clcbc0::SetShaderLocalMemoryNonThrottledA;

pub use clcbc0::SetShaderLocalMemoryNonThrottledB;

pub use clcbc0::SetShaderLocalMemoryNonThrottledC;

pub use clcbc0::SetSpaVersion;

pub use clcbc0::SetInlineQmdAddressA;
pub use clcbc0::SetInlineQmdAddressAInlineSize;

pub use clcbc0::SetInlineQmdAddressB;

pub use clcbc0::LoadInlineQmdData;

pub use clcbc0::SetFalcon00;

pub use clcbc0::SetFalcon01;

pub use clcbc0::SetFalcon02;

pub use clcbc0::SetFalcon03;

pub use clcbc0::SetFalcon04;

pub use clcbc0::SetFalcon05;

pub use clcbc0::SetFalcon06;

pub use clcbc0::SetFalcon07;

pub use clcbc0::SetFalcon08;

pub use clcbc0::SetFalcon09;

pub use clcbc0::SetFalcon10;

pub use clcbc0::SetFalcon11;

pub use clcbc0::SetFalcon12;

pub use clcbc0::SetFalcon13;

pub use clcbc0::SetFalcon14;

pub use clcbc0::SetFalcon15;

pub use clcbc0::SetMmeMemAddressA;

pub use clcbc0::SetMmeMemAddressB;

pub use clcbc0::SetMmeDataRamAddress;

pub use clcbc0::MmeDmaRead;

pub use clcbc0::MmeDmaReadFifoed;

pub use clcbc0::MmeDmaWrite;

pub use clcbc0::MmeDmaReduction;
pub use clcbc0::MmeDmaReductionReductionFormat;
pub use clcbc0::MmeDmaReductionReductionOp;
pub use clcbc0::MmeDmaReductionReductionSize;

pub use clcbc0::MmeDmaSysmembar;

pub use clcbc0::MmeDmaSync;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct EventStartTrigger {
    pub v: u32,
}

impl Mthd for EventStartTrigger {
    const ADDR: u16 = 0x074c;
    const CLASS: u16 = 0xcdc0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.v;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct EventStopTrigger {
    pub v: u32,
}

impl Mthd for EventStopTrigger {
    const ADDR: u16 = 0x075c;
    const CLASS: u16 = 0xcdc0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.v;

        val |= field_u32;

        val
    }
}

pub use clcbc0::SetShaderLocalMemoryA;

pub use clcbc0::SetShaderLocalMemoryB;

pub use clcbc0::SetTextureHeaderVersion;

pub use clcbc0::SetShaderLocalMemoryWindowA;

pub use clcbc0::SetShaderLocalMemoryWindowB;

pub use clcbc0::SetMonitoredFenceSignalAddressBaseA;

pub use clcbc0::SetMonitoredFenceSignalAddressBaseB;

pub use clcbc0::ThrottleSm;

pub use clcbc0::SetShaderCacheControl;

pub use clcbc0::SetScgComputeSchedulingParameters;

pub use clcbc0::SetSmTimeoutInterval;

pub use clcbc0::MmeDmaWriteMethodBarrier;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct EventStopTriggerWfi {
    pub v: u32,
}

impl Mthd for EventStopTriggerWfi {
    const ADDR: u16 = 0x0ffc;
    const CLASS: u16 = 0xcdc0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.v;

        val |= field_u32;

        val
    }
}

pub use clcbc0::InvalidateTextureDataCacheNoWfi;
pub use clcbc0::InvalidateTextureDataCacheNoWfiLines;

pub use clcbc0::ActivatePerfSettingsForComputeContext;

pub use clcbc0::InvalidateSamplerCache;
pub use clcbc0::InvalidateSamplerCacheLines;

pub use clcbc0::InvalidateTextureHeaderCache;
pub use clcbc0::InvalidateTextureHeaderCacheLines;

pub use clcbc0::InvalidateTextureDataCache;
pub use clcbc0::InvalidateTextureDataCacheLines;

pub use clcbc0::InvalidateSamplerCacheNoWfi;
pub use clcbc0::InvalidateSamplerCacheNoWfiLines;

pub use clcbc0::SetShaderExceptions;

pub use clcbc0::SetRenderEnableA;

pub use clcbc0::SetRenderEnableB;

pub use clcbc0::SetRenderEnableC;
pub use clcbc0::SetRenderEnableCMode;

pub use clcbc0::SetTexSamplerPoolA;

pub use clcbc0::SetTexSamplerPoolB;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetTexSamplerPoolC {
    pub maximum_index: u32,
}

impl Mthd for SetTexSamplerPoolC {
    const ADDR: u16 = 0x1564;
    const CLASS: u16 = 0xcdc0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.maximum_index;

        val |= field_u32;

        val
    }
}

pub use clcbc0::SetTexHeaderPoolA;

pub use clcbc0::SetTexHeaderPoolB;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetTexHeaderPoolC {
    pub maximum_index: u32,
}

impl Mthd for SetTexHeaderPoolC {
    const ADDR: u16 = 0x157c;
    const CLASS: u16 = 0xcdc0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.maximum_index;

        val |= field_u32;

        val
    }
}

pub use clcbc0::InvalidateShaderCachesNoWfi;

pub use clcbc0::SetRenderEnableOverride;
pub use clcbc0::SetRenderEnableOverrideMode;

pub use clcbc0::PipeNop;

pub use clcbc0::SetSpare00;

pub use clcbc0::SetSpare01;

pub use clcbc0::SetSpare02;

pub use clcbc0::SetSpare03;

pub use clcbc0::SetReportSemaphoreA;

pub use clcbc0::SetReportSemaphoreB;

pub use clcbc0::SetReportSemaphoreC;

pub use clcbc0::SetReportSemaphoreD;
pub use clcbc0::SetReportSemaphoreDOperation;
pub use clcbc0::SetReportSemaphoreDReductionFormat;
pub use clcbc0::SetReportSemaphoreDReductionOp;
pub use clcbc0::SetReportSemaphoreDStructureSize;

pub use clcbc0::SetTrapHandlerA;

pub use clcbc0::SetTrapHandlerB;

pub use clcbc0::SetBindlessTexture;

pub use clcbc0::SetShaderPerformanceSnapshotCounterValue;

pub use clcbc0::SetShaderPerformanceSnapshotCounterValueUpper;

pub use clcbc0::EnableShaderPerformanceSnapshotCounter;

pub use clcbc0::DisableShaderPerformanceSnapshotCounter;

pub use clcbc0::SetShaderPerformanceCounterValueUpper;

pub use clcbc0::SetShaderPerformanceCounterValue;

pub use clcbc0::SetShaderPerformanceCounterEvent;

pub use clcbc0::SetShaderPerformanceCounterControlA;

pub use clcbc0::SetShaderPerformanceCounterControlB;

pub use clcbc0::SetShaderPerformanceCounterTrapControl;

pub use clcbc0::StartShaderPerformanceCounter;

pub use clcbc0::StopShaderPerformanceCounter;

pub use clcbc0::SetShaderPerformanceCounterSctlFilter;

pub use clcbc0::SetShaderPerformanceCounterCoreMioFilter;

pub use clcbc0::SetMmeShadowScratch;

pub use clcbc0::CallMmeMacro;

pub use clcbc0::CallMmeData;
