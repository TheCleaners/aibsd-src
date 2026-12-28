use crate::ArrayMthd;
use crate::Mthd;

use crate::classes::clc997::mthd as clc997;

// parsed class NVCB97

pub use clc997::SetObject;

pub use clc997::NoOperation;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetNotifyA {
    pub address_upper: u32,
}

impl Mthd for SetNotifyA {
    const ADDR: u16 = 0x0104;
    const CLASS: u16 = 0xcb97;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.address_upper;
        assert!(field_u32 < (1 << 25));
        val |= field_u32;

        val
    }
}

pub use clc997::SetNotifyB;

pub use clc997::Notify;
pub use clc997::NotifyType;

pub use clc997::WaitForIdle;

pub use clc997::LoadMmeInstructionRamPointer;

pub use clc997::LoadMmeInstructionRam;

pub use clc997::LoadMmeStartAddressRamPointer;

pub use clc997::LoadMmeStartAddressRam;

pub use clc997::SetMmeShadowRamControl;
pub use clc997::SetMmeShadowRamControlMode;

pub use clc997::PeerSemaphoreReleaseOffsetUpper;

pub use clc997::PeerSemaphoreReleaseOffset;

pub use clc997::SetGlobalRenderEnableA;

pub use clc997::SetGlobalRenderEnableB;

pub use clc997::SetGlobalRenderEnableC;
pub use clc997::SetGlobalRenderEnableCMode;

pub use clc997::SendGoIdle;

pub use clc997::PmTrigger;

pub use clc997::PmTriggerWfi;

pub use clc997::FeAtomicSequenceBegin;

pub use clc997::FeAtomicSequenceEnd;

pub use clc997::SetInstrumentationMethodHeader;

pub use clc997::SetInstrumentationMethodData;

pub use clc997::SetReportSemaphorePayloadLower;

pub use clc997::SetReportSemaphorePayloadUpper;

pub use clc997::SetReportSemaphoreAddressLower;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetReportSemaphoreAddressUpper {
    pub upper: u32,
}

impl Mthd for SetReportSemaphoreAddressUpper {
    const ADDR: u16 = 0x0164;
    const CLASS: u16 = 0xcb97;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.upper;
        assert!(field_u32 < (1 << 25));
        val |= field_u32;

        val
    }
}

pub use clc997::ReportSemaphoreExecute;
pub use clc997::ReportSemaphoreExecuteOperation;
pub use clc997::ReportSemaphoreExecutePipelineLocation;
pub use clc997::ReportSemaphoreExecuteReductionFormat;
pub use clc997::ReportSemaphoreExecuteReductionOp;
pub use clc997::ReportSemaphoreExecuteReport;
pub use clc997::ReportSemaphoreExecuteStructureSize;
pub use clc997::ReportSemaphoreExecuteTrapType;

pub use clc997::LineLengthIn;

pub use clc997::LineCount;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct OffsetOutUpper {
    pub value: u32,
}

impl Mthd for OffsetOutUpper {
    const ADDR: u16 = 0x0188;
    const CLASS: u16 = 0xcb97;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.value;
        assert!(field_u32 < (1 << 25));
        val |= field_u32;

        val
    }
}

pub use clc997::OffsetOut;

pub use clc997::PitchOut;

pub use clc997::SetDstBlockSize;
pub use clc997::SetDstBlockSizeDepth;
pub use clc997::SetDstBlockSizeHeight;
pub use clc997::SetDstBlockSizeWidth;

pub use clc997::SetDstWidth;

pub use clc997::SetDstHeight;

pub use clc997::SetDstDepth;

pub use clc997::SetDstLayer;

pub use clc997::SetDstOriginBytesX;

pub use clc997::SetDstOriginSamplesY;

pub use clc997::LaunchDma;
pub use clc997::LaunchDmaCompletionType;
pub use clc997::LaunchDmaDstMemoryLayout;
pub use clc997::LaunchDmaInterruptType;
pub use clc997::LaunchDmaReductionFormat;
pub use clc997::LaunchDmaReductionOp;
pub use clc997::LaunchDmaSemaphoreStructSize;

pub use clc997::LoadInlineData;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetI2MSemaphoreA {
    pub offset_upper: u32,
}

impl Mthd for SetI2MSemaphoreA {
    const ADDR: u16 = 0x01dc;
    const CLASS: u16 = 0xcb97;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset_upper;
        assert!(field_u32 < (1 << 25));
        val |= field_u32;

        val
    }
}

pub use clc997::SetI2MSemaphoreB;

pub use clc997::SetI2MSemaphoreC;

pub use clc997::SetMmeSwitchState;

pub use clc997::SetI2MSpareNoop00;

pub use clc997::SetI2MSpareNoop01;

pub use clc997::SetI2MSpareNoop02;

pub use clc997::SetI2MSpareNoop03;

pub use clc997::RunDsNow;

pub use clc997::SetOpportunisticEarlyZHysteresis;
pub use clc997::SetOpportunisticEarlyZHysteresisAccumulatedPrimAreaThreshold;

pub use clc997::SetGsMode;
pub use clc997::SetGsModeType;

pub use clc997::SetAliasedLineWidthEnable;

pub use clc997::SetApiMandatedEarlyZ;

pub use clc997::SetGsDmFifo;

pub use clc997::SetL2CacheControlForRopPrefetchReadRequests;
pub use clc997::SetL2CacheControlForRopPrefetchReadRequestsPolicy;

pub use clc997::InvalidateShaderCaches;

pub use clc997::SetInstanceCount;

pub use clc997::SetPositionWScaledOffsetEnable;

pub use clc997::SetMultiView;

pub use clc997::SetGoIdleTimeout;

pub use clc997::SetConservativeRasterControl;
pub use clc997::SetConservativeRasterControlExtraPrimBloat;
pub use clc997::SetConservativeRasterControlLineAndPointSnapMode;
pub use clc997::SetConservativeRasterControlTriangleSnapMode;
pub use clc997::SetConservativeRasterControlUncertaintyRegionSize;

pub use clc997::SetMmeVersion;

pub use clc997::SetIndexBufferSizeA;

pub use clc997::SetIndexBufferSizeB;

pub use clc997::SetRootTableVisibility;

pub use clc997::SetDrawControlA;
pub use clc997::SetDrawControlAInstanceId;
pub use clc997::SetDrawControlAPrimitiveId;
pub use clc997::SetDrawControlASplitMode;
pub use clc997::SetDrawControlATopology;

pub use clc997::SetDrawControlB;

pub use clc997::DrawIndexBufferBeginEndA;

pub use clc997::DrawIndexBufferBeginEndB;

