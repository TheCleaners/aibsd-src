use crate::ArrayMthd;
use crate::Mthd;

use crate::classes::clc7c0::mthd as clc7c0;

// parsed class NVC9C0

pub use clc7c0::SetObject;

pub use clc7c0::NoOperation;

pub use clc7c0::SetNotifyA;

pub use clc7c0::SetNotifyB;

pub use clc7c0::Notify;
pub use clc7c0::NotifyType;

pub use clc7c0::WaitForIdle;

pub use clc7c0::LoadMmeInstructionRamPointer;

pub use clc7c0::LoadMmeInstructionRam;

pub use clc7c0::LoadMmeStartAddressRamPointer;

pub use clc7c0::LoadMmeStartAddressRam;

pub use clc7c0::SetMmeShadowRamControl;
pub use clc7c0::SetMmeShadowRamControlMode;

pub use clc7c0::SetGlobalRenderEnableA;

pub use clc7c0::SetGlobalRenderEnableB;

pub use clc7c0::SetGlobalRenderEnableC;
pub use clc7c0::SetGlobalRenderEnableCMode;

pub use clc7c0::SendGoIdle;

pub use clc7c0::PmTrigger;

pub use clc7c0::PmTriggerWfi;

pub use clc7c0::FeAtomicSequenceBegin;

pub use clc7c0::FeAtomicSequenceEnd;

pub use clc7c0::SetInstrumentationMethodHeader;

pub use clc7c0::SetInstrumentationMethodData;

pub use clc7c0::SetReportSemaphorePayloadLower;

pub use clc7c0::SetReportSemaphorePayloadUpper;

pub use clc7c0::SetReportSemaphoreAddressLower;

pub use clc7c0::SetReportSemaphoreAddressUpper;

pub use clc7c0::ReportSemaphoreExecute;
pub use clc7c0::ReportSemaphoreExecuteOperation;
pub use clc7c0::ReportSemaphoreExecuteReductionFormat;
pub use clc7c0::ReportSemaphoreExecuteReductionOp;
pub use clc7c0::ReportSemaphoreExecuteStructureSize;
pub use clc7c0::ReportSemaphoreExecuteTrapType;

pub use clc7c0::LineLengthIn;

pub use clc7c0::LineCount;

pub use clc7c0::OffsetOutUpper;

pub use clc7c0::OffsetOut;

pub use clc7c0::PitchOut;

pub use clc7c0::SetDstBlockSize;
pub use clc7c0::SetDstBlockSizeDepth;
pub use clc7c0::SetDstBlockSizeHeight;
pub use clc7c0::SetDstBlockSizeWidth;

pub use clc7c0::SetDstWidth;

pub use clc7c0::SetDstHeight;

pub use clc7c0::SetDstDepth;

pub use clc7c0::SetDstLayer;

pub use clc7c0::SetDstOriginBytesX;

pub use clc7c0::SetDstOriginSamplesY;

pub use clc7c0::LaunchDma;
pub use clc7c0::LaunchDmaCompletionType;
pub use clc7c0::LaunchDmaDstMemoryLayout;
pub use clc7c0::LaunchDmaInterruptType;
pub use clc7c0::LaunchDmaReductionFormat;
pub use clc7c0::LaunchDmaReductionOp;
pub use clc7c0::LaunchDmaSemaphoreStructSize;

pub use clc7c0::LoadInlineData;

pub use clc7c0::SetI2MSemaphoreA;

pub use clc7c0::SetI2MSemaphoreB;

pub use clc7c0::SetI2MSemaphoreC;

pub use clc7c0::SetSmScgControl;

pub use clc7c0::SetMmeSwitchState;

pub use clc7c0::SetI2MSpareNoop00;

pub use clc7c0::SetI2MSpareNoop01;

pub use clc7c0::SetI2MSpareNoop02;

pub use clc7c0::SetI2MSpareNoop03;

pub use clc7c0::SetValidSpanOverflowAreaA;

pub use clc7c0::SetValidSpanOverflowAreaB;

pub use clc7c0::SetValidSpanOverflowAreaC;

pub use clc7c0::PerfmonTransfer;

