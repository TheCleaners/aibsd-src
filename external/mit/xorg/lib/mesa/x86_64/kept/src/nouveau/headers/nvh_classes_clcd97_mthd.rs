use crate::ArrayMthd;
use crate::Mthd;

use crate::classes::clcb97::mthd as clcb97;

// parsed class NVCD97

pub use clcb97::SetObject;

pub use clcb97::NoOperation;

pub use clcb97::SetNotifyA;

pub use clcb97::SetNotifyB;

pub use clcb97::Notify;
pub use clcb97::NotifyType;

pub use clcb97::WaitForIdle;

pub use clcb97::LoadMmeInstructionRamPointer;

pub use clcb97::LoadMmeInstructionRam;

pub use clcb97::LoadMmeStartAddressRamPointer;

pub use clcb97::LoadMmeStartAddressRam;

pub use clcb97::SetMmeShadowRamControl;
pub use clcb97::SetMmeShadowRamControlMode;

pub use clcb97::PeerSemaphoreReleaseOffsetUpper;

pub use clcb97::PeerSemaphoreReleaseOffset;

pub use clcb97::SetGlobalRenderEnableA;

pub use clcb97::SetGlobalRenderEnableB;

pub use clcb97::SetGlobalRenderEnableC;
pub use clcb97::SetGlobalRenderEnableCMode;

pub use clcb97::SendGoIdle;

pub use clcb97::PmTrigger;

pub use clcb97::PmTriggerWfi;

pub use clcb97::FeAtomicSequenceBegin;

pub use clcb97::FeAtomicSequenceEnd;

pub use clcb97::SetInstrumentationMethodHeader;

pub use clcb97::SetInstrumentationMethodData;

pub use clcb97::SetReportSemaphorePayloadLower;

pub use clcb97::SetReportSemaphorePayloadUpper;

pub use clcb97::SetReportSemaphoreAddressLower;

pub use clcb97::SetReportSemaphoreAddressUpper;

pub use clcb97::ReportSemaphoreExecute;
pub use clcb97::ReportSemaphoreExecuteOperation;
pub use clcb97::ReportSemaphoreExecutePipelineLocation;
pub use clcb97::ReportSemaphoreExecuteReductionFormat;
pub use clcb97::ReportSemaphoreExecuteReductionOp;
pub use clcb97::ReportSemaphoreExecuteReport;
pub use clcb97::ReportSemaphoreExecuteStructureSize;
pub use clcb97::ReportSemaphoreExecuteTrapType;

pub use clcb97::LineLengthIn;

pub use clcb97::LineCount;

pub use clcb97::OffsetOutUpper;

pub use clcb97::OffsetOut;

pub use clcb97::PitchOut;

pub use clcb97::LaunchDma;
pub use clcb97::LaunchDmaCompletionType;
pub use clcb97::LaunchDmaDstMemoryLayout;
pub use clcb97::LaunchDmaInterruptType;
pub use clcb97::LaunchDmaReductionFormat;
pub use clcb97::LaunchDmaReductionOp;
pub use clcb97::LaunchDmaSemaphoreStructSize;

pub use clcb97::LoadInlineData;

pub use clcb97::SetI2MSemaphoreA;

pub use clcb97::SetI2MSemaphoreB;

pub use clcb97::SetI2MSemaphoreC;

pub use clcb97::SetMmeSwitchState;

pub use clcb97::SetI2MSpareNoop00;

pub use clcb97::SetI2MSpareNoop01;

pub use clcb97::SetI2MSpareNoop02;

pub use clcb97::SetI2MSpareNoop03;

pub use clcb97::RunDsNow;

pub use clcb97::SetOpportunisticEarlyZHysteresis;
pub use clcb97::SetOpportunisticEarlyZHysteresisAccumulatedPrimAreaThreshold;

pub use clcb97::SetGsMode;
pub use clcb97::SetGsModeType;

pub use clcb97::SetAliasedLineWidthEnable;

pub use clcb97::SetApiMandatedEarlyZ;

pub use clcb97::SetGsDmFifo;

pub use clcb97::SetL2CacheControlForRopPrefetchReadRequests;
pub use clcb97::SetL2CacheControlForRopPrefetchReadRequestsPolicy;

pub use clcb97::InvalidateShaderCaches;

pub use clcb97::SetInstanceCount;

pub use clcb97::SetPositionWScaledOffsetEnable;

pub use clcb97::SetMultiView;

pub use clcb97::SetGoIdleTimeout;

pub use clcb97::SetConservativeRasterControl;
pub use clcb97::SetConservativeRasterControlExtraPrimBloat;
pub use clcb97::SetConservativeRasterControlLineAndPointSnapMode;
pub use clcb97::SetConservativeRasterControlTriangleSnapMode;
pub use clcb97::SetConservativeRasterControlUncertaintyRegionSize;

pub use clcb97::SetMmeVersion;

pub use clcb97::SetIndexBufferSizeA;

pub use clcb97::SetIndexBufferSizeB;

pub use clcb97::SetRootTableVisibility;

pub use clcb97::SetDrawControlA;
pub use clcb97::SetDrawControlAInstanceId;
pub use clcb97::SetDrawControlAPrimitiveId;
pub use clcb97::SetDrawControlASplitMode;
pub use clcb97::SetDrawControlATopology;

pub use clcb97::SetDrawControlB;

pub use clcb97::DrawIndexBufferBeginEndA;

pub use clcb97::DrawIndexBufferBeginEndB;

pub use clcb97::DrawVertexArrayBeginEndA;

pub use clcb97::DrawVertexArrayBeginEndB;

pub use clcb97::InvalidateRasterCacheNoWfi;

pub use clcb97::SetVariablePixelRateSampleOrder;

pub use clcb97::SetColorRenderToZetaSurface;

pub use clcb97::SetZcullVisiblePrimOptimization;

pub use clcb97::IncrementSyncPoint;
pub use clcb97::IncrementSyncPointCondition;

pub use clcb97::SetVariablePixelRateShadingTableSelect;
pub use clcb97::SetVariablePixelRateShadingTableSelectSource;

pub use clcb97::SetRootTablePrefetch;

pub use clcb97::FlushAndInvalidateRopMiniCache;

pub use clcb97::SetSurfaceClipIdBlockSize;
pub use clcb97::SetSurfaceClipIdBlockSizeDepth;
pub use clcb97::SetSurfaceClipIdBlockSizeHeight;
pub use clcb97::SetSurfaceClipIdBlockSizeWidth;

pub use clcb97::SetAlphaCircularBufferSize;

pub use clcb97::DecompressSurface;

pub use clcb97::SetZcullRopBypass;

pub use clcb97::SetZcullSubregion;

pub use clcb97::SetRasterBoundingBox;
pub use clcb97::SetRasterBoundingBoxMode;

pub use clcb97::PeerSemaphoreRelease;

pub use clcb97::SetIteratedBlendOptimization;
pub use clcb97::SetIteratedBlendOptimizationNoop;

pub use clcb97::SetZcullSubregionAllocation;
pub use clcb97::SetZcullSubregionAllocationFormat;