pub use clc997::DrawVertexArrayBeginEndA;

pub use clc997::DrawVertexArrayBeginEndB;

pub use clc997::InvalidateRasterCacheNoWfi;

pub use clc997::SetVariablePixelRateSampleOrder;

pub use clc997::SetColorRenderToZetaSurface;

pub use clc997::SetZcullVisiblePrimOptimization;

pub use clc997::IncrementSyncPoint;
pub use clc997::IncrementSyncPointCondition;

pub use clc997::SetVariablePixelRateShadingTableSelect;
pub use clc997::SetVariablePixelRateShadingTableSelectSource;

pub use clc997::SetRootTablePrefetch;

pub use clc997::FlushAndInvalidateRopMiniCache;

pub use clc997::SetSurfaceClipIdBlockSize;
pub use clc997::SetSurfaceClipIdBlockSizeDepth;
pub use clc997::SetSurfaceClipIdBlockSizeHeight;
pub use clc997::SetSurfaceClipIdBlockSizeWidth;

pub use clc997::SetAlphaCircularBufferSize;

pub use clc997::DecompressSurface;

pub use clc997::SetZcullRopBypass;

pub use clc997::SetZcullSubregion;

pub use clc997::SetRasterBoundingBox;
pub use clc997::SetRasterBoundingBoxMode;

pub use clc997::PeerSemaphoreRelease;

pub use clc997::SetIteratedBlendOptimization;
pub use clc997::SetIteratedBlendOptimizationNoop;

pub use clc997::SetZcullSubregionAllocation;
pub use clc997::SetZcullSubregionAllocationFormat;

pub use clc997::AssignZcullSubregions;
pub use clc997::AssignZcullSubregionsAlgorithm;

pub use clc997::SetPsOutputSampleMaskUsage;
pub use clc997::SetPsOutputSampleMaskUsageQualifyByAntiAliasEnable;

pub use clc997::DrawZeroIndex;

pub use clc997::SetL1Configuration;
pub use clc997::SetL1ConfigurationDirectlyAddressableMemory;

pub use clc997::SetRenderEnableControl;

pub use clc997::SetSpaVersion;

pub use clc997::SetTimesliceBatchLimit;

pub use clc997::SetSnapGridLine;
pub use clc997::SetSnapGridLineLocationsPerPixel;
pub use clc997::SetSnapGridLineRoundingMode;

pub use clc997::SetSnapGridNonLine;
pub use clc997::SetSnapGridNonLineLocationsPerPixel;
pub use clc997::SetSnapGridNonLineRoundingMode;

pub use clc997::SetTessellationParameters;
pub use clc997::SetTessellationParametersDomainType;
pub use clc997::SetTessellationParametersOutputPrimitives;
pub use clc997::SetTessellationParametersSpacing;

pub use clc997::SetTessellationLodU0OrDensity;

pub use clc997::SetTessellationLodV0OrDetail;

pub use clc997::SetTessellationLodU1OrW0;

pub use clc997::SetTessellationLodV1;

pub use clc997::SetTgLodInteriorU;

pub use clc997::SetTgLodInteriorV;

pub use clc997::ReservedTg07;

pub use clc997::ReservedTg08;

pub use clc997::ReservedTg09;

pub use clc997::ReservedTg10;

pub use clc997::ReservedTg11;

pub use clc997::ReservedTg12;

pub use clc997::ReservedTg13;

pub use clc997::ReservedTg14;

pub use clc997::ReservedTg15;

pub use clc997::SetSubtilingPerfKnobA;

pub use clc997::SetSubtilingPerfKnobB;

pub use clc997::SetSubtilingPerfKnobC;

pub use clc997::SetZcullSubregionToReport;

pub use clc997::SetZcullSubregionReportType;
pub use clc997::SetZcullSubregionReportTypeType;

pub use clc997::SetBalancedPrimitiveWorkload;

pub use clc997::SetMaxPatchesPerBatch;

pub use clc997::SetRasterEnable;

pub use clc997::SetStreamOutBufferEnable;

pub use clc997::SetStreamOutBufferAddressA;

pub use clc997::SetStreamOutBufferAddressB;

pub use clc997::SetStreamOutBufferSize;

pub use clc997::SetStreamOutBufferLoadWritePointer;

pub use clc997::SetPositionWScaledOffsetScaleA;

pub use clc997::SetPositionWScaledOffsetScaleB;

pub use clc997::SetPositionWScaledOffsetReservedA;

pub use clc997::SetPositionWScaledOffsetReservedB;

pub use clc997::SetZRopSliceMap;

pub use clc997::SetRootTableSelector;

pub use clc997::LoadRootTable;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetMmeMemAddressA {
    pub upper: u32,
}

impl Mthd for SetMmeMemAddressA {
    const ADDR: u16 = 0x0550;
    const CLASS: u16 = 0xcb97;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.upper;
        assert!(field_u32 < (1 << 25));
        val |= field_u32;

        val
    }
}

pub use clc997::SetMmeMemAddressB;

pub use clc997::SetMmeDataRamAddress;

pub use clc997::MmeDmaRead;

pub use clc997::MmeDmaReadFifoed;

pub use clc997::MmeDmaWrite;

pub use clc997::MmeDmaReduction;
pub use clc997::MmeDmaReductionReductionFormat;
pub use clc997::MmeDmaReductionReductionOp;
pub use clc997::MmeDmaReductionReductionSize;

pub use clc997::MmeDmaSysmembar;

pub use clc997::MmeDmaSync;

pub use clc997::SetMmeDataFifoConfig;
pub use clc997::SetMmeDataFifoConfigFifoSize;

pub use clc997::SetVertexStreamSizeA;

pub use clc997::SetVertexStreamSizeB;

pub use clc997::SetStreamOutControlStream;

pub use clc997::SetStreamOutControlComponentCount;

pub use clc997::SetStreamOutControlStride;

pub use clc997::SetRasterInput;

pub use clc997::SetStreamOutput;

pub use clc997::SetDaPrimitiveRestartTopologyChange;

pub use clc997::SetHybridAntiAliasControl;
pub use clc997::SetHybridAntiAliasControlCentroid;

pub use clc997::SetShaderLocalMemoryWindow;

pub use clc997::SetShaderLocalMemoryA;

pub use clc997::SetShaderLocalMemoryB;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetShaderLocalMemoryC {
    pub size_upper: u32,
}

impl Mthd for SetShaderLocalMemoryC {
    const ADDR: u16 = 0x0798;
    const CLASS: u16 = 0xcb97;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.size_upper;
        assert!(field_u32 < (1 << 7));
        val |= field_u32;

        val
    }
}