pub use clc7c0::SetQmdVirtualizationBaseA;

pub use clc7c0::SetQmdVirtualizationBaseB;

pub use clc7c0::InvalidateShaderCaches;

pub use clc7c0::SetReservedSwMethod00;

pub use clc7c0::SetReservedSwMethod01;

pub use clc7c0::SetReservedSwMethod02;

pub use clc7c0::SetReservedSwMethod03;

pub use clc7c0::SetReservedSwMethod04;

pub use clc7c0::SetReservedSwMethod05;

pub use clc7c0::SetReservedSwMethod06;

pub use clc7c0::SetReservedSwMethod07;

pub use clc7c0::InvalidateTextureHeaderCacheNoWfi;
pub use clc7c0::InvalidateTextureHeaderCacheNoWfiLines;

pub use clc7c0::SetCwdRefCounter;

pub use clc7c0::SetReservedSwMethod08;

pub use clc7c0::SetReservedSwMethod09;

pub use clc7c0::SetReservedSwMethod10;

pub use clc7c0::SetReservedSwMethod11;

pub use clc7c0::SetReservedSwMethod12;

pub use clc7c0::SetReservedSwMethod13;

pub use clc7c0::SetReservedSwMethod14;

pub use clc7c0::SetReservedSwMethod15;

pub use clc7c0::SetScgControl;

pub use clc7c0::SetComputeClassVersion;

pub use clc7c0::CheckComputeClassVersion;

pub use clc7c0::SetQmdVersion;

pub use clc7c0::CheckQmdVersion;

pub use clc7c0::InvalidateSkedCaches;

pub use clc7c0::SetQmdVirtualizationControl;

pub use clc7c0::SetShaderSharedMemoryWindowA;

pub use clc7c0::SetShaderSharedMemoryWindowB;

pub use clc7c0::ScgHysteresisControl;

pub use clc7c0::SetCwdSlotCount;

pub use clc7c0::SendPcasA;

pub use clc7c0::SendPcasB;

pub use clc7c0::SendSignalingPcasB;

pub use clc7c0::SendSignalingPcas2B;
pub use clc7c0::SendSignalingPcas2BPcasAction;

pub use clc7c0::SetSkedCacheControl;

pub use clc7c0::SetShaderLocalMemoryNonThrottledA;

pub use clc7c0::SetShaderLocalMemoryNonThrottledB;

pub use clc7c0::SetShaderLocalMemoryNonThrottledC;

pub use clc7c0::SetSpaVersion;

pub use clc7c0::SetInlineQmdAddressA;

pub use clc7c0::SetInlineQmdAddressB;

pub use clc7c0::LoadInlineQmdData;

pub use clc7c0::SetFalcon00;

pub use clc7c0::SetFalcon01;

pub use clc7c0::SetFalcon02;

pub use clc7c0::SetFalcon03;

pub use clc7c0::SetFalcon04;

pub use clc7c0::SetFalcon05;

pub use clc7c0::SetFalcon06;

pub use clc7c0::SetFalcon07;

pub use clc7c0::SetFalcon08;

pub use clc7c0::SetFalcon09;

pub use clc7c0::SetFalcon10;

pub use clc7c0::SetFalcon11;

pub use clc7c0::SetFalcon12;

pub use clc7c0::SetFalcon13;

pub use clc7c0::SetFalcon14;

pub use clc7c0::SetFalcon15;

pub use clc7c0::SetMmeMemAddressA;

pub use clc7c0::SetMmeMemAddressB;

pub use clc7c0::SetMmeDataRamAddress;

pub use clc7c0::MmeDmaRead;

pub use clc7c0::MmeDmaReadFifoed;

pub use clc7c0::MmeDmaWrite;

pub use clc7c0::MmeDmaReduction;
pub use clc7c0::MmeDmaReductionReductionFormat;
pub use clc7c0::MmeDmaReductionReductionOp;
pub use clc7c0::MmeDmaReductionReductionSize;

pub use clc7c0::MmeDmaSysmembar;

pub use clc7c0::MmeDmaSync;

pub use clc7c0::SetMmeDataFifoConfig;
pub use clc7c0::SetMmeDataFifoConfigFifoSize;