pub use clcb97::AssignZcullSubregions;
pub use clcb97::AssignZcullSubregionsAlgorithm;

pub use clcb97::SetPsOutputSampleMaskUsage;
pub use clcb97::SetPsOutputSampleMaskUsageQualifyByAntiAliasEnable;

pub use clcb97::DrawZeroIndex;

pub use clcb97::SetL1Configuration;
pub use clcb97::SetL1ConfigurationDirectlyAddressableMemory;

pub use clcb97::SetRenderEnableControl;

pub use clcb97::SetSpaVersion;

pub use clcb97::SetTimesliceBatchLimit;

pub use clcb97::SetSnapGridLine;
pub use clcb97::SetSnapGridLineLocationsPerPixel;
pub use clcb97::SetSnapGridLineRoundingMode;

pub use clcb97::SetSnapGridNonLine;
pub use clcb97::SetSnapGridNonLineLocationsPerPixel;
pub use clcb97::SetSnapGridNonLineRoundingMode;

pub use clcb97::SetTessellationParameters;
pub use clcb97::SetTessellationParametersDomainType;
pub use clcb97::SetTessellationParametersOutputPrimitives;
pub use clcb97::SetTessellationParametersSpacing;

pub use clcb97::SetTessellationLodU0OrDensity;

pub use clcb97::SetTessellationLodV0OrDetail;

pub use clcb97::SetTessellationLodU1OrW0;

pub use clcb97::SetTessellationLodV1;

pub use clcb97::SetTgLodInteriorU;

pub use clcb97::SetTgLodInteriorV;

pub use clcb97::ReservedTg07;

pub use clcb97::ReservedTg08;

pub use clcb97::ReservedTg09;

pub use clcb97::ReservedTg10;

pub use clcb97::ReservedTg11;

pub use clcb97::ReservedTg12;

pub use clcb97::ReservedTg13;

pub use clcb97::ReservedTg14;

pub use clcb97::ReservedTg15;

pub use clcb97::SetSubtilingPerfKnobA;

pub use clcb97::SetSubtilingPerfKnobB;

pub use clcb97::SetSubtilingPerfKnobC;

pub use clcb97::SetZcullSubregionToReport;

pub use clcb97::SetZcullSubregionReportType;
pub use clcb97::SetZcullSubregionReportTypeType;

pub use clcb97::SetBalancedPrimitiveWorkload;

pub use clcb97::SetMaxPatchesPerBatch;

pub use clcb97::SetRasterEnable;

pub use clcb97::SetStreamOutBufferEnable;

pub use clcb97::SetStreamOutBufferAddressA;

pub use clcb97::SetStreamOutBufferAddressB;

pub use clcb97::SetStreamOutBufferSize;

pub use clcb97::SetStreamOutBufferLoadWritePointer;

pub use clcb97::SetPositionWScaledOffsetScaleA;

pub use clcb97::SetPositionWScaledOffsetScaleB;

pub use clcb97::SetPositionWScaledOffsetReservedA;

pub use clcb97::SetPositionWScaledOffsetReservedB;

pub use clcb97::SetZRopSliceMap;

pub use clcb97::SetRootTableSelector;

pub use clcb97::LoadRootTable;

pub use clcb97::SetMmeMemAddressA;

pub use clcb97::SetMmeMemAddressB;

pub use clcb97::SetMmeDataRamAddress;

pub use clcb97::MmeDmaRead;

pub use clcb97::MmeDmaReadFifoed;

pub use clcb97::MmeDmaWrite;

pub use clcb97::MmeDmaReduction;
pub use clcb97::MmeDmaReductionReductionFormat;
pub use clcb97::MmeDmaReductionReductionOp;
pub use clcb97::MmeDmaReductionReductionSize;

pub use clcb97::MmeDmaSysmembar;

pub use clcb97::MmeDmaSync;

pub use clcb97::SetVertexStreamSizeA;

pub use clcb97::SetVertexStreamSizeB;

pub use clcb97::SetStreamOutControlStream;

pub use clcb97::SetStreamOutControlComponentCount;

pub use clcb97::SetStreamOutControlStride;

pub use clcb97::SetRasterInput;

pub use clcb97::SetStreamOutput;

pub use clcb97::SetDaPrimitiveRestartTopologyChange;

pub use clcb97::SetHybridAntiAliasControl;
pub use clcb97::SetHybridAntiAliasControlCentroid;

pub use clcb97::SetShaderLocalMemoryWindow;

pub use clcb97::SetShaderLocalMemoryA;

pub use clcb97::SetShaderLocalMemoryB;

pub use clcb97::SetShaderLocalMemoryC;

pub use clcb97::SetShaderLocalMemoryD;

pub use clcb97::SetShaderLocalMemoryE;

pub use clcb97::SetColorZeroBandwidthClear;

pub use clcb97::SetZZeroBandwidthClear;

pub use clcb97::SetTextureHeaderVersion;

pub use clcb97::SetStencilZeroBandwidthClear;

pub use clcb97::SetZcullRegionSizeA;

pub use clcb97::SetZcullRegionSizeB;

pub use clcb97::SetZcullRegionSizeC;

pub use clcb97::SetZcullRegionPixelOffsetC;

pub use clcb97::SetCullBeforeFetch;

pub use clcb97::SetZcullRegionLocation;

pub use clcb97::SetZcullRegionAliquots;

pub use clcb97::SetZcullStorageA;

pub use clcb97::SetZcullStorageB;

pub use clcb97::SetZcullStorageC;

pub use clcb97::SetZcullStorageD;

pub use clcb97::SetZtReadOnly;

pub use clcb97::ThrottleSm;

pub use clcb97::SetColorTargetA;

pub use clcb97::SetColorTargetB;

pub use clcb97::SetColorTargetWidth;

pub use clcb97::SetColorTargetHeight;

pub use clcb97::SetColorTargetFormat;
pub use clcb97::SetColorTargetFormatV;

pub use clcb97::SetColorTargetMemory;
pub use clcb97::SetColorTargetMemoryBlockDepth;
pub use clcb97::SetColorTargetMemoryBlockHeight;
pub use clcb97::SetColorTargetMemoryBlockWidth;
pub use clcb97::SetColorTargetMemoryLayout;
pub use clcb97::SetColorTargetMemoryThirdDimensionControl;

pub use clcb97::SetColorTargetThirdDimension;

pub use clcb97::SetColorTargetArrayPitch;

pub use clcb97::SetColorTargetLayer;

pub use clcb97::SetColorTargetCRopSliceMap;

pub use clcb97::SetViewportScaleX;

pub use clcb97::SetViewportScaleY;

pub use clcb97::SetViewportScaleZ;

pub use clcb97::SetViewportOffsetX;

pub use clcb97::SetViewportOffsetY;

pub use clcb97::SetViewportOffsetZ;

pub use clcb97::SetViewportCoordinateSwizzle;
pub use clcb97::SetViewportCoordinateSwizzleW;
pub use clcb97::SetViewportCoordinateSwizzleX;
pub use clcb97::SetViewportCoordinateSwizzleY;
pub use clcb97::SetViewportCoordinateSwizzleZ;