pub use clc997::SetShaderLocalMemoryD;

pub use clc997::SetShaderLocalMemoryE;

pub use clc997::SetColorZeroBandwidthClear;

pub use clc997::SetZZeroBandwidthClear;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetTextureHeaderVersion {
    pub major: u32,
}

impl Mthd for SetTextureHeaderVersion {
    const ADDR: u16 = 0x07ac;
    const CLASS: u16 = 0xcb97;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.major;
        assert!(field_u32 < (1 << 8));
        val |= field_u32;

        val
    }
}

pub use clc997::SetStencilZeroBandwidthClear;

pub use clc997::SetZcullRegionSizeA;

pub use clc997::SetZcullRegionSizeB;

pub use clc997::SetZcullRegionSizeC;

pub use clc997::SetZcullRegionPixelOffsetC;

pub use clc997::SetCullBeforeFetch;

pub use clc997::SetZcullRegionLocation;

pub use clc997::SetZcullRegionAliquots;

pub use clc997::SetZcullStorageA;

pub use clc997::SetZcullStorageB;

pub use clc997::SetZcullStorageC;

pub use clc997::SetZcullStorageD;

pub use clc997::SetZtReadOnly;

pub use clc997::ThrottleSm;

pub use clc997::SetColorTargetA;

pub use clc997::SetColorTargetB;

pub use clc997::SetColorTargetWidth;

pub use clc997::SetColorTargetHeight;

pub use clc997::SetColorTargetFormat;
pub use clc997::SetColorTargetFormatV;

pub use clc997::SetColorTargetMemory;
pub use clc997::SetColorTargetMemoryBlockDepth;
pub use clc997::SetColorTargetMemoryBlockHeight;
pub use clc997::SetColorTargetMemoryBlockWidth;
pub use clc997::SetColorTargetMemoryLayout;
pub use clc997::SetColorTargetMemoryThirdDimensionControl;

pub use clc997::SetColorTargetThirdDimension;

pub use clc997::SetColorTargetArrayPitch;

pub use clc997::SetColorTargetLayer;

pub use clc997::SetColorTargetCRopSliceMap;

pub use clc997::SetViewportScaleX;

pub use clc997::SetViewportScaleY;

pub use clc997::SetViewportScaleZ;

pub use clc997::SetViewportOffsetX;

pub use clc997::SetViewportOffsetY;

pub use clc997::SetViewportOffsetZ;

pub use clc997::SetViewportCoordinateSwizzle;
pub use clc997::SetViewportCoordinateSwizzleW;
pub use clc997::SetViewportCoordinateSwizzleX;
pub use clc997::SetViewportCoordinateSwizzleY;
pub use clc997::SetViewportCoordinateSwizzleZ;

pub use clc997::SetViewportIncreaseSnapGridPrecision;

pub use clc997::SetViewportClipHorizontal;

pub use clc997::SetViewportClipVertical;

pub use clc997::SetViewportClipMinZ;

pub use clc997::SetViewportClipMaxZ;

pub use clc997::SetWindowClipHorizontal;

pub use clc997::SetWindowClipVertical;

pub use clc997::SetClipIdExtentX;

pub use clc997::SetClipIdExtentY;

pub use clc997::SetMaxStreamOutputGsInstancesPerTask;

pub use clc997::SetApiVisibleCallLimit;
pub use clc997::SetApiVisibleCallLimitV;

pub use clc997::SetStatisticsCounter;

pub use clc997::SetClearRectHorizontal;

pub use clc997::SetClearRectVertical;

pub use clc997::SetVertexArrayStart;

pub use clc997::DrawVertexArray;

pub use clc997::SetViewportZClip;
pub use clc997::SetViewportZClipRange;

pub use clc997::SetColorClearValue;

pub use clc997::SetZClearValue;

pub use clc997::SetShaderCacheControl;

pub use clc997::ForceTransitionToBeta;

pub use clc997::SetReduceColorThresholdsEnable;

pub use clc997::SetStencilClearValue;

pub use clc997::InvalidateShaderCachesNoWfi;

pub use clc997::SetZcullSerialization;
pub use clc997::SetZcullSerializationApplied;

pub use clc997::SetFrontPolygonMode;
pub use clc997::SetFrontPolygonModeV;

pub use clc997::SetBackPolygonMode;
pub use clc997::SetBackPolygonModeV;

pub use clc997::SetPolySmooth;

pub use clc997::SetZcullDirFormat;
pub use clc997::SetZcullDirFormatZdir;
pub use clc997::SetZcullDirFormatZformat;

pub use clc997::SetPolyOffsetPoint;

pub use clc997::SetPolyOffsetLine;

pub use clc997::SetPolyOffsetFill;

pub use clc997::SetPatch;

pub use clc997::SetIteratedBlend;

pub use clc997::SetIteratedBlendPass;

pub use clc997::SetZcullCriterion;
pub use clc997::SetZcullCriterionSfunc;

pub use clc997::PixelShaderBarrier;
pub use clc997::PixelShaderBarrierBarrierLocation;

pub use clc997::SetSmTimeoutInterval;

pub use clc997::SetDaPrimitiveRestartVertexArray;

pub use clc997::MmeDmaWriteMethodBarrier;

pub use clc997::LoadIteratedBlendInstructionPointer;

pub use clc997::LoadIteratedBlendInstruction;
pub use clc997::LoadIteratedBlendInstructionConstantInputSelect;
pub use clc997::LoadIteratedBlendInstructionOperandASelect;
pub use clc997::LoadIteratedBlendInstructionOperandBSelect;
pub use clc997::LoadIteratedBlendInstructionOperandCSelect;
pub use clc997::LoadIteratedBlendInstructionOperandDSelect;
pub use clc997::LoadIteratedBlendInstructionOperation;
pub use clc997::LoadIteratedBlendInstructionOutputSwizzle;
pub use clc997::LoadIteratedBlendInstructionOutputWriteMask;
pub use clc997::LoadIteratedBlendInstructionPassOutput;
pub use clc997::LoadIteratedBlendInstructionTestCc;

pub use clc997::SetWindowOffsetX;

pub use clc997::SetWindowOffsetY;

pub use clc997::SetScissorEnable;

pub use clc997::SetScissorHorizontal;

pub use clc997::SetScissorVertical;

pub use clc997::SetVpcPerfKnob;

pub use clc997::PmLocalTrigger;

pub use clc997::SetPostZPsImask;

pub use clc997::SetMultiViewRenderTargetArrayIndexOffset;

pub use clc997::SetSpareMultiViewRenderTargetArrayIndexOffset;

pub use clc997::SetConstantColorRendering;

pub use clc997::SetConstantColorRenderingRed;

