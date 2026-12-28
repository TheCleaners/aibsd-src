use crate::ArrayMthd;
use crate::Mthd;

use crate::classes::clc9c0::mthd as clc9c0;

// parsed class NVCBC0

pub use clc9c0::SetObject;

pub use clc9c0::NoOperation;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetNotifyA {
    pub address_upper: u32,
}

impl Mthd for SetNotifyA {
    const ADDR: u16 = 0x0104;
    const CLASS: u16 = 0xcbc0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.address_upper;
        assert!(field_u32 < (1 << 25));
        val |= field_u32;

        val
    }
}

pub use clc9c0::SetNotifyB;

pub use clc9c0::Notify;
pub use clc9c0::NotifyType;

pub use clc9c0::WaitForIdle;

pub use clc9c0::LoadMmeInstructionRamPointer;

pub use clc9c0::LoadMmeInstructionRam;

pub use clc9c0::LoadMmeStartAddressRamPointer;

pub use clc9c0::LoadMmeStartAddressRam;

pub use clc9c0::SetMmeShadowRamControl;
pub use clc9c0::SetMmeShadowRamControlMode;

pub use clc9c0::SetGlobalRenderEnableA;

pub use clc9c0::SetGlobalRenderEnableB;

pub use clc9c0::SetGlobalRenderEnableC;
pub use clc9c0::SetGlobalRenderEnableCMode;

pub use clc9c0::SendGoIdle;

pub use clc9c0::PmTrigger;

pub use clc9c0::PmTriggerWfi;

pub use clc9c0::FeAtomicSequenceBegin;

pub use clc9c0::FeAtomicSequenceEnd;

pub use clc9c0::SetInstrumentationMethodHeader;

pub use clc9c0::SetInstrumentationMethodData;

pub use clc9c0::SetReportSemaphorePayloadLower;

pub use clc9c0::SetReportSemaphorePayloadUpper;

pub use clc9c0::SetReportSemaphoreAddressLower;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetReportSemaphoreAddressUpper {
    pub upper: u32,
}

impl Mthd for SetReportSemaphoreAddressUpper {
    const ADDR: u16 = 0x0164;
    const CLASS: u16 = 0xcbc0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.upper;
        assert!(field_u32 < (1 << 25));
        val |= field_u32;

        val
    }
}

pub use clc9c0::ReportSemaphoreExecute;
pub use clc9c0::ReportSemaphoreExecuteOperation;
pub use clc9c0::ReportSemaphoreExecuteReductionFormat;
pub use clc9c0::ReportSemaphoreExecuteReductionOp;
pub use clc9c0::ReportSemaphoreExecuteStructureSize;
pub use clc9c0::ReportSemaphoreExecuteTrapType;

pub use clc9c0::LineLengthIn;

pub use clc9c0::LineCount;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct OffsetOutUpper {
    pub value: u32,
}

impl Mthd for OffsetOutUpper {
    const ADDR: u16 = 0x0188;
    const CLASS: u16 = 0xcbc0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.value;
        assert!(field_u32 < (1 << 25));
        val |= field_u32;

        val
    }
}

pub use clc9c0::OffsetOut;

pub use clc9c0::PitchOut;

pub use clc9c0::SetDstBlockSize;
pub use clc9c0::SetDstBlockSizeDepth;
pub use clc9c0::SetDstBlockSizeHeight;
pub use clc9c0::SetDstBlockSizeWidth;

pub use clc9c0::SetDstWidth;

pub use clc9c0::SetDstHeight;

pub use clc9c0::SetDstDepth;

pub use clc9c0::SetDstLayer;

pub use clc9c0::SetDstOriginBytesX;

pub use clc9c0::SetDstOriginSamplesY;

pub use clc9c0::LaunchDma;
pub use clc9c0::LaunchDmaCompletionType;
pub use clc9c0::LaunchDmaDstMemoryLayout;
pub use clc9c0::LaunchDmaInterruptType;
pub use clc9c0::LaunchDmaReductionFormat;
pub use clc9c0::LaunchDmaReductionOp;
pub use clc9c0::LaunchDmaSemaphoreStructSize;

pub use clc9c0::LoadInlineData;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetI2MSemaphoreA {
    pub offset_upper: u32,
}

