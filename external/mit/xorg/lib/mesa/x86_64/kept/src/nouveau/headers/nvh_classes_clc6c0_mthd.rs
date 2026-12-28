use crate::ArrayMthd;
use crate::Mthd;

use crate::classes::clc5c0::mthd as clc5c0;

// parsed class NVC6C0

pub use clc5c0::SetObject;

pub use clc5c0::NoOperation;

pub use clc5c0::SetNotifyA;

pub use clc5c0::SetNotifyB;

pub use clc5c0::Notify;
pub use clc5c0::NotifyType;

pub use clc5c0::WaitForIdle;

pub use clc5c0::SetGlobalRenderEnableA;

pub use clc5c0::SetGlobalRenderEnableB;

pub use clc5c0::SetGlobalRenderEnableC;
pub use clc5c0::SetGlobalRenderEnableCMode;

pub use clc5c0::SendGoIdle;

pub use clc5c0::PmTrigger;

pub use clc5c0::PmTriggerWfi;

pub use clc5c0::FeAtomicSequenceBegin;

pub use clc5c0::FeAtomicSequenceEnd;

pub use clc5c0::SetInstrumentationMethodHeader;

pub use clc5c0::SetInstrumentationMethodData;

pub use clc5c0::LineLengthIn;

pub use clc5c0::LineCount;

pub use clc5c0::OffsetOutUpper;

pub use clc5c0::OffsetOut;

pub use clc5c0::PitchOut;

pub use clc5c0::SetDstBlockSize;
pub use clc5c0::SetDstBlockSizeDepth;
pub use clc5c0::SetDstBlockSizeHeight;
pub use clc5c0::SetDstBlockSizeWidth;

pub use clc5c0::SetDstWidth;

pub use clc5c0::SetDstHeight;

pub use clc5c0::SetDstDepth;

pub use clc5c0::SetDstLayer;

pub use clc5c0::SetDstOriginBytesX;

pub use clc5c0::SetDstOriginSamplesY;

pub use clc5c0::LaunchDma;
pub use clc5c0::LaunchDmaCompletionType;
pub use clc5c0::LaunchDmaDstMemoryLayout;
pub use clc5c0::LaunchDmaInterruptType;
pub use clc5c0::LaunchDmaReductionFormat;
pub use clc5c0::LaunchDmaReductionOp;
pub use clc5c0::LaunchDmaSemaphoreStructSize;

pub use clc5c0::LoadInlineData;

pub use clc5c0::SetI2MSemaphoreA;

pub use clc5c0::SetI2MSemaphoreB;

pub use clc5c0::SetI2MSemaphoreC;

pub use clc5c0::SetSmScgControl;

pub use clc5c0::SetI2MSpareNoop00;

pub use clc5c0::SetI2MSpareNoop01;

pub use clc5c0::SetI2MSpareNoop02;

pub use clc5c0::SetI2MSpareNoop03;

pub use clc5c0::SetValidSpanOverflowAreaA;

pub use clc5c0::SetValidSpanOverflowAreaB;

pub use clc5c0::SetValidSpanOverflowAreaC;

pub use clc5c0::PerfmonTransfer;

pub use clc5c0::SetQmdVirtualizationBaseA;

pub use clc5c0::SetQmdVirtualizationBaseB;

pub use clc5c0::InvalidateShaderCaches;

pub use clc5c0::SetReservedSwMethod00;

pub use clc5c0::SetReservedSwMethod01;

pub use clc5c0::SetReservedSwMethod02;

pub use clc5c0::SetReservedSwMethod03;

pub use clc5c0::SetReservedSwMethod04;

pub use clc5c0::SetReservedSwMethod05;

pub use clc5c0::SetReservedSwMethod06;

pub use clc5c0::SetReservedSwMethod07;

pub use clc5c0::InvalidateTextureHeaderCacheNoWfi;
pub use clc5c0::InvalidateTextureHeaderCacheNoWfiLines;

pub use clc5c0::SetCwdRefCounter;

pub use clc5c0::SetReservedSwMethod08;

pub use clc5c0::SetReservedSwMethod09;

pub use clc5c0::SetReservedSwMethod10;

pub use clc5c0::SetReservedSwMethod11;

pub use clc5c0::SetReservedSwMethod12;

pub use clc5c0::SetReservedSwMethod13;

pub use clc5c0::SetReservedSwMethod14;

pub use clc5c0::SetReservedSwMethod15;

pub use clc5c0::SetScgControl;

pub use clc5c0::SetComputeClassVersion;

pub use clc5c0::CheckComputeClassVersion;

pub use clc5c0::SetQmdVersion;

pub use clc5c0::CheckQmdVersion;

pub use clc5c0::InvalidateSkedCaches;

pub use clc5c0::SetQmdVirtualizationControl;

pub use clc5c0::SetShaderSharedMemoryWindowA;

pub use clc5c0::SetShaderSharedMemoryWindowB;

pub use clc5c0::ScgHysteresisControl;

pub use clc5c0::SetCwdSlotCount;

pub use clc5c0::SendPcasA;

pub use clc5c0::SendPcasB;

pub use clc5c0::SendSignalingPcasB;

#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum SendSignalingPcas2BPcasAction {
    Nop = 0x00000000,
    Invalidate = 0x00000001,
    Schedule = 0x00000002,
    InvalidateCopySchedule = 0x00000003,
    IncrementPut = 0x00000006,
    DecrementDependence = 0x00000007,
    Prefetch = 0x00000008,
    PrefetchSchedule = 0x00000009,
    InvalidatePrefetchCopySchedule = 0x0000000a,
    InvalidatePrefetchCopyForceRequireScheduling = 0x0000000b,
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SendSignalingPcas2B {
    pub pcas_action: SendSignalingPcas2BPcasAction,
}