pub use clc997::SetConstantColorRenderingGreen;

pub use clc997::SetConstantColorRenderingBlue;

pub use clc997::SetConstantColorRenderingAlpha;

pub use clc997::SetBackStencilFuncRef;

pub use clc997::SetBackStencilMask;

pub use clc997::SetBackStencilFuncMask;

pub use clc997::SetVertexStreamSubstituteA;

pub use clc997::SetVertexStreamSubstituteB;

pub use clc997::SetLineModePolygonClip;
pub use clc997::SetLineModePolygonClipGeneratedEdge;

pub use clc997::SetSingleCtWriteControl;

pub use clc997::SetVtgWarpWatermarks;

pub use clc997::SetDepthBoundsMin;

pub use clc997::SetDepthBoundsMax;

pub use clc997::SetSampleMask;

pub use clc997::SetColorTargetSampleMask;

pub use clc997::SetCtMrtEnable;

pub use clc997::SetNonmultisampledZ;
pub use clc997::SetNonmultisampledZV;

pub use clc997::SetTir;
pub use clc997::SetTirMode;

pub use clc997::SetAntiAliasRaster;
pub use clc997::SetAntiAliasRasterSamples;

pub use clc997::SetSampleMaskX0Y0;

pub use clc997::SetSampleMaskX1Y0;

pub use clc997::SetSampleMaskX0Y1;

pub use clc997::SetSampleMaskX1Y1;

pub use clc997::SetSurfaceClipIdMemoryA;

pub use clc997::SetSurfaceClipIdMemoryB;

pub use clc997::SetTirModulation;
pub use clc997::SetTirModulationComponentSelect;

pub use clc997::SetTirModulationFunction;
pub use clc997::SetTirModulationFunctionSelect;

pub use clc997::SetBlendOptControl;

pub use clc997::SetZtA;

pub use clc997::SetZtB;

#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum SetZtFormatV {
    Z16 = 0x00000013,
    Z24S8 = 0x00000014,
    X8Z24 = 0x00000015,
    S8Z24 = 0x00000016,
    S8 = 0x00000017,
    Zf32 = 0x0000000a,
    Zf32X24S8 = 0x00000019,
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetZtFormat {
    pub v: SetZtFormatV,
}

impl Mthd for SetZtFormat {
    const ADDR: u16 = 0x0fe8;
    const CLASS: u16 = 0xcb97;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.v as u32;
        assert!(field_u32 < (1 << 5));
        val |= field_u32;

        val
    }
}

pub use clc997::SetZtBlockSize;
pub use clc997::SetZtBlockSizeDepth;
pub use clc997::SetZtBlockSizeHeight;
pub use clc997::SetZtBlockSizeWidth;

pub use clc997::SetZtArrayPitch;

pub use clc997::SetSurfaceClipHorizontal;

pub use clc997::SetSurfaceClipVertical;

pub use clc997::SetL2CacheControlForVafRequests;
pub use clc997::SetL2CacheControlForVafRequestsPolicy;

pub use clc997::SetViewportMulticast;
pub use clc997::SetViewportMulticastOrder;

pub use clc997::SetTessellationCutHeight;

pub use clc997::SetMaxGsInstancesPerTask;

pub use clc997::SetMaxGsOutputVerticesPerTask;

pub use clc997::SetReservedSwMethod00;

pub use clc997::SetGsOutputCbStorageMultiplier;

pub use clc997::SetBetaCbStorageConstraint;

pub use clc997::SetTiOutputCbStorageMultiplier;

pub use clc997::SetAlphaCbStorageConstraint;

pub use clc997::SetReservedSwMethod01;

pub use clc997::SetReservedSwMethod02;

pub use clc997::SetTirModulationCoefficientTable;

pub use clc997::SetSpareNoop01;

pub use clc997::SetSpareNoop02;

pub use clc997::SetSpareNoop03;

pub use clc997::SetSpareNoop04;

pub use clc997::SetSpareNoop05;

pub use clc997::SetSpareNoop06;

pub use clc997::SetSpareNoop07;

pub use clc997::SetSpareNoop08;

pub use clc997::SetSpareNoop09;

pub use clc997::SetSpareNoop10;

pub use clc997::SetSpareNoop11;

pub use clc997::SetSpareNoop12;

pub use clc997::SetSpareNoop13;

pub use clc997::SetSpareNoop14;

pub use clc997::SetSpareNoop15;

pub use clc997::SetReservedSwMethod03;

pub use clc997::SetReservedSwMethod04;

pub use clc997::SetReservedSwMethod05;

pub use clc997::SetReservedSwMethod06;

pub use clc997::SetReservedSwMethod07;

pub use clc997::SetReservedSwMethod08;

pub use clc997::SetReservedSwMethod09;

pub use clc997::SetReduceColorThresholdsUnorm8;

pub use clc997::SetReservedSwMethod10;

pub use clc997::SetReservedSwMethod11;

pub use clc997::SetReservedSwMethod12;

pub use clc997::SetReservedSwMethod13;

pub use clc997::SetReduceColorThresholdsUnorm10;

pub use clc997::SetReduceColorThresholdsUnorm16;

pub use clc997::SetReduceColorThresholdsFp11;

pub use clc997::SetReduceColorThresholdsFp16;

pub use clc997::SetReduceColorThresholdsSrgb8;

pub use clc997::UnbindAll;

pub use clc997::SetClearSurfaceControl;

pub use clc997::SetL2CacheControlForRopNoninterlockedReadRequests;
pub use clc997::SetL2CacheControlForRopNoninterlockedReadRequestsPolicy;

pub use clc997::SetReservedSwMethod14;

pub use clc997::SetReservedSwMethod15;

pub use clc997::NoOperationDataHi;

pub use clc997::SetDepthBiasControl;

pub use clc997::PmTriggerEnd;

pub use clc997::SetVertexIdBase;

pub use clc997::SetStencilCompression;

pub use clc997::SetDaOutputAttributeSkipMaskA;

pub use clc997::SetDaOutputAttributeSkipMaskB;

pub use clc997::SetTirControl;
pub use clc997::SetTirControlAlphaToCoverageUseRasterSamples;
pub use clc997::SetTirControlReduceCoverage;
pub use clc997::SetTirControlReductionMode;
pub use clc997::SetTirControlZPassPixelCountUseRasterSamples;

pub use clc997::SetMutableMethodControl;

pub use clc997::SetPostPsInitialCoverage;

pub use clc997::SetFillViaTriangle;
pub use clc997::SetFillViaTriangleMode;

pub use clc997::SetBlendPerFormatEnable;

pub use clc997::FlushPendingWrites;