pub use clcb97::SetViewportIncreaseSnapGridPrecision;

pub use clcb97::SetViewportClipHorizontal;

pub use clcb97::SetViewportClipVertical;

pub use clcb97::SetViewportClipMinZ;

pub use clcb97::SetViewportClipMaxZ;

pub use clcb97::SetWindowClipHorizontal;

pub use clcb97::SetWindowClipVertical;

pub use clcb97::SetClipIdExtentX;

pub use clcb97::SetClipIdExtentY;

pub use clcb97::SetMaxStreamOutputGsInstancesPerTask;

pub use clcb97::SetApiVisibleCallLimit;
pub use clcb97::SetApiVisibleCallLimitV;

pub use clcb97::SetStatisticsCounter;

pub use clcb97::SetClearRectHorizontal;

pub use clcb97::SetClearRectVertical;

pub use clcb97::SetVertexArrayStart;

pub use clcb97::DrawVertexArray;

pub use clcb97::SetViewportZClip;
pub use clcb97::SetViewportZClipRange;

pub use clcb97::SetColorClearValue;

pub use clcb97::SetZClearValue;

pub use clcb97::SetShaderCacheControl;

pub use clcb97::ForceTransitionToBeta;

pub use clcb97::SetReduceColorThresholdsEnable;

pub use clcb97::SetStencilClearValue;

pub use clcb97::InvalidateShaderCachesNoWfi;

pub use clcb97::SetZcullSerialization;
pub use clcb97::SetZcullSerializationApplied;

pub use clcb97::SetFrontPolygonMode;
pub use clcb97::SetFrontPolygonModeV;

pub use clcb97::SetBackPolygonMode;
pub use clcb97::SetBackPolygonModeV;

pub use clcb97::SetPolySmooth;

pub use clcb97::SetZcullDirFormat;
pub use clcb97::SetZcullDirFormatZdir;
pub use clcb97::SetZcullDirFormatZformat;

pub use clcb97::SetPolyOffsetPoint;

pub use clcb97::SetPolyOffsetLine;

pub use clcb97::SetPolyOffsetFill;

pub use clcb97::SetPatch;

pub use clcb97::SetIteratedBlend;

pub use clcb97::SetIteratedBlendPass;

pub use clcb97::SetZcullCriterion;
pub use clcb97::SetZcullCriterionSfunc;

pub use clcb97::PixelShaderBarrier;
pub use clcb97::PixelShaderBarrierBarrierLocation;

pub use clcb97::SetSmTimeoutInterval;

pub use clcb97::SetDaPrimitiveRestartVertexArray;

pub use clcb97::MmeDmaWriteMethodBarrier;

pub use clcb97::LoadIteratedBlendInstructionPointer;

pub use clcb97::LoadIteratedBlendInstruction;
pub use clcb97::LoadIteratedBlendInstructionConstantInputSelect;
pub use clcb97::LoadIteratedBlendInstructionOperandASelect;
pub use clcb97::LoadIteratedBlendInstructionOperandBSelect;
pub use clcb97::LoadIteratedBlendInstructionOperandCSelect;
pub use clcb97::LoadIteratedBlendInstructionOperandDSelect;
pub use clcb97::LoadIteratedBlendInstructionOperation;
pub use clcb97::LoadIteratedBlendInstructionOutputSwizzle;
pub use clcb97::LoadIteratedBlendInstructionOutputWriteMask;
pub use clcb97::LoadIteratedBlendInstructionPassOutput;
pub use clcb97::LoadIteratedBlendInstructionTestCc;

pub use clcb97::SetWindowOffsetX;

pub use clcb97::SetWindowOffsetY;

pub use clcb97::SetScissorEnable;

pub use clcb97::SetScissorHorizontal;

pub use clcb97::SetScissorVertical;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetStA {
    pub offset_upper: u32,
}

impl Mthd for SetStA {
    const ADDR: u16 = 0x0f00;
    const CLASS: u16 = 0xcd97;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset_upper;
        assert!(field_u32 < (1 << 8));
        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetStB {
    pub offset_lower: u32,
}

impl Mthd for SetStB {
    const ADDR: u16 = 0x0f04;
    const CLASS: u16 = 0xcd97;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset_lower;

        val |= field_u32;

        val
    }
}

#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum SetStBlockSizeWidth {
    OneGob = 0x00000000,
}
#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum SetStBlockSizeHeight {
    OneGob = 0x00000000,
    TwoGobs = 0x00000001,
    FourGobs = 0x00000002,
    EightGobs = 0x00000003,
    SixteenGobs = 0x00000004,
    ThirtytwoGobs = 0x00000005,
}
#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum SetStBlockSizeDepth {
    OneGob = 0x00000000,
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetStBlockSize {
    pub width: SetStBlockSizeWidth,
    pub height: SetStBlockSizeHeight,
    pub depth: SetStBlockSizeDepth,
}

impl Mthd for SetStBlockSize {
    const ADDR: u16 = 0x0f08;
    const CLASS: u16 = 0xcd97;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.width as u32;
        assert!(field_u32 < (1 << 4));
        val |= field_u32;

        let field_u32 = self.height as u32;
        assert!(field_u32 < (1 << 4));
        val |= field_u32 << 4;

        let field_u32 = self.depth as u32;
        assert!(field_u32 < (1 << 4));
        val |= field_u32 << 8;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetStArrayPitch {
    pub v: u32,
}

impl Mthd for SetStArrayPitch {
    const ADDR: u16 = 0x0f0c;
    const CLASS: u16 = 0xcd97;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.v;

        val |= field_u32;

        val
    }
}

pub use clcb97::SetVpcPerfKnob;

pub use clcb97::PmLocalTrigger;

pub use clcb97::SetPostZPsImask;

pub use clcb97::SetMultiViewRenderTargetArrayIndexOffset;

pub use clcb97::SetSpareMultiViewRenderTargetArrayIndexOffset;

pub use clcb97::SetConstantColorRendering;

pub use clcb97::SetConstantColorRenderingRed;

pub use clcb97::SetConstantColorRenderingGreen;

pub use clcb97::SetConstantColorRenderingBlue;

pub use clcb97::SetConstantColorRenderingAlpha;

pub use clcb97::SetBackStencilFuncRef;

pub use clcb97::SetBackStencilMask;

pub use clcb97::SetBackStencilFuncMask;

pub use clcb97::SetVertexStreamSubstituteA;

pub use clcb97::SetVertexStreamSubstituteB;

pub use clcb97::SetLineModePolygonClip;
pub use clcb97::SetLineModePolygonClipGeneratedEdge;

pub use clcb97::SetSingleCtWriteControl;

pub use clcb97::SetVtgWarpWatermarks;

pub use clcb97::SetDepthBoundsMin;

pub use clcb97::SetDepthBoundsMax;

pub use clcb97::SetSampleMask;

pub use clcb97::SetColorTargetSampleMask;

pub use clcb97::SetCtMrtEnable;

pub use clcb97::SetNonmultisampledZ;
pub use clcb97::SetNonmultisampledZV;