impl Mthd for SetI2MSemaphoreA {
    const ADDR: u16 = 0x01dc;
    const CLASS: u16 = 0xcbc0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset_upper;
        assert!(field_u32 < (1 << 25));
        val |= field_u32;

        val
    }
}

pub use clc9c0::SetI2MSemaphoreB;

pub use clc9c0::SetI2MSemaphoreC;

pub use clc9c0::SetSmScgControl;

pub use clc9c0::SetMmeSwitchState;

pub use clc9c0::SetI2MSpareNoop00;

pub use clc9c0::SetI2MSpareNoop01;

pub use clc9c0::SetI2MSpareNoop02;

pub use clc9c0::SetI2MSpareNoop03;

pub use clc9c0::SetValidSpanOverflowAreaA;

pub use clc9c0::SetValidSpanOverflowAreaB;

pub use clc9c0::SetValidSpanOverflowAreaC;

pub use clc9c0::PerfmonTransfer;

pub use clc9c0::SetQmdVirtualizationBaseA;

pub use clc9c0::SetQmdVirtualizationBaseB;

pub use clc9c0::InvalidateShaderCaches;

pub use clc9c0::SetReservedSwMethod00;

pub use clc9c0::SetReservedSwMethod01;

pub use clc9c0::SetReservedSwMethod02;

pub use clc9c0::SetReservedSwMethod03;

pub use clc9c0::SetReservedSwMethod04;

pub use clc9c0::SetReservedSwMethod05;

pub use clc9c0::SetReservedSwMethod06;

pub use clc9c0::SetReservedSwMethod07;

pub use clc9c0::InvalidateTextureHeaderCacheNoWfi;
pub use clc9c0::InvalidateTextureHeaderCacheNoWfiLines;

pub use clc9c0::SetCwdRefCounter;

pub use clc9c0::SetReservedSwMethod08;

pub use clc9c0::SetReservedSwMethod09;

pub use clc9c0::SetReservedSwMethod10;

pub use clc9c0::SetReservedSwMethod11;

pub use clc9c0::SetReservedSwMethod12;

pub use clc9c0::SetReservedSwMethod13;

pub use clc9c0::SetReservedSwMethod14;

pub use clc9c0::SetReservedSwMethod15;

pub use clc9c0::SetComputeClassVersion;

pub use clc9c0::CheckComputeClassVersion;

pub use clc9c0::SetQmdVersion;

pub use clc9c0::InvalidateSkedCaches;

pub use clc9c0::SetQmdVirtualizationControl;

pub use clc9c0::SetShaderSharedMemoryWindowA;

pub use clc9c0::SetShaderSharedMemoryWindowB;

pub use clc9c0::SetCwdSlotCount;

pub use clc9c0::SendPcasA;

pub use clc9c0::SendPcasB;

pub use clc9c0::SendSignalingPcasB;

pub use clc9c0::SendSignalingPcas2B;
pub use clc9c0::SendSignalingPcas2BPcasAction;

pub use clc9c0::SetSkedCacheControl;

pub use clc9c0::SetShaderLocalMemoryNonThrottledA;

pub use clc9c0::SetShaderLocalMemoryNonThrottledB;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetShaderLocalMemoryNonThrottledC {
    pub max_sm_count: u32,
    pub max_plural_tpc_gpc_count: u32,
    pub max_singleton_tpc_gpc_count: u32,
}

impl Mthd for SetShaderLocalMemoryNonThrottledC {
    const ADDR: u16 = 0x02ec;
    const CLASS: u16 = 0xcbc0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.max_sm_count;
        assert!(field_u32 < (1 << 9));
        val |= field_u32;

        let field_u32 = self.max_plural_tpc_gpc_count;
        assert!(field_u32 < (1 << 8));
        val |= field_u32 << 16;

        let field_u32 = self.max_singleton_tpc_gpc_count;
        assert!(field_u32 < (1 << 8));
        val |= field_u32 << 24;

        val
    }
}

pub use clc9c0::SetSpaVersion;

#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum SetInlineQmdAddressAInlineSize {
    Inline256 = 0x00000000,
    Inline384 = 0x00000001,
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetInlineQmdAddressA {
    pub qmd_address_shifted8_upper: u32,
    pub inline_size: SetInlineQmdAddressAInlineSize,
}