pub use clc997::SetConservativeRaster;

pub use clc997::SetMeshControl;

pub use clc997::SetMeshShaderA;
pub use clc997::SetMeshShaderAOutputTopology;

pub use clc997::SetMeshShaderB;

pub use clc997::SetMeshInitShader;

pub use clc997::SetVertexAttributeA;
pub use clc997::SetVertexAttributeAComponentBitWidths;
pub use clc997::SetVertexAttributeANumericalType;
pub use clc997::SetVertexAttributeASource;

pub use clc997::SetVertexAttributeB;
pub use clc997::SetVertexAttributeBComponentBitWidths;
pub use clc997::SetVertexAttributeBNumericalType;
pub use clc997::SetVertexAttributeBSource;

pub use clc997::SetAntiAliasSamplePositions;

pub use clc997::SetOffsetRenderTargetIndex;

pub use clc997::ForceHeavyweightMethodSync;

pub use clc997::SetCoverageToColor;

pub use clc997::DecompressZetaSurface;

pub use clc997::SetScreenStateMask;

pub use clc997::SetZtSparse;
pub use clc997::SetZtSparseUnmappedCompare;

pub use clc997::DrawVertexArrayBeginEndInstanceFirst;
pub use clc997::DrawVertexArrayBeginEndInstanceFirstTopology;

pub use clc997::DrawVertexArrayBeginEndInstanceSubsequent;
pub use clc997::DrawVertexArrayBeginEndInstanceSubsequentTopology;

pub use clc997::SetCtSelect;

pub use clc997::SetCompressionThreshold;
pub use clc997::SetCompressionThresholdSamples;

pub use clc997::SetPixelShaderInterlockControl;
pub use clc997::SetPixelShaderInterlockControlTileCoalescerFragmentOrder;
pub use clc997::SetPixelShaderInterlockControlTileCoalescerMode;
pub use clc997::SetPixelShaderInterlockControlTileCoalescerTileSize;

pub use clc997::SetZtSizeA;

pub use clc997::SetZtSizeB;

pub use clc997::SetZtSizeC;
pub use clc997::SetZtSizeCControl;

pub use clc997::SetSamplerBinding;
pub use clc997::SetSamplerBindingV;

pub use clc997::DrawAuto;

pub use clc997::SetPostVtgShaderAttributeSkipMask;

pub use clc997::SetPixelShaderTicketDispenserValue;

pub use clc997::SetBackEndCopyA;

pub use clc997::SetBackEndCopyB;

pub use clc997::SetBackEndCopyC;

pub use clc997::SetBackEndCopyD;

pub use clc997::SetBackEndCopyE;

pub use clc997::SetCircularBufferSize;

pub use clc997::SetVtgRegisterWatermarks;

pub use clc997::InvalidateTextureDataCacheNoWfi;
pub use clc997::InvalidateTextureDataCacheNoWfiLines;

pub use clc997::SetL2CacheControlForRopInterlockedReadRequests;
pub use clc997::SetL2CacheControlForRopInterlockedReadRequestsPolicy;

pub use clc997::SetDaPrimitiveRestartIndexTopologyChange;

pub use clc997::SetShadingRateIndexSurfaceAddressA;

pub use clc997::SetShadingRateIndexSurfaceAddressB;

pub use clc997::SetShadingRateIndexSurfaceSizeA;

pub use clc997::SetShadingRateIndexSurfaceSizeB;

pub use clc997::SetShadingRateIndexSurfaceLayer;

pub use clc997::SetShadingRateIndexSurfaceArrayPitch;

pub use clc997::SetShadingRateIndexSurfaceBlockSize;
pub use clc997::SetShadingRateIndexSurfaceBlockSizeDepth;
pub use clc997::SetShadingRateIndexSurfaceBlockSizeHeight;
pub use clc997::SetShadingRateIndexSurfaceBlockSizeWidth;

pub use clc997::SetShadingRateIndexSurfaceAllocatedSize;

pub use clc997::ClearZcullRegion;

pub use clc997::SetDepthTest;

pub use clc997::SetFillMode;
pub use clc997::SetFillModeV;

pub use clc997::SetShadeMode;
pub use clc997::SetShadeModeV;

pub use clc997::SetL2CacheControlForRopNoninterlockedWriteRequests;
pub use clc997::SetL2CacheControlForRopNoninterlockedWriteRequestsPolicy;

pub use clc997::SetL2CacheControlForRopInterlockedWriteRequests;
pub use clc997::SetL2CacheControlForRopInterlockedWriteRequestsPolicy;

pub use clc997::SetAlphaToCoverageDitherControl;
pub use clc997::SetAlphaToCoverageDitherControlDitherFootprint;

pub use clc997::SetBlendStatePerTarget;

pub use clc997::SetDepthWrite;

pub use clc997::SetAlphaTest;

pub use clc997::SetInlineIndex4X8Align;

pub use clc997::DrawInlineIndex4X8;

pub use clc997::D3DSetCullMode;
pub use clc997::D3DSetCullModeV;

pub use clc997::SetDepthFunc;
pub use clc997::SetDepthFuncV;

pub use clc997::SetAlphaRef;

pub use clc997::SetAlphaFunc;
pub use clc997::SetAlphaFuncV;

pub use clc997::SetDrawAutoStride;

pub use clc997::SetBlendConstRed;

pub use clc997::SetBlendConstGreen;

pub use clc997::SetBlendConstBlue;

pub use clc997::SetBlendConstAlpha;

pub use clc997::InvalidateSamplerCache;
pub use clc997::InvalidateSamplerCacheLines;

pub use clc997::InvalidateTextureHeaderCache;
pub use clc997::InvalidateTextureHeaderCacheLines;

pub use clc997::InvalidateTextureDataCache;
pub use clc997::InvalidateTextureDataCacheLines;

pub use clc997::SetBlendSeparateForAlpha;

pub use clc997::SetBlendColorOp;
pub use clc997::SetBlendColorOpV;

pub use clc997::SetBlendColorSourceCoeff;
pub use clc997::SetBlendColorSourceCoeffV;

pub use clc997::SetBlendColorDestCoeff;
pub use clc997::SetBlendColorDestCoeffV;

pub use clc997::SetBlendAlphaOp;
pub use clc997::SetBlendAlphaOpV;

pub use clc997::SetBlendAlphaSourceCoeff;
pub use clc997::SetBlendAlphaSourceCoeffV;

pub use clc997::SetGlobalColorKey;

pub use clc997::SetBlendAlphaDestCoeff;
pub use clc997::SetBlendAlphaDestCoeffV;

pub use clc997::SetSingleRopControl;

pub use clc997::SetBlend;