pub use clcb97::SetTir;
pub use clcb97::SetTirMode;

pub use clcb97::SetAntiAliasRaster;
pub use clcb97::SetAntiAliasRasterSamples;

pub use clcb97::SetSampleMaskX0Y0;

pub use clcb97::SetSampleMaskX1Y0;

pub use clcb97::SetSampleMaskX0Y1;

pub use clcb97::SetSampleMaskX1Y1;

pub use clcb97::SetSurfaceClipIdMemoryA;

pub use clcb97::SetSurfaceClipIdMemoryB;

pub use clcb97::SetTirModulation;
pub use clcb97::SetTirModulationComponentSelect;

pub use clcb97::SetTirModulationFunction;
pub use clcb97::SetTirModulationFunctionSelect;

pub use clcb97::SetBlendOptControl;

pub use clcb97::SetZtA;

pub use clcb97::SetZtB;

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
    pub stencil_is_separate: bool,
}

impl Mthd for SetZtFormat {
    const ADDR: u16 = 0x0fe8;
    const CLASS: u16 = 0xcd97;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.v as u32;
        assert!(field_u32 < (1 << 5));
        val |= field_u32;

        let field_u32 = self.stencil_is_separate as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 8;

        val
    }
}

pub use clcb97::SetZtBlockSize;
pub use clcb97::SetZtBlockSizeDepth;
pub use clcb97::SetZtBlockSizeHeight;
pub use clcb97::SetZtBlockSizeWidth;

pub use clcb97::SetZtArrayPitch;

pub use clcb97::SetSurfaceClipHorizontal;

pub use clcb97::SetSurfaceClipVertical;

pub use clcb97::SetL2CacheControlForVafRequests;
pub use clcb97::SetL2CacheControlForVafRequestsPolicy;

pub use clcb97::SetViewportMulticast;
pub use clcb97::SetViewportMulticastOrder;

pub use clcb97::SetTessellationCutHeight;

pub use clcb97::SetMaxGsInstancesPerTask;

pub use clcb97::SetMaxGsOutputVerticesPerTask;

pub use clcb97::SetReservedSwMethod00;

pub use clcb97::SetGsOutputCbStorageMultiplier;

pub use clcb97::SetBetaCbStorageConstraint;

pub use clcb97::SetTiOutputCbStorageMultiplier;

pub use clcb97::SetAlphaCbStorageConstraint;

pub use clcb97::SetReservedSwMethod01;

pub use clcb97::SetReservedSwMethod02;

pub use clcb97::SetTirModulationCoefficientTable;

pub use clcb97::SetSpareNoop01;

pub use clcb97::SetSpareNoop02;

pub use clcb97::SetSpareNoop03;

pub use clcb97::SetSpareNoop04;

pub use clcb97::SetSpareNoop05;

pub use clcb97::SetSpareNoop06;

pub use clcb97::SetSpareNoop07;

pub use clcb97::SetSpareNoop08;

pub use clcb97::SetSpareNoop09;

pub use clcb97::SetSpareNoop10;

pub use clcb97::SetSpareNoop11;

pub use clcb97::SetSpareNoop12;

pub use clcb97::SetSpareNoop13;

pub use clcb97::SetSpareNoop14;

pub use clcb97::SetSpareNoop15;

pub use clcb97::SetReservedSwMethod03;

pub use clcb97::SetReservedSwMethod04;

pub use clcb97::SetReservedSwMethod05;

pub use clcb97::SetReservedSwMethod06;

pub use clcb97::SetReservedSwMethod07;

pub use clcb97::SetReservedSwMethod08;

pub use clcb97::SetReservedSwMethod09;

pub use clcb97::SetReduceColorThresholdsUnorm8;

pub use clcb97::SetReservedSwMethod10;

pub use clcb97::SetReservedSwMethod11;

pub use clcb97::SetReservedSwMethod12;

pub use clcb97::SetReservedSwMethod13;

pub use clcb97::SetReduceColorThresholdsUnorm10;

pub use clcb97::SetReduceColorThresholdsUnorm16;

pub use clcb97::SetReduceColorThresholdsFp11;

pub use clcb97::SetReduceColorThresholdsFp16;

pub use clcb97::SetReduceColorThresholdsSrgb8;

pub use clcb97::UnbindAll;

pub use clcb97::SetClearSurfaceControl;

pub use clcb97::SetL2CacheControlForRopNoninterlockedReadRequests;
pub use clcb97::SetL2CacheControlForRopNoninterlockedReadRequestsPolicy;

pub use clcb97::SetReservedSwMethod14;

pub use clcb97::SetReservedSwMethod15;

pub use clcb97::NoOperationDataHi;

pub use clcb97::SetDepthBiasControl;

pub use clcb97::PmTriggerEnd;

pub use clcb97::SetVertexIdBase;

pub use clcb97::SetStencilCompression;

pub use clcb97::SetDaOutputAttributeSkipMaskA;

pub use clcb97::SetDaOutputAttributeSkipMaskB;

pub use clcb97::SetTirControl;
pub use clcb97::SetTirControlAlphaToCoverageUseRasterSamples;
pub use clcb97::SetTirControlReduceCoverage;
pub use clcb97::SetTirControlReductionMode;
pub use clcb97::SetTirControlZPassPixelCountUseRasterSamples;

pub use clcb97::SetMutableMethodControl;

pub use clcb97::SetPostPsInitialCoverage;

pub use clcb97::SetFillViaTriangle;
pub use clcb97::SetFillViaTriangleMode;

pub use clcb97::SetBlendPerFormatEnable;

pub use clcb97::FlushPendingWrites;

pub use clcb97::SetConservativeRaster;

pub use clcb97::SetMeshControl;

pub use clcb97::SetMeshShaderA;
pub use clcb97::SetMeshShaderAOutputTopology;

pub use clcb97::SetMeshShaderB;

pub use clcb97::SetMeshInitShader;

pub use clcb97::SetVertexAttributeA;
pub use clcb97::SetVertexAttributeAComponentBitWidths;
pub use clcb97::SetVertexAttributeANumericalType;
pub use clcb97::SetVertexAttributeASource;

pub use clcb97::SetVertexAttributeB;
pub use clcb97::SetVertexAttributeBComponentBitWidths;
pub use clcb97::SetVertexAttributeBNumericalType;
pub use clcb97::SetVertexAttributeBSource;

pub use clcb97::SetAntiAliasSamplePositions;

pub use clcb97::SetOffsetRenderTargetIndex;

pub use clcb97::ForceHeavyweightMethodSync;

pub use clcb97::SetCoverageToColor;

pub use clcb97::DecompressZetaSurface;

pub use clcb97::SetScreenStateMask;

pub use clcb97::SetZtSparse;
pub use clcb97::SetZtSparseUnmappedCompare;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetStSizeA {
    pub width: u32,
}