pub use clc7c0::SetShaderLocalMemoryA;

pub use clc7c0::SetShaderLocalMemoryB;

pub use clc7c0::SetShaderLocalMemoryWindowA;

pub use clc7c0::SetShaderLocalMemoryWindowB;

pub use clc7c0::ThrottleSm;

pub use clc7c0::SetShaderCacheControl;

pub use clc7c0::SetScgComputeSchedulingParameters;

pub use clc7c0::SetSmTimeoutInterval;

pub use clc7c0::MmeDmaWriteMethodBarrier;

pub use clc7c0::InvalidateTextureDataCacheNoWfi;
pub use clc7c0::InvalidateTextureDataCacheNoWfiLines;

pub use clc7c0::ActivatePerfSettingsForComputeContext;

pub use clc7c0::InvalidateSamplerCache;
pub use clc7c0::InvalidateSamplerCacheLines;

pub use clc7c0::InvalidateTextureHeaderCache;
pub use clc7c0::InvalidateTextureHeaderCacheLines;

pub use clc7c0::InvalidateTextureDataCache;
pub use clc7c0::InvalidateTextureDataCacheLines;

pub use clc7c0::InvalidateSamplerCacheNoWfi;
pub use clc7c0::InvalidateSamplerCacheNoWfiLines;

pub use clc7c0::SetShaderExceptions;

pub use clc7c0::SetRenderEnableA;

pub use clc7c0::SetRenderEnableB;

pub use clc7c0::SetRenderEnableC;
pub use clc7c0::SetRenderEnableCMode;

pub use clc7c0::SetTexSamplerPoolA;

pub use clc7c0::SetTexSamplerPoolB;

pub use clc7c0::SetTexSamplerPoolC;

pub use clc7c0::SetTexHeaderPoolA;

pub use clc7c0::SetTexHeaderPoolB;

pub use clc7c0::SetTexHeaderPoolC;

pub use clc7c0::InvalidateShaderCachesNoWfi;

pub use clc7c0::SetRenderEnableOverride;
pub use clc7c0::SetRenderEnableOverrideMode;

pub use clc7c0::PipeNop;

pub use clc7c0::SetSpare00;

pub use clc7c0::SetSpare01;

pub use clc7c0::SetSpare02;

pub use clc7c0::SetSpare03;

pub use clc7c0::SetReportSemaphoreA;

pub use clc7c0::SetReportSemaphoreB;

pub use clc7c0::SetReportSemaphoreC;

pub use clc7c0::SetReportSemaphoreD;
pub use clc7c0::SetReportSemaphoreDOperation;
pub use clc7c0::SetReportSemaphoreDReductionFormat;
pub use clc7c0::SetReportSemaphoreDReductionOp;
pub use clc7c0::SetReportSemaphoreDStructureSize;

pub use clc7c0::SetTrapHandlerA;

pub use clc7c0::SetTrapHandlerB;

pub use clc7c0::SetBindlessTexture;

pub use clc7c0::SetShaderPerformanceSnapshotCounterValue;

pub use clc7c0::SetShaderPerformanceSnapshotCounterValueUpper;

pub use clc7c0::EnableShaderPerformanceSnapshotCounter;

pub use clc7c0::DisableShaderPerformanceSnapshotCounter;

pub use clc7c0::SetShaderPerformanceCounterValueUpper;

pub use clc7c0::SetShaderPerformanceCounterValue;

pub use clc7c0::SetShaderPerformanceCounterEvent;

pub use clc7c0::SetShaderPerformanceCounterControlA;

pub use clc7c0::SetShaderPerformanceCounterControlB;

pub use clc7c0::SetShaderPerformanceCounterTrapControl;

pub use clc7c0::StartShaderPerformanceCounter;

pub use clc7c0::StopShaderPerformanceCounter;

pub use clc7c0::SetShaderPerformanceCounterSctlFilter;

pub use clc7c0::SetShaderPerformanceCounterCoreMioFilter;

pub use clc7c0::SetMmeShadowScratch;

pub use clc7c0::CallMmeMacro;

pub use clc7c0::CallMmeData;