pub use clc997::SetStencilTest;

pub use clc997::SetStencilOpFail;
pub use clc997::SetStencilOpFailV;

pub use clc997::SetStencilOpZfail;
pub use clc997::SetStencilOpZfailV;

pub use clc997::SetStencilOpZpass;
pub use clc997::SetStencilOpZpassV;

pub use clc997::SetStencilFunc;
pub use clc997::SetStencilFuncV;

pub use clc997::SetStencilFuncRef;

pub use clc997::SetStencilFuncMask;

pub use clc997::SetStencilMask;

pub use clc997::SetDrawAutoStart;

pub use clc997::SetPsSaturate;
pub use clc997::SetPsSaturateClampRange0;
pub use clc997::SetPsSaturateClampRange1;
pub use clc997::SetPsSaturateClampRange2;
pub use clc997::SetPsSaturateClampRange3;
pub use clc997::SetPsSaturateClampRange4;
pub use clc997::SetPsSaturateClampRange5;
pub use clc997::SetPsSaturateClampRange6;
pub use clc997::SetPsSaturateClampRange7;

pub use clc997::SetWindowOrigin;
pub use clc997::SetWindowOriginMode;

pub use clc997::SetLineWidthFloat;

pub use clc997::SetAliasedLineWidthFloat;

pub use clc997::SetLineMultisampleOverride;

pub use clc997::InvalidateSamplerCacheNoWfi;
pub use clc997::InvalidateSamplerCacheNoWfiLines;

pub use clc997::InvalidateTextureHeaderCacheNoWfi;
pub use clc997::InvalidateTextureHeaderCacheNoWfiLines;

pub use clc997::SetGlobalBaseVertexIndex;

pub use clc997::SetGlobalBaseInstanceIndex;

pub use clc997::SetPsWarpWatermarks;

pub use clc997::SetPsRegisterWatermarks;

pub use clc997::StoreZcull;

pub use clc997::SetIteratedBlendConstantRed;

pub use clc997::SetIteratedBlendConstantGreen;

pub use clc997::SetIteratedBlendConstantBlue;

pub use clc997::LoadZcull;

pub use clc997::SetSurfaceClipIdHeight;

pub use clc997::SetClipIdClearRectHorizontal;

pub use clc997::SetClipIdClearRectVertical;

pub use clc997::SetUserClipEnable;

pub use clc997::SetZpassPixelCount;

pub use clc997::SetPointSize;

pub use clc997::SetZcullStats;

pub use clc997::SetPointSprite;

pub use clc997::SetShaderExceptions;

pub use clc997::ClearReportValue;
pub use clc997::ClearReportValueType;

pub use clc997::SetAntiAliasEnable;

pub use clc997::SetZtSelect;

pub use clc997::SetAntiAliasAlphaControl;
pub use clc997::SetAntiAliasAlphaControlAlphaToCoverage;
pub use clc997::SetAntiAliasAlphaControlAlphaToOne;

pub use clc997::SetRenderEnableA;

pub use clc997::SetRenderEnableB;

pub use clc997::SetRenderEnableC;
pub use clc997::SetRenderEnableCMode;

pub use clc997::SetTexSamplerPoolA;

pub use clc997::SetTexSamplerPoolB;

pub use clc997::SetTexSamplerPoolC;

pub use clc997::SetSlopeScaleDepthBias;

pub use clc997::SetAntiAliasedLine;

pub use clc997::SetTexHeaderPoolA;

pub use clc997::SetTexHeaderPoolB;

pub use clc997::SetTexHeaderPoolC;

pub use clc997::SetActiveZcullRegion;

pub use clc997::SetTwoSidedStencilTest;

pub use clc997::SetBackStencilOpFail;
pub use clc997::SetBackStencilOpFailV;

pub use clc997::SetBackStencilOpZfail;
pub use clc997::SetBackStencilOpZfailV;

pub use clc997::SetBackStencilOpZpass;
pub use clc997::SetBackStencilOpZpassV;

pub use clc997::SetBackStencilFunc;
pub use clc997::SetBackStencilFuncV;

pub use clc997::SetSrgbWrite;

pub use clc997::SetDepthBias;

pub use clc997::SetZcullRegionFormat;
pub use clc997::SetZcullRegionFormatType;

pub use clc997::SetRtLayer;
pub use clc997::SetRtLayerControl;

pub use clc997::SetAntiAlias;
pub use clc997::SetAntiAliasSamples;

pub use clc997::SetEdgeFlag;

pub use clc997::DrawInlineIndex;

pub use clc997::SetInlineIndex2X16Align;

pub use clc997::DrawInlineIndex2X16;

pub use clc997::SetVertexGlobalBaseOffsetA;

pub use clc997::SetVertexGlobalBaseOffsetB;

pub use clc997::SetZcullRegionPixelOffsetA;

pub use clc997::SetZcullRegionPixelOffsetB;

pub use clc997::SetPointSpriteSelect;
pub use clc997::SetPointSpriteSelectOrigin;
pub use clc997::SetPointSpriteSelectRmode;
pub use clc997::SetPointSpriteSelectTexture0;
pub use clc997::SetPointSpriteSelectTexture1;
pub use clc997::SetPointSpriteSelectTexture2;
pub use clc997::SetPointSpriteSelectTexture3;
pub use clc997::SetPointSpriteSelectTexture4;
pub use clc997::SetPointSpriteSelectTexture5;
pub use clc997::SetPointSpriteSelectTexture6;
pub use clc997::SetPointSpriteSelectTexture7;
pub use clc997::SetPointSpriteSelectTexture8;
pub use clc997::SetPointSpriteSelectTexture9;

pub use clc997::SetAttributeDefault;
pub use clc997::SetAttributeDefaultColorFrontDiffuse;
pub use clc997::SetAttributeDefaultColorFrontSpecular;
pub use clc997::SetAttributeDefaultDx9Color0;
pub use clc997::SetAttributeDefaultDx9Color1ToColor15;
pub use clc997::SetAttributeDefaultFixedFncTexture;
pub use clc997::SetAttributeDefaultGenericVector;

pub use clc997::End;

pub use clc997::Begin;
pub use clc997::BeginInstanceId;
pub use clc997::BeginOp;
pub use clc997::BeginPrimitiveId;
pub use clc997::BeginSplitMode;

pub use clc997::SetVertexIdCopy;

pub use clc997::AddToPrimitiveId;

pub use clc997::LoadPrimitiveId;

pub use clc997::SetShaderBasedCull;

pub use clc997::SetClassVersion;

pub use clc997::SetDaPrimitiveRestart;

pub use clc997::SetDaPrimitiveRestartIndex;