impl Mthd for SetStSizeA {
    const ADDR: u16 = 0x120c;
    const CLASS: u16 = 0xcd97;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.width;
        assert!(field_u32 < (1 << 28));
        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetStSizeB {
    pub height: u32,
}

impl Mthd for SetStSizeB {
    const ADDR: u16 = 0x1210;
    const CLASS: u16 = 0xcd97;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.height;
        assert!(field_u32 < (1 << 18));
        val |= field_u32;

        val
    }
}

pub use clcb97::DrawVertexArrayBeginEndInstanceFirst;
pub use clcb97::DrawVertexArrayBeginEndInstanceFirstTopology;

pub use clcb97::DrawVertexArrayBeginEndInstanceSubsequent;
pub use clcb97::DrawVertexArrayBeginEndInstanceSubsequentTopology;

pub use clcb97::SetCtSelect;

pub use clcb97::SetCompressionThreshold;
pub use clcb97::SetCompressionThresholdSamples;

pub use clcb97::SetPixelShaderInterlockControl;
pub use clcb97::SetPixelShaderInterlockControlTileCoalescerFragmentOrder;
pub use clcb97::SetPixelShaderInterlockControlTileCoalescerMode;
pub use clcb97::SetPixelShaderInterlockControlTileCoalescerTileSize;

pub use clcb97::SetZtSizeA;

pub use clcb97::SetZtSizeB;

pub use clcb97::SetZtSizeC;
pub use clcb97::SetZtSizeCControl;

pub use clcb97::SetSamplerBinding;
pub use clcb97::SetSamplerBindingV;

pub use clcb97::DrawAuto;

pub use clcb97::SetPostVtgShaderAttributeSkipMask;

pub use clcb97::SetPixelShaderTicketDispenserValue;

pub use clcb97::SetBackEndCopyA;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetBackEndCopyB {
    pub src_address_upper: u32,
}

impl Mthd for SetBackEndCopyB {
    const ADDR: u16 = 0x1268;
    const CLASS: u16 = 0xcd97;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.src_address_upper;
        assert!(field_u32 < (1 << 25));
        val |= field_u32;

        val
    }
}

pub use clcb97::SetBackEndCopyC;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetBackEndCopyD {
    pub dest_address_upper: u32,
}

impl Mthd for SetBackEndCopyD {
    const ADDR: u16 = 0x1270;
    const CLASS: u16 = 0xcd97;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.dest_address_upper;
        assert!(field_u32 < (1 << 25));
        val |= field_u32;

        val
    }
}

pub use clcb97::SetBackEndCopyE;

pub use clcb97::SetCircularBufferSize;

pub use clcb97::SetVtgRegisterWatermarks;

pub use clcb97::InvalidateTextureDataCacheNoWfi;
pub use clcb97::InvalidateTextureDataCacheNoWfiLines;

pub use clcb97::SetL2CacheControlForRopInterlockedReadRequests;
pub use clcb97::SetL2CacheControlForRopInterlockedReadRequestsPolicy;

pub use clcb97::SetDaPrimitiveRestartIndexTopologyChange;

pub use clcb97::SetShadingRateIndexSurfaceAddressA;

pub use clcb97::SetShadingRateIndexSurfaceAddressB;

pub use clcb97::SetShadingRateIndexSurfaceSizeA;

pub use clcb97::SetShadingRateIndexSurfaceSizeB;

pub use clcb97::SetShadingRateIndexSurfaceLayer;

pub use clcb97::SetShadingRateIndexSurfaceArrayPitch;

pub use clcb97::SetShadingRateIndexSurfaceBlockSize;
pub use clcb97::SetShadingRateIndexSurfaceBlockSizeDepth;
pub use clcb97::SetShadingRateIndexSurfaceBlockSizeHeight;
pub use clcb97::SetShadingRateIndexSurfaceBlockSizeWidth;

pub use clcb97::SetShadingRateIndexSurfaceAllocatedSize;

pub use clcb97::ClearZcullRegion;

pub use clcb97::SetDepthTest;

pub use clcb97::SetFillMode;
pub use clcb97::SetFillModeV;

pub use clcb97::SetShadeMode;
pub use clcb97::SetShadeModeV;

pub use clcb97::SetL2CacheControlForRopNoninterlockedWriteRequests;
pub use clcb97::SetL2CacheControlForRopNoninterlockedWriteRequestsPolicy;

pub use clcb97::SetL2CacheControlForRopInterlockedWriteRequests;
pub use clcb97::SetL2CacheControlForRopInterlockedWriteRequestsPolicy;

pub use clcb97::SetAlphaToCoverageDitherControl;
pub use clcb97::SetAlphaToCoverageDitherControlDitherFootprint;

pub use clcb97::SetBlendStatePerTarget;

pub use clcb97::SetDepthWrite;

pub use clcb97::SetAlphaTest;

pub use clcb97::SetInlineIndex4X8Align;

pub use clcb97::DrawInlineIndex4X8;

pub use clcb97::D3DSetCullMode;
pub use clcb97::D3DSetCullModeV;

pub use clcb97::SetDepthFunc;
pub use clcb97::SetDepthFuncV;

pub use clcb97::SetAlphaRef;

pub use clcb97::SetAlphaFunc;
pub use clcb97::SetAlphaFuncV;

pub use clcb97::SetDrawAutoStride;

pub use clcb97::SetBlendConstRed;

pub use clcb97::SetBlendConstGreen;

pub use clcb97::SetBlendConstBlue;

pub use clcb97::SetBlendConstAlpha;

pub use clcb97::InvalidateSamplerCache;
pub use clcb97::InvalidateSamplerCacheLines;

pub use clcb97::InvalidateTextureHeaderCache;
pub use clcb97::InvalidateTextureHeaderCacheLines;

pub use clcb97::InvalidateTextureDataCache;
pub use clcb97::InvalidateTextureDataCacheLines;

pub use clcb97::SetBlendSeparateForAlpha;

pub use clcb97::SetBlendColorOp;
pub use clcb97::SetBlendColorOpV;

pub use clcb97::SetBlendColorSourceCoeff;
pub use clcb97::SetBlendColorSourceCoeffV;

pub use clcb97::SetBlendColorDestCoeff;
pub use clcb97::SetBlendColorDestCoeffV;

pub use clcb97::SetBlendAlphaOp;
pub use clcb97::SetBlendAlphaOpV;

pub use clcb97::SetBlendAlphaSourceCoeff;
pub use clcb97::SetBlendAlphaSourceCoeffV;

pub use clcb97::SetGlobalColorKey;

pub use clcb97::SetBlendAlphaDestCoeff;
pub use clcb97::SetBlendAlphaDestCoeffV;

pub use clcb97::SetSingleRopControl;

pub use clcb97::SetBlend;

pub use clcb97::SetStencilTest;

pub use clcb97::SetStencilOpFail;
pub use clcb97::SetStencilOpFailV;

pub use clcb97::SetStencilOpZfail;
pub use clcb97::SetStencilOpZfailV;

pub use clcb97::SetStencilOpZpass;
pub use clcb97::SetStencilOpZpassV;

pub use clcb97::SetStencilFunc;
pub use clcb97::SetStencilFuncV;

pub use clcb97::SetStencilFuncRef;

pub use clcb97::SetStencilFuncMask;