impl Mthd for SetInlineQmdAddressA {
    const ADDR: u16 = 0x0318;
    const CLASS: u16 = 0xcbc0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.qmd_address_shifted8_upper;
        assert!(field_u32 < (1 << 9));
        val |= field_u32;

        let field_u32 = self.inline_size as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 30;

        val
    }
}

pub use clc9c0::SetInlineQmdAddressB;

pub use clc9c0::LoadInlineQmdData;

pub use clc9c0::SetFalcon00;

pub use clc9c0::SetFalcon01;

pub use clc9c0::SetFalcon02;

pub use clc9c0::SetFalcon03;

pub use clc9c0::SetFalcon04;

pub use clc9c0::SetFalcon05;

pub use clc9c0::SetFalcon06;

pub use clc9c0::SetFalcon07;

pub use clc9c0::SetFalcon08;

pub use clc9c0::SetFalcon09;

pub use clc9c0::SetFalcon10;

pub use clc9c0::SetFalcon11;

pub use clc9c0::SetFalcon12;

pub use clc9c0::SetFalcon13;

pub use clc9c0::SetFalcon14;

pub use clc9c0::SetFalcon15;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetMmeMemAddressA {
    pub upper: u32,
}

impl Mthd for SetMmeMemAddressA {
    const ADDR: u16 = 0x0550;
    const CLASS: u16 = 0xcbc0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.upper;
        assert!(field_u32 < (1 << 25));
        val |= field_u32;

        val
    }
}

pub use clc9c0::SetMmeMemAddressB;

pub use clc9c0::SetMmeDataRamAddress;

pub use clc9c0::MmeDmaRead;

pub use clc9c0::MmeDmaReadFifoed;

pub use clc9c0::MmeDmaWrite;

pub use clc9c0::MmeDmaReduction;
pub use clc9c0::MmeDmaReductionReductionFormat;
pub use clc9c0::MmeDmaReductionReductionOp;
pub use clc9c0::MmeDmaReductionReductionSize;

pub use clc9c0::MmeDmaSysmembar;

pub use clc9c0::MmeDmaSync;

pub use clc9c0::SetMmeDataFifoConfig;
pub use clc9c0::SetMmeDataFifoConfigFifoSize;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetShaderLocalMemoryA {
    pub address_upper: u32,
}

impl Mthd for SetShaderLocalMemoryA {
    const ADDR: u16 = 0x0790;
    const CLASS: u16 = 0xcbc0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.address_upper;
        assert!(field_u32 < (1 << 25));
        val |= field_u32;

        val
    }
}

pub use clc9c0::SetShaderLocalMemoryB;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetTextureHeaderVersion {
    pub major: u32,
}

impl Mthd for SetTextureHeaderVersion {
    const ADDR: u16 = 0x07ac;
    const CLASS: u16 = 0xcbc0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.major;
        assert!(field_u32 < (1 << 8));
        val |= field_u32;

        val
    }
}

pub use clc9c0::SetShaderLocalMemoryWindowA;

pub use clc9c0::SetShaderLocalMemoryWindowB;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetMonitoredFenceSignalAddressBaseA {
    pub lower: u32,
}

impl Mthd for SetMonitoredFenceSignalAddressBaseA {
    const ADDR: u16 = 0x07b8;
    const CLASS: u16 = 0xcbc0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.lower;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetMonitoredFenceSignalAddressBaseB {
    pub upper: u32,
}

impl Mthd for SetMonitoredFenceSignalAddressBaseB {
    const ADDR: u16 = 0x07bc;
    const CLASS: u16 = 0xcbc0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.upper;
        assert!(field_u32 < (1 << 25));
        val |= field_u32;

        val
    }
}

pub use clc9c0::ThrottleSm;

pub use clc9c0::SetShaderCacheControl;

pub use clc9c0::SetScgComputeSchedulingParameters;

pub use clc9c0::SetSmTimeoutInterval;

pub use clc9c0::MmeDmaWriteMethodBarrier;

pub use clc9c0::InvalidateTextureDataCacheNoWfi;
pub use clc9c0::InvalidateTextureDataCacheNoWfiLines;

pub use clc9c0::ActivatePerfSettingsForComputeContext;

pub use clc9c0::InvalidateSamplerCache;
pub use clc9c0::InvalidateSamplerCacheLines;