pub use clc997::SetDaOutput;

pub use clc997::SetAntiAliasedPoint;

pub use clc997::SetPointCenterMode;
pub use clc997::SetPointCenterModeV;

pub use clc997::SetLineSmoothParameters;
pub use clc997::SetLineSmoothParametersFalloff;

pub use clc997::SetLineStipple;

pub use clc997::SetLineSmoothEdgeTable;

pub use clc997::SetLineStippleParameters;

pub use clc997::SetProvokingVertex;
pub use clc997::SetProvokingVertexV;

pub use clc997::SetTwoSidedLight;

pub use clc997::SetPolygonStipple;

pub use clc997::SetShaderControl;
pub use clc997::SetShaderControlDefaultPartial;
pub use clc997::SetShaderControlFp32F2INanBehavior;
pub use clc997::SetShaderControlFp32NanBehavior;

pub use clc997::CheckClassVersion;

pub use clc997::SetSphVersion;

pub use clc997::CheckSphVersion;

pub use clc997::SetAlphaToCoverageOverride;
pub use clc997::SetAlphaToCoverageOverrideQualifyByAntiAliasEnable;
pub use clc997::SetAlphaToCoverageOverrideQualifyByPsSampleMaskOutput;

pub use clc997::SetScgGraphicsPriority;

pub use clc997::SetScgGraphicsSchedulingParameters;

pub use clc997::SetPolygonStipplePattern;

pub use clc997::SetAamVersion;

pub use clc997::CheckAamVersion;

pub use clc997::SetZtLayer;

pub use clc997::SetIndexBufferA;

pub use clc997::SetIndexBufferB;

pub use clc997::SetIndexBufferE;
pub use clc997::SetIndexBufferEIndexSize;

pub use clc997::SetIndexBufferF;

pub use clc997::DrawIndexBuffer;

pub use clc997::DrawIndexBuffer32BeginEndInstanceFirst;
pub use clc997::DrawIndexBuffer32BeginEndInstanceFirstTopology;

pub use clc997::DrawIndexBuffer16BeginEndInstanceFirst;
pub use clc997::DrawIndexBuffer16BeginEndInstanceFirstTopology;

pub use clc997::DrawIndexBuffer8BeginEndInstanceFirst;
pub use clc997::DrawIndexBuffer8BeginEndInstanceFirstTopology;

pub use clc997::DrawIndexBuffer32BeginEndInstanceSubsequent;
pub use clc997::DrawIndexBuffer32BeginEndInstanceSubsequentTopology;

pub use clc997::DrawIndexBuffer16BeginEndInstanceSubsequent;
pub use clc997::DrawIndexBuffer16BeginEndInstanceSubsequentTopology;

pub use clc997::DrawIndexBuffer8BeginEndInstanceSubsequent;
pub use clc997::DrawIndexBuffer8BeginEndInstanceSubsequentTopology;

pub use clc997::SetDepthBiasClamp;

pub use clc997::SetVertexStreamInstanceA;

pub use clc997::SetVertexStreamInstanceB;

pub use clc997::SetAttributePointSize;

pub use clc997::OglSetCull;

pub use clc997::OglSetFrontFace;
pub use clc997::OglSetFrontFaceV;

pub use clc997::OglSetCullFace;
pub use clc997::OglSetCullFaceV;

pub use clc997::SetViewportPixel;
pub use clc997::SetViewportPixelCenter;

pub use clc997::SetViewportScaleOffset;

pub use clc997::SetViewportClipControl;
pub use clc997::SetViewportClipControlGeometryClip;
pub use clc997::SetViewportClipControlGeometryGuardband;
pub use clc997::SetViewportClipControlGeometryGuardbandZ;
pub use clc997::SetViewportClipControlLinePointCullGuardband;
pub use clc997::SetViewportClipControlPixelMaxZ;
pub use clc997::SetViewportClipControlPixelMinZ;
pub use clc997::SetViewportClipControlZClipRange;

pub use clc997::SetUserClipOp;
pub use clc997::SetUserClipOpPlane0;
pub use clc997::SetUserClipOpPlane1;
pub use clc997::SetUserClipOpPlane2;
pub use clc997::SetUserClipOpPlane3;
pub use clc997::SetUserClipOpPlane4;
pub use clc997::SetUserClipOpPlane5;
pub use clc997::SetUserClipOpPlane6;
pub use clc997::SetUserClipOpPlane7;

pub use clc997::SetRenderEnableOverride;
pub use clc997::SetRenderEnableOverrideMode;

pub use clc997::SetPrimitiveTopologyControl;
pub use clc997::SetPrimitiveTopologyControlOverride;

pub use clc997::SetWindowClipEnable;

pub use clc997::SetWindowClipType;
pub use clc997::SetWindowClipTypeV;

pub use clc997::InvalidateZcull;
pub use clc997::InvalidateZcullV;

pub use clc997::SetZcull;

pub use clc997::SetZcullBounds;

pub use clc997::SetPrimitiveTopology;
pub use clc997::SetPrimitiveTopologyV;

pub use clc997::ZcullSync;

pub use clc997::SetClipIdTest;

pub use clc997::SetSurfaceClipIdWidth;

pub use clc997::SetClipId;

pub use clc997::SetDepthBoundsTest;

pub use clc997::SetBlendFloatOption;

pub use clc997::SetLogicOp;

pub use clc997::SetLogicOpFunc;
pub use clc997::SetLogicOpFuncV;

pub use clc997::SetZCompression;

pub use clc997::ClearSurface;

pub use clc997::ClearClipIdSurface;

pub use clc997::SetColorCompression;

pub use clc997::SetCtWrite;

pub use clc997::PipeNop;

pub use clc997::SetSpare00;

pub use clc997::SetSpare01;

pub use clc997::SetSpare02;

pub use clc997::SetSpare03;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetReportSemaphoreA {
    pub offset_upper: u32,
}

impl Mthd for SetReportSemaphoreA {
    const ADDR: u16 = 0x1b00;
    const CLASS: u16 = 0xcb97;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset_upper;
        assert!(field_u32 < (1 << 25));
        val |= field_u32;

        val
    }
}

pub use clc997::SetReportSemaphoreB;

pub use clc997::SetReportSemaphoreC;

pub use clc997::SetReportSemaphoreD;
pub use clc997::SetReportSemaphoreDAcquire;
pub use clc997::SetReportSemaphoreDComparison;
pub use clc997::SetReportSemaphoreDOperation;
pub use clc997::SetReportSemaphoreDPipelineLocation;
pub use clc997::SetReportSemaphoreDReductionFormat;
pub use clc997::SetReportSemaphoreDReductionOp;
pub use clc997::SetReportSemaphoreDRelease;
pub use clc997::SetReportSemaphoreDReport;
pub use clc997::SetReportSemaphoreDStructureSize;