pub use clcb97::SetStencilMask;

pub use clcb97::SetDrawAutoStart;

pub use clcb97::SetPsSaturate;
pub use clcb97::SetPsSaturateClampRange0;
pub use clcb97::SetPsSaturateClampRange1;
pub use clcb97::SetPsSaturateClampRange2;
pub use clcb97::SetPsSaturateClampRange3;
pub use clcb97::SetPsSaturateClampRange4;
pub use clcb97::SetPsSaturateClampRange5;
pub use clcb97::SetPsSaturateClampRange6;
pub use clcb97::SetPsSaturateClampRange7;

pub use clcb97::SetWindowOrigin;
pub use clcb97::SetWindowOriginMode;

pub use clcb97::SetLineWidthFloat;

pub use clcb97::SetAliasedLineWidthFloat;

pub use clcb97::SetLineMultisampleOverride;

pub use clcb97::InvalidateSamplerCacheNoWfi;
pub use clcb97::InvalidateSamplerCacheNoWfiLines;

pub use clcb97::InvalidateTextureHeaderCacheNoWfi;
pub use clcb97::InvalidateTextureHeaderCacheNoWfiLines;

pub use clcb97::SetGlobalBaseVertexIndex;

pub use clcb97::SetGlobalBaseInstanceIndex;

pub use clcb97::SetPsWarpWatermarks;

pub use clcb97::SetPsRegisterWatermarks;

pub use clcb97::StoreZcull;

pub use clcb97::SetIteratedBlendConstantRed;

pub use clcb97::SetIteratedBlendConstantGreen;

pub use clcb97::SetIteratedBlendConstantBlue;

pub use clcb97::LoadZcull;

pub use clcb97::SetSurfaceClipIdHeight;

pub use clcb97::SetClipIdClearRectHorizontal;

pub use clcb97::SetClipIdClearRectVertical;

pub use clcb97::SetUserClipEnable;

pub use clcb97::SetZpassPixelCount;

pub use clcb97::SetPointSize;

pub use clcb97::SetZcullStats;

pub use clcb97::SetPointSprite;

pub use clcb97::SetShaderExceptions;

pub use clcb97::ClearReportValue;
pub use clcb97::ClearReportValueType;

pub use clcb97::SetAntiAliasEnable;

pub use clcb97::SetZtSelect;

pub use clcb97::SetAntiAliasAlphaControl;
pub use clcb97::SetAntiAliasAlphaControlAlphaToCoverage;
pub use clcb97::SetAntiAliasAlphaControlAlphaToOne;

pub use clcb97::SetRenderEnableA;

pub use clcb97::SetRenderEnableB;

pub use clcb97::SetRenderEnableC;
pub use clcb97::SetRenderEnableCMode;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetTexSamplerPoolA {
    pub offset_upper: u32,
}

impl Mthd for SetTexSamplerPoolA {
    const ADDR: u16 = 0x155c;
    const CLASS: u16 = 0xcd97;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset_upper;
        assert!(field_u32 < (1 << 25));
        val |= field_u32;

        val
    }
}

pub use clcb97::SetTexSamplerPoolB;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetTexSamplerPoolC {
    pub maximum_index: u32,
}

impl Mthd for SetTexSamplerPoolC {
    const ADDR: u16 = 0x1564;
    const CLASS: u16 = 0xcd97;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.maximum_index;

        val |= field_u32;

        val
    }
}

pub use clcb97::SetSlopeScaleDepthBias;

pub use clcb97::SetAntiAliasedLine;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetTexHeaderPoolA {
    pub offset_upper: u32,
}

impl Mthd for SetTexHeaderPoolA {
    const ADDR: u16 = 0x1574;
    const CLASS: u16 = 0xcd97;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset_upper;
        assert!(field_u32 < (1 << 25));
        val |= field_u32;

        val
    }
}

pub use clcb97::SetTexHeaderPoolB;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetTexHeaderPoolC {
    pub maximum_index: u32,
}

impl Mthd for SetTexHeaderPoolC {
    const ADDR: u16 = 0x157c;
    const CLASS: u16 = 0xcd97;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.maximum_index;

        val |= field_u32;

        val
    }
}

pub use clcb97::SetActiveZcullRegion;

pub use clcb97::SetTwoSidedStencilTest;

pub use clcb97::SetBackStencilOpFail;
pub use clcb97::SetBackStencilOpFailV;

pub use clcb97::SetBackStencilOpZfail;
pub use clcb97::SetBackStencilOpZfailV;

pub use clcb97::SetBackStencilOpZpass;
pub use clcb97::SetBackStencilOpZpassV;

pub use clcb97::SetBackStencilFunc;
pub use clcb97::SetBackStencilFuncV;

pub use clcb97::SetSrgbWrite;

pub use clcb97::SetDepthBias;

pub use clcb97::SetZcullRegionFormat;
pub use clcb97::SetZcullRegionFormatType;

pub use clcb97::SetRtLayer;
pub use clcb97::SetRtLayerControl;

pub use clcb97::SetAntiAlias;
pub use clcb97::SetAntiAliasSamples;

pub use clcb97::SetEdgeFlag;

pub use clcb97::DrawInlineIndex;

pub use clcb97::SetInlineIndex2X16Align;

pub use clcb97::DrawInlineIndex2X16;

pub use clcb97::SetVertexGlobalBaseOffsetA;

pub use clcb97::SetVertexGlobalBaseOffsetB;

pub use clcb97::SetZcullRegionPixelOffsetA;

pub use clcb97::SetZcullRegionPixelOffsetB;

pub use clcb97::SetPointSpriteSelect;
pub use clcb97::SetPointSpriteSelectOrigin;
pub use clcb97::SetPointSpriteSelectRmode;
pub use clcb97::SetPointSpriteSelectTexture0;
pub use clcb97::SetPointSpriteSelectTexture1;
pub use clcb97::SetPointSpriteSelectTexture2;
pub use clcb97::SetPointSpriteSelectTexture3;
pub use clcb97::SetPointSpriteSelectTexture4;
pub use clcb97::SetPointSpriteSelectTexture5;
pub use clcb97::SetPointSpriteSelectTexture6;
pub use clcb97::SetPointSpriteSelectTexture7;
pub use clcb97::SetPointSpriteSelectTexture8;
pub use clcb97::SetPointSpriteSelectTexture9;

pub use clcb97::SetAttributeDefault;
pub use clcb97::SetAttributeDefaultColorFrontDiffuse;
pub use clcb97::SetAttributeDefaultColorFrontSpecular;
pub use clcb97::SetAttributeDefaultDx9Color0;
pub use clcb97::SetAttributeDefaultDx9Color1ToColor15;
pub use clcb97::SetAttributeDefaultFixedFncTexture;
pub use clcb97::SetAttributeDefaultGenericVector;

pub use clcb97::End;

pub use clcb97::Begin;
pub use clcb97::BeginInstanceId;
pub use clcb97::BeginOp;
pub use clcb97::BeginPrimitiveId;
pub use clcb97::BeginSplitMode;

pub use clcb97::SetVertexIdCopy;