pub use clc9c0::InvalidateTextureHeaderCache;
pub use clc9c0::InvalidateTextureHeaderCacheLines;

pub use clc9c0::InvalidateTextureDataCache;
pub use clc9c0::InvalidateTextureDataCacheLines;

pub use clc9c0::InvalidateSamplerCacheNoWfi;
pub use clc9c0::InvalidateSamplerCacheNoWfiLines;

pub use clc9c0::SetShaderExceptions;

pub use clc9c0::SetRenderEnableA;

pub use clc9c0::SetRenderEnableB;

pub use clc9c0::SetRenderEnableC;
pub use clc9c0::SetRenderEnableCMode;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetTexSamplerPoolA {
    pub offset_upper: u32,
}

impl Mthd for SetTexSamplerPoolA {
    const ADDR: u16 = 0x155c;
    const CLASS: u16 = 0xcbc0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset_upper;
        assert!(field_u32 < (1 << 25));
        val |= field_u32;

        val
    }
}

pub use clc9c0::SetTexSamplerPoolB;

pub use clc9c0::SetTexSamplerPoolC;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetTexHeaderPoolA {
    pub offset_upper: u32,
}

impl Mthd for SetTexHeaderPoolA {
    const ADDR: u16 = 0x1574;
    const CLASS: u16 = 0xcbc0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset_upper;
        assert!(field_u32 < (1 << 25));
        val |= field_u32;

        val
    }
}

pub use clc9c0::SetTexHeaderPoolB;

pub use clc9c0::SetTexHeaderPoolC;

pub use clc9c0::InvalidateShaderCachesNoWfi;

pub use clc9c0::SetRenderEnableOverride;
pub use clc9c0::SetRenderEnableOverrideMode;

pub use clc9c0::PipeNop;

pub use clc9c0::SetSpare00;

pub use clc9c0::SetSpare01;

pub use clc9c0::SetSpare02;

pub use clc9c0::SetSpare03;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetReportSemaphoreA {
    pub offset_upper: u32,
}

impl Mthd for SetReportSemaphoreA {
    const ADDR: u16 = 0x1b00;
    const CLASS: u16 = 0xcbc0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset_upper;
        assert!(field_u32 < (1 << 25));
        val |= field_u32;

        val
    }
}

pub use clc9c0::SetReportSemaphoreB;

pub use clc9c0::SetReportSemaphoreC;

pub use clc9c0::SetReportSemaphoreD;
pub use clc9c0::SetReportSemaphoreDOperation;
pub use clc9c0::SetReportSemaphoreDReductionFormat;
pub use clc9c0::SetReportSemaphoreDReductionOp;
pub use clc9c0::SetReportSemaphoreDStructureSize;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetTrapHandlerA {
    pub address_upper: u32,
}

impl Mthd for SetTrapHandlerA {
    const ADDR: u16 = 0x25f8;
    const CLASS: u16 = 0xcbc0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.address_upper;
        assert!(field_u32 < (1 << 25));
        val |= field_u32;

        val
    }
}

pub use clc9c0::SetTrapHandlerB;

pub use clc9c0::SetBindlessTexture;

pub use clc9c0::SetShaderPerformanceSnapshotCounterValue;

pub use clc9c0::SetShaderPerformanceSnapshotCounterValueUpper;

pub use clc9c0::EnableShaderPerformanceSnapshotCounter;

pub use clc9c0::DisableShaderPerformanceSnapshotCounter;

pub use clc9c0::SetShaderPerformanceCounterValueUpper;

pub use clc9c0::SetShaderPerformanceCounterValue;

pub use clc9c0::SetShaderPerformanceCounterEvent;

pub use clc9c0::SetShaderPerformanceCounterControlA;

pub use clc9c0::SetShaderPerformanceCounterControlB;

pub use clc9c0::SetShaderPerformanceCounterTrapControl;

pub use clc9c0::StartShaderPerformanceCounter;

pub use clc9c0::StopShaderPerformanceCounter;

pub use clc9c0::SetShaderPerformanceCounterSctlFilter;

pub use clc9c0::SetShaderPerformanceCounterCoreMioFilter;

pub use clc9c0::SetMmeShadowScratch;

pub use clc9c0::CallMmeMacro;

pub use clc9c0::CallMmeData;