impl Mthd for SendSignalingPcas2B {
    const ADDR: u16 = 0x02c0;
    const CLASS: u16 = 0xc6c0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.pcas_action as u32;
        assert!(field_u32 < (1 << 4));
        val |= field_u32;

        val
    }
}

pub use clc5c0::SetSkedCacheControl;

pub use clc5c0::SetShaderLocalMemoryNonThrottledA;

pub use clc5c0::SetShaderLocalMemoryNonThrottledB;

pub use clc5c0::SetShaderLocalMemoryNonThrottledC;

pub use clc5c0::SetSpaVersion;

pub use clc5c0::SetInlineQmdAddressA;

pub use clc5c0::SetInlineQmdAddressB;

pub use clc5c0::LoadInlineQmdData;

pub use clc5c0::SetFalcon00;

pub use clc5c0::SetFalcon01;

pub use clc5c0::SetFalcon02;

pub use clc5c0::SetFalcon03;

pub use clc5c0::SetFalcon04;

pub use clc5c0::SetFalcon05;

pub use clc5c0::SetFalcon06;

pub use clc5c0::SetFalcon07;

pub use clc5c0::SetFalcon08;

pub use clc5c0::SetFalcon09;

pub use clc5c0::SetFalcon10;

pub use clc5c0::SetFalcon11;

pub use clc5c0::SetFalcon12;

pub use clc5c0::SetFalcon13;

pub use clc5c0::SetFalcon14;

pub use clc5c0::SetFalcon15;

pub use clc5c0::SetShaderLocalMemoryA;

pub use clc5c0::SetShaderLocalMemoryB;

pub use clc5c0::SetShaderLocalMemoryWindowA;

pub use clc5c0::SetShaderLocalMemoryWindowB;

pub use clc5c0::SetShaderCacheControl;

pub use clc5c0::SetScgComputeSchedulingParameters;

pub use clc5c0::SetSmTimeoutInterval;

pub use clc5c0::InvalidateTextureDataCacheNoWfi;
pub use clc5c0::InvalidateTextureDataCacheNoWfiLines;

pub use clc5c0::ActivatePerfSettingsForComputeContext;

pub use clc5c0::InvalidateSamplerCache;
pub use clc5c0::InvalidateSamplerCacheLines;

pub use clc5c0::InvalidateTextureHeaderCache;
pub use clc5c0::InvalidateTextureHeaderCacheLines;

pub use clc5c0::InvalidateTextureDataCache;
pub use clc5c0::InvalidateTextureDataCacheLines;

pub use clc5c0::InvalidateSamplerCacheNoWfi;
pub use clc5c0::InvalidateSamplerCacheNoWfiLines;

pub use clc5c0::SetShaderExceptions;

pub use clc5c0::SetRenderEnableA;

pub use clc5c0::SetRenderEnableB;

pub use clc5c0::SetRenderEnableC;
pub use clc5c0::SetRenderEnableCMode;

pub use clc5c0::SetTexSamplerPoolA;

pub use clc5c0::SetTexSamplerPoolB;

pub use clc5c0::SetTexSamplerPoolC;

pub use clc5c0::SetTexHeaderPoolA;

pub use clc5c0::SetTexHeaderPoolB;

pub use clc5c0::SetTexHeaderPoolC;

pub use clc5c0::InvalidateShaderCachesNoWfi;

pub use clc5c0::SetRenderEnableOverride;
pub use clc5c0::SetRenderEnableOverrideMode;

pub use clc5c0::PipeNop;

pub use clc5c0::SetSpare00;

pub use clc5c0::SetSpare01;

pub use clc5c0::SetSpare02;

pub use clc5c0::SetSpare03;

pub use clc5c0::SetReportSemaphoreA;

pub use clc5c0::SetReportSemaphoreB;

pub use clc5c0::SetReportSemaphoreC;

pub use clc5c0::SetReportSemaphoreD;
pub use clc5c0::SetReportSemaphoreDOperation;
pub use clc5c0::SetReportSemaphoreDReductionFormat;
pub use clc5c0::SetReportSemaphoreDReductionOp;
pub use clc5c0::SetReportSemaphoreDStructureSize;

pub use clc5c0::SetTrapHandlerA;

pub use clc5c0::SetTrapHandlerB;

pub use clc5c0::SetBindlessTexture;

pub use clc5c0::SetShaderPerformanceSnapshotCounterValue;

pub use clc5c0::SetShaderPerformanceSnapshotCounterValueUpper;

pub use clc5c0::EnableShaderPerformanceSnapshotCounter;

pub use clc5c0::DisableShaderPerformanceSnapshotCounter;

pub use clc5c0::SetShaderPerformanceCounterValueUpper;

pub use clc5c0::SetShaderPerformanceCounterValue;

pub use clc5c0::SetShaderPerformanceCounterEvent;

pub use clc5c0::SetShaderPerformanceCounterControlA;

pub use clc5c0::SetShaderPerformanceCounterControlB;

pub use clc5c0::SetShaderPerformanceCounterTrapControl;

pub use clc5c0::StartShaderPerformanceCounter;

pub use clc5c0::StopShaderPerformanceCounter;

pub use clc5c0::SetShaderPerformanceCounterSctlFilter;

pub use clc5c0::SetShaderPerformanceCounterCoreMioFilter;

pub use clc5c0::SetMmeShadowScratch;