pub use clcb97::AddToPrimitiveId;

pub use clcb97::LoadPrimitiveId;

pub use clcb97::SetShaderBasedCull;

pub use clcb97::SetClassVersion;

pub use clcb97::SetDaPrimitiveRestart;

pub use clcb97::SetDaPrimitiveRestartIndex;

pub use clcb97::SetDaOutput;

pub use clcb97::SetAntiAliasedPoint;

pub use clcb97::SetPointCenterMode;
pub use clcb97::SetPointCenterModeV;

pub use clcb97::SetLineSmoothParameters;
pub use clcb97::SetLineSmoothParametersFalloff;

pub use clcb97::SetLineStipple;

pub use clcb97::SetLineSmoothEdgeTable;

pub use clcb97::SetLineStippleParameters;

pub use clcb97::SetProvokingVertex;
pub use clcb97::SetProvokingVertexV;

pub use clcb97::SetTwoSidedLight;

pub use clcb97::SetPolygonStipple;

pub use clcb97::SetShaderControl;
pub use clcb97::SetShaderControlDefaultPartial;
pub use clcb97::SetShaderControlFp32F2INanBehavior;
pub use clcb97::SetShaderControlFp32NanBehavior;

pub use clcb97::CheckClassVersion;

pub use clcb97::SetSphVersion;

pub use clcb97::CheckSphVersion;

pub use clcb97::SetAlphaToCoverageOverride;
pub use clcb97::SetAlphaToCoverageOverrideQualifyByAntiAliasEnable;
pub use clcb97::SetAlphaToCoverageOverrideQualifyByPsSampleMaskOutput;

pub use clcb97::SetScgGraphicsPriority;

pub use clcb97::SetScgGraphicsSchedulingParameters;

pub use clcb97::SetPolygonStipplePattern;

pub use clcb97::SetAamVersion;

pub use clcb97::CheckAamVersion;

pub use clcb97::SetZtLayer;

pub use clcb97::SetIndexBufferA;

pub use clcb97::SetIndexBufferB;

pub use clcb97::SetIndexBufferE;
pub use clcb97::SetIndexBufferEIndexSize;

pub use clcb97::SetIndexBufferF;

pub use clcb97::DrawIndexBuffer;

pub use clcb97::DrawIndexBuffer32BeginEndInstanceFirst;
pub use clcb97::DrawIndexBuffer32BeginEndInstanceFirstTopology;

pub use clcb97::DrawIndexBuffer16BeginEndInstanceFirst;
pub use clcb97::DrawIndexBuffer16BeginEndInstanceFirstTopology;

pub use clcb97::DrawIndexBuffer8BeginEndInstanceFirst;
pub use clcb97::DrawIndexBuffer8BeginEndInstanceFirstTopology;

pub use clcb97::DrawIndexBuffer32BeginEndInstanceSubsequent;
pub use clcb97::DrawIndexBuffer32BeginEndInstanceSubsequentTopology;

pub use clcb97::DrawIndexBuffer16BeginEndInstanceSubsequent;
pub use clcb97::DrawIndexBuffer16BeginEndInstanceSubsequentTopology;

pub use clcb97::DrawIndexBuffer8BeginEndInstanceSubsequent;
pub use clcb97::DrawIndexBuffer8BeginEndInstanceSubsequentTopology;

pub use clcb97::SetDepthBiasClamp;

pub use clcb97::SetVertexStreamInstanceA;

pub use clcb97::SetVertexStreamInstanceB;

pub use clcb97::SetAttributePointSize;

pub use clcb97::OglSetCull;

pub use clcb97::OglSetFrontFace;
pub use clcb97::OglSetFrontFaceV;

pub use clcb97::OglSetCullFace;
pub use clcb97::OglSetCullFaceV;

pub use clcb97::SetViewportPixel;
pub use clcb97::SetViewportPixelCenter;

pub use clcb97::SetViewportScaleOffset;

pub use clcb97::SetViewportClipControl;
pub use clcb97::SetViewportClipControlGeometryClip;
pub use clcb97::SetViewportClipControlGeometryGuardband;
pub use clcb97::SetViewportClipControlGeometryGuardbandZ;
pub use clcb97::SetViewportClipControlLinePointCullGuardband;
pub use clcb97::SetViewportClipControlPixelMaxZ;
pub use clcb97::SetViewportClipControlPixelMinZ;
pub use clcb97::SetViewportClipControlZClipRange;

pub use clcb97::SetUserClipOp;
pub use clcb97::SetUserClipOpPlane0;
pub use clcb97::SetUserClipOpPlane1;
pub use clcb97::SetUserClipOpPlane2;
pub use clcb97::SetUserClipOpPlane3;
pub use clcb97::SetUserClipOpPlane4;
pub use clcb97::SetUserClipOpPlane5;
pub use clcb97::SetUserClipOpPlane6;
pub use clcb97::SetUserClipOpPlane7;

pub use clcb97::SetRenderEnableOverride;
pub use clcb97::SetRenderEnableOverrideMode;

pub use clcb97::SetPrimitiveTopologyControl;
pub use clcb97::SetPrimitiveTopologyControlOverride;

pub use clcb97::SetWindowClipEnable;

pub use clcb97::SetWindowClipType;
pub use clcb97::SetWindowClipTypeV;

pub use clcb97::InvalidateZcull;
pub use clcb97::InvalidateZcullV;

pub use clcb97::SetZcull;

pub use clcb97::SetZcullBounds;

pub use clcb97::SetPrimitiveTopology;
pub use clcb97::SetPrimitiveTopologyV;

pub use clcb97::ZcullSync;

pub use clcb97::SetClipIdTest;

pub use clcb97::SetSurfaceClipIdWidth;

pub use clcb97::SetClipId;

pub use clcb97::SetDepthBoundsTest;

pub use clcb97::SetBlendFloatOption;

pub use clcb97::SetLogicOp;

pub use clcb97::SetLogicOpFunc;
pub use clcb97::SetLogicOpFuncV;

pub use clcb97::SetZCompression;

pub use clcb97::ClearSurface;

pub use clcb97::ClearClipIdSurface;

pub use clcb97::SetColorCompression;

pub use clcb97::SetCtWrite;

pub use clcb97::PipeNop;

pub use clcb97::SetSpare00;

pub use clcb97::SetSpare01;

pub use clcb97::SetSpare02;

pub use clcb97::SetSpare03;

pub use clcb97::SetReportSemaphoreA;

pub use clcb97::SetReportSemaphoreB;

pub use clcb97::SetReportSemaphoreC;

pub use clcb97::SetReportSemaphoreD;
pub use clcb97::SetReportSemaphoreDAcquire;
pub use clcb97::SetReportSemaphoreDComparison;
pub use clcb97::SetReportSemaphoreDOperation;
pub use clcb97::SetReportSemaphoreDPipelineLocation;
pub use clcb97::SetReportSemaphoreDReductionFormat;
pub use clcb97::SetReportSemaphoreDReductionOp;
pub use clcb97::SetReportSemaphoreDRelease;
pub use clcb97::SetReportSemaphoreDReport;
pub use clcb97::SetReportSemaphoreDStructureSize;