pub use clc997::SetVertexStreamAFormat;

pub use clc997::SetVertexStreamALocationA;

pub use clc997::SetVertexStreamALocationB;

pub use clc997::SetVertexStreamAFrequency;

pub use clc997::SetVertexStreamBFormat;

pub use clc997::SetVertexStreamBLocationA;

pub use clc997::SetVertexStreamBLocationB;

pub use clc997::SetVertexStreamBFrequency;

pub use clc997::SetBlendPerTargetSeparateForAlpha;

pub use clc997::SetBlendPerTargetColorOp;
pub use clc997::SetBlendPerTargetColorOpV;

pub use clc997::SetBlendPerTargetColorSourceCoeff;
pub use clc997::SetBlendPerTargetColorSourceCoeffV;

pub use clc997::SetBlendPerTargetColorDestCoeff;
pub use clc997::SetBlendPerTargetColorDestCoeffV;

pub use clc997::SetBlendPerTargetAlphaOp;
pub use clc997::SetBlendPerTargetAlphaOpV;

pub use clc997::SetBlendPerTargetAlphaSourceCoeff;
pub use clc997::SetBlendPerTargetAlphaSourceCoeffV;

pub use clc997::SetBlendPerTargetAlphaDestCoeff;
pub use clc997::SetBlendPerTargetAlphaDestCoeffV;

pub use clc997::SetPipelineShader;
pub use clc997::SetPipelineShaderType;

pub use clc997::SetPipelineReservedB;

pub use clc997::SetPipelineReservedA;

pub use clc997::SetPipelineRegisterCount;

pub use clc997::SetPipelineBinding;

pub use clc997::SetPipelineProgramAddressA;

pub use clc997::SetPipelineProgramAddressB;

pub use clc997::SetPipelineProgramPrefetch;

pub use clc997::SetPipelineReservedE;

pub use clc997::SetFalcon00;

pub use clc997::SetFalcon01;

pub use clc997::SetFalcon02;

pub use clc997::SetFalcon03;

pub use clc997::SetFalcon04;

pub use clc997::SetFalcon05;

pub use clc997::SetFalcon06;

pub use clc997::SetFalcon07;

pub use clc997::SetFalcon08;

pub use clc997::SetFalcon09;

pub use clc997::SetFalcon10;

pub use clc997::SetFalcon11;

pub use clc997::SetFalcon12;

pub use clc997::SetFalcon13;

pub use clc997::SetFalcon14;

pub use clc997::SetFalcon15;

pub use clc997::SetFalcon16;

pub use clc997::SetFalcon17;

pub use clc997::SetFalcon18;

pub use clc997::SetFalcon19;

pub use clc997::SetFalcon20;

pub use clc997::SetFalcon21;

pub use clc997::SetFalcon22;

pub use clc997::SetFalcon23;

pub use clc997::SetFalcon24;

pub use clc997::SetFalcon25;

pub use clc997::SetFalcon26;

pub use clc997::SetFalcon27;

pub use clc997::SetFalcon28;

pub use clc997::SetFalcon29;

pub use clc997::SetFalcon30;

pub use clc997::SetFalcon31;

pub use clc997::SetConstantBufferSelectorA;

pub use clc997::SetConstantBufferSelectorB;

pub use clc997::SetConstantBufferSelectorC;

pub use clc997::LoadConstantBufferOffset;

pub use clc997::LoadConstantBuffer;

pub use clc997::BindGroupReservedA;

pub use clc997::BindGroupReservedB;

pub use clc997::BindGroupReservedC;

pub use clc997::BindGroupReservedD;

pub use clc997::BindGroupConstantBuffer;

pub use clc997::SetTrapHandlerA;

pub use clc997::SetTrapHandlerB;

pub use clc997::SetColorClamp;

pub use clc997::SetVariablePixelRateShadingControl;

pub use clc997::SetVariablePixelRateShadingIndexToRateA;
pub use clc997::SetVariablePixelRateShadingIndexToRateARateIndex0;
pub use clc997::SetVariablePixelRateShadingIndexToRateARateIndex1;
pub use clc997::SetVariablePixelRateShadingIndexToRateARateIndex2;
pub use clc997::SetVariablePixelRateShadingIndexToRateARateIndex3;
pub use clc997::SetVariablePixelRateShadingIndexToRateARateIndex4;
pub use clc997::SetVariablePixelRateShadingIndexToRateARateIndex5;
pub use clc997::SetVariablePixelRateShadingIndexToRateARateIndex6;
pub use clc997::SetVariablePixelRateShadingIndexToRateARateIndex7;

pub use clc997::SetVariablePixelRateShadingIndexToRateB;
pub use clc997::SetVariablePixelRateShadingIndexToRateBRateIndex10;
pub use clc997::SetVariablePixelRateShadingIndexToRateBRateIndex11;
pub use clc997::SetVariablePixelRateShadingIndexToRateBRateIndex12;
pub use clc997::SetVariablePixelRateShadingIndexToRateBRateIndex13;
pub use clc997::SetVariablePixelRateShadingIndexToRateBRateIndex14;
pub use clc997::SetVariablePixelRateShadingIndexToRateBRateIndex15;
pub use clc997::SetVariablePixelRateShadingIndexToRateBRateIndex8;
pub use clc997::SetVariablePixelRateShadingIndexToRateBRateIndex9;

pub use clc997::SetVariablePixelRateShadingReservedA;

pub use clc997::SetShaderPerformanceSnapshotCounterValue;

pub use clc997::SetShaderPerformanceSnapshotCounterValueUpper;

pub use clc997::EnableShaderPerformanceSnapshotCounter;

pub use clc997::DisableShaderPerformanceSnapshotCounter;

pub use clc997::SetShaderPerformanceCounterValueUpper;

pub use clc997::SetShaderPerformanceCounterValue;

pub use clc997::SetShaderPerformanceCounterEvent;

pub use clc997::SetShaderPerformanceCounterControlA;

pub use clc997::SetShaderPerformanceCounterControlB;

pub use clc997::SetShaderPerformanceCounterTrapControl;

pub use clc997::StartShaderPerformanceCounter;

pub use clc997::StopShaderPerformanceCounter;

pub use clc997::SetShaderPerformanceCounterSctlFilter;

pub use clc997::SetShaderPerformanceCounterCoreMioFilter;

pub use clc997::SetMmeShadowScratch;

pub use clc997::CallMmeMacro;

pub use clc997::CallMmeData;