pub use clcb97::SetVertexStreamAFormat;

pub use clcb97::SetVertexStreamALocationA;

pub use clcb97::SetVertexStreamALocationB;

pub use clcb97::SetVertexStreamAFrequency;

pub use clcb97::SetVertexStreamBFormat;

pub use clcb97::SetVertexStreamBLocationA;

pub use clcb97::SetVertexStreamBLocationB;

pub use clcb97::SetVertexStreamBFrequency;

pub use clcb97::SetBlendPerTargetSeparateForAlpha;

pub use clcb97::SetBlendPerTargetColorOp;
pub use clcb97::SetBlendPerTargetColorOpV;

pub use clcb97::SetBlendPerTargetColorSourceCoeff;
pub use clcb97::SetBlendPerTargetColorSourceCoeffV;

pub use clcb97::SetBlendPerTargetColorDestCoeff;
pub use clcb97::SetBlendPerTargetColorDestCoeffV;

pub use clcb97::SetBlendPerTargetAlphaOp;
pub use clcb97::SetBlendPerTargetAlphaOpV;

pub use clcb97::SetBlendPerTargetAlphaSourceCoeff;
pub use clcb97::SetBlendPerTargetAlphaSourceCoeffV;

pub use clcb97::SetBlendPerTargetAlphaDestCoeff;
pub use clcb97::SetBlendPerTargetAlphaDestCoeffV;

pub use clcb97::SetPipelineShader;
pub use clcb97::SetPipelineShaderType;

pub use clcb97::SetPipelineReservedB;

pub use clcb97::SetPipelineReservedA;

pub use clcb97::SetPipelineRegisterCount;

pub use clcb97::SetPipelineBinding;

pub use clcb97::SetPipelineProgramAddressA;

pub use clcb97::SetPipelineProgramAddressB;

pub use clcb97::SetPipelineProgramPrefetch;

pub use clcb97::SetPipelineReservedE;

pub use clcb97::SetFalcon00;

pub use clcb97::SetFalcon01;

pub use clcb97::SetFalcon02;

pub use clcb97::SetFalcon03;

pub use clcb97::SetFalcon04;

pub use clcb97::SetFalcon05;

pub use clcb97::SetFalcon06;

pub use clcb97::SetFalcon07;

pub use clcb97::SetFalcon08;

pub use clcb97::SetFalcon09;

pub use clcb97::SetFalcon10;

pub use clcb97::SetFalcon11;

pub use clcb97::SetFalcon12;

pub use clcb97::SetFalcon13;

pub use clcb97::SetFalcon14;

pub use clcb97::SetFalcon15;

pub use clcb97::SetFalcon16;

pub use clcb97::SetFalcon17;

pub use clcb97::SetFalcon18;

pub use clcb97::SetFalcon19;

pub use clcb97::SetFalcon20;

pub use clcb97::SetFalcon21;

pub use clcb97::SetFalcon22;

pub use clcb97::SetFalcon23;

pub use clcb97::SetFalcon24;

pub use clcb97::SetFalcon25;

pub use clcb97::SetFalcon26;

pub use clcb97::SetFalcon27;

pub use clcb97::SetFalcon28;

pub use clcb97::SetFalcon29;

pub use clcb97::SetFalcon30;

pub use clcb97::SetFalcon31;

pub use clcb97::SetConstantBufferSelectorA;

pub use clcb97::SetConstantBufferSelectorB;

pub use clcb97::SetConstantBufferSelectorC;

pub use clcb97::LoadConstantBufferOffset;

pub use clcb97::LoadConstantBuffer;

pub use clcb97::BindGroupReservedA;

pub use clcb97::BindGroupReservedB;

pub use clcb97::BindGroupReservedC;

pub use clcb97::BindGroupReservedD;

pub use clcb97::BindGroupConstantBuffer;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetTrapHandlerA {
    pub address_upper: u32,
}

impl Mthd for SetTrapHandlerA {
    const ADDR: u16 = 0x25f8;
    const CLASS: u16 = 0xcd97;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.address_upper;
        assert!(field_u32 < (1 << 25));
        val |= field_u32;

        val
    }
}

pub use clcb97::SetTrapHandlerB;

pub use clcb97::SetColorClamp;

pub use clcb97::SetVariablePixelRateShadingControl;

pub use clcb97::SetVariablePixelRateShadingIndexToRateA;
pub use clcb97::SetVariablePixelRateShadingIndexToRateARateIndex0;
pub use clcb97::SetVariablePixelRateShadingIndexToRateARateIndex1;
pub use clcb97::SetVariablePixelRateShadingIndexToRateARateIndex2;
pub use clcb97::SetVariablePixelRateShadingIndexToRateARateIndex3;
pub use clcb97::SetVariablePixelRateShadingIndexToRateARateIndex4;
pub use clcb97::SetVariablePixelRateShadingIndexToRateARateIndex5;
pub use clcb97::SetVariablePixelRateShadingIndexToRateARateIndex6;
pub use clcb97::SetVariablePixelRateShadingIndexToRateARateIndex7;

pub use clcb97::SetVariablePixelRateShadingIndexToRateB;
pub use clcb97::SetVariablePixelRateShadingIndexToRateBRateIndex10;
pub use clcb97::SetVariablePixelRateShadingIndexToRateBRateIndex11;
pub use clcb97::SetVariablePixelRateShadingIndexToRateBRateIndex12;
pub use clcb97::SetVariablePixelRateShadingIndexToRateBRateIndex13;
pub use clcb97::SetVariablePixelRateShadingIndexToRateBRateIndex14;
pub use clcb97::SetVariablePixelRateShadingIndexToRateBRateIndex15;
pub use clcb97::SetVariablePixelRateShadingIndexToRateBRateIndex8;
pub use clcb97::SetVariablePixelRateShadingIndexToRateBRateIndex9;

pub use clcb97::SetVariablePixelRateShadingReservedA;

pub use clcb97::SetShaderPerformanceSnapshotCounterValue;

pub use clcb97::SetShaderPerformanceSnapshotCounterValueUpper;

pub use clcb97::EnableShaderPerformanceSnapshotCounter;

pub use clcb97::DisableShaderPerformanceSnapshotCounter;

pub use clcb97::SetShaderPerformanceCounterValueUpper;

pub use clcb97::SetShaderPerformanceCounterValue;

pub use clcb97::SetShaderPerformanceCounterEvent;

pub use clcb97::SetShaderPerformanceCounterControlA;

pub use clcb97::SetShaderPerformanceCounterControlB;

pub use clcb97::SetShaderPerformanceCounterTrapControl;

pub use clcb97::StartShaderPerformanceCounter;

pub use clcb97::StopShaderPerformanceCounter;

pub use clcb97::SetShaderPerformanceCounterSctlFilter;

pub use clcb97::SetShaderPerformanceCounterCoreMioFilter;

pub use clcb97::SetMmeShadowScratch;

pub use clcb97::CallMmeMacro;

pub use clcb97::CallMmeData;
