use crate::ArrayMthd;
use crate::Mthd;

use crate::classes::clb197::mthd as clb197;

// parsed class NVC097

pub use clb197::SetObject;

pub use clb197::NoOperation;

pub use clb197::SetNotifyA;

pub use clb197::SetNotifyB;

pub use clb197::Notify;
pub use clb197::NotifyType;

pub use clb197::WaitForIdle;

pub use clb197::LoadMmeInstructionRamPointer;

pub use clb197::LoadMmeInstructionRam;

pub use clb197::LoadMmeStartAddressRamPointer;

pub use clb197::LoadMmeStartAddressRam;

pub use clb197::SetMmeShadowRamControl;
pub use clb197::SetMmeShadowRamControlMode;

pub use clb197::PeerSemaphoreReleaseOffsetUpper;

pub use clb197::PeerSemaphoreReleaseOffset;

pub use clb197::SetGlobalRenderEnableA;

pub use clb197::SetGlobalRenderEnableB;

pub use clb197::SetGlobalRenderEnableC;
pub use clb197::SetGlobalRenderEnableCMode;

pub use clb197::SendGoIdle;

pub use clb197::PmTrigger;

pub use clb197::PmTriggerWfi;

pub use clb197::SetInstrumentationMethodHeader;

pub use clb197::SetInstrumentationMethodData;

pub use clb197::LineLengthIn;

pub use clb197::LineCount;

pub use clb197::OffsetOutUpper;

pub use clb197::OffsetOut;

pub use clb197::PitchOut;

pub use clb197::SetDstBlockSize;
pub use clb197::SetDstBlockSizeDepth;
pub use clb197::SetDstBlockSizeHeight;
pub use clb197::SetDstBlockSizeWidth;

pub use clb197::SetDstWidth;

pub use clb197::SetDstHeight;

pub use clb197::SetDstDepth;

pub use clb197::SetDstLayer;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetDstOriginBytesX {
    pub v: u32,
}

impl Mthd for SetDstOriginBytesX {
    const ADDR: u16 = 0x01a8;
    const CLASS: u16 = 0xc097;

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
    const CLASS: u16 = 0xc097;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.v;
        assert!(field_u32 < (1 << 17));
        val |= field_u32;

        val
    }
}

pub use clb197::LaunchDma;
pub use clb197::LaunchDmaCompletionType;
pub use clb197::LaunchDmaDstMemoryLayout;
pub use clb197::LaunchDmaInterruptType;
pub use clb197::LaunchDmaReductionFormat;
pub use clb197::LaunchDmaReductionOp;
pub use clb197::LaunchDmaSemaphoreStructSize;

pub use clb197::LoadInlineData;

pub use clb197::SetI2MSemaphoreA;

pub use clb197::SetI2MSemaphoreB;

pub use clb197::SetI2MSemaphoreC;

pub use clb197::SetI2MSpareNoop00;

pub use clb197::SetI2MSpareNoop01;

pub use clb197::SetI2MSpareNoop02;

pub use clb197::SetI2MSpareNoop03;

pub use clb197::RunDsNow;

pub use clb197::SetOpportunisticEarlyZHysteresis;
pub use clb197::SetOpportunisticEarlyZHysteresisAccumulatedPrimAreaThreshold;

pub use clb197::SetAliasedLineWidthEnable;

pub use clb197::SetApiMandatedEarlyZ;

pub use clb197::SetGsDmFifo;

pub use clb197::SetL2CacheControlForRopPrefetchReadRequests;
pub use clb197::SetL2CacheControlForRopPrefetchReadRequestsPolicy;

pub use clb197::InvalidateShaderCaches;

pub use clb197::IncrementSyncPoint;
pub use clb197::IncrementSyncPointCondition;

pub use clb197::SetPrimCircularBufferThrottle;

pub use clb197::FlushAndInvalidateRopMiniCache;

pub use clb197::SetSurfaceClipIdBlockSize;
pub use clb197::SetSurfaceClipIdBlockSizeDepth;
pub use clb197::SetSurfaceClipIdBlockSizeHeight;
pub use clb197::SetSurfaceClipIdBlockSizeWidth;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetAlphaCircularBufferSize {
    pub cache_lines_per_sm: u32,
}

impl Mthd for SetAlphaCircularBufferSize {
    const ADDR: u16 = 0x02dc;
    const CLASS: u16 = 0xc097;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.cache_lines_per_sm;
        assert!(field_u32 < (1 << 22));
        val |= field_u32;

        val
    }
}

pub use clb197::DecompressSurface;

pub use clb197::SetZcullRopBypass;

pub use clb197::SetZcullSubregion;

pub use clb197::SetRasterBoundingBox;
pub use clb197::SetRasterBoundingBoxMode;

pub use clb197::PeerSemaphoreRelease;

pub use clb197::SetIteratedBlendOptimization;
pub use clb197::SetIteratedBlendOptimizationNoop;

pub use clb197::SetZcullSubregionAllocation;
pub use clb197::SetZcullSubregionAllocationFormat;

pub use clb197::AssignZcullSubregions;
pub use clb197::AssignZcullSubregionsAlgorithm;

pub use clb197::SetPsOutputSampleMaskUsage;
pub use clb197::SetPsOutputSampleMaskUsageQualifyByAntiAliasEnable;

pub use clb197::DrawZeroIndex;

pub use clb197::SetL1Configuration;
pub use clb197::SetL1ConfigurationDirectlyAddressableMemory;

pub use clb197::SetRenderEnableControl;

pub use clb197::SetSpaVersion;

pub use clb197::SetIeeeCleanUpdate;

pub use clb197::SetSnapGridLine;
pub use clb197::SetSnapGridLineLocationsPerPixel;
pub use clb197::SetSnapGridLineRoundingMode;

pub use clb197::SetSnapGridNonLine;
pub use clb197::SetSnapGridNonLineLocationsPerPixel;
pub use clb197::SetSnapGridNonLineRoundingMode;

pub use clb197::SetTessellationParameters;
pub use clb197::SetTessellationParametersDomainType;
pub use clb197::SetTessellationParametersOutputPrimitives;
pub use clb197::SetTessellationParametersSpacing;

pub use clb197::SetTessellationLodU0OrDensity;

pub use clb197::SetTessellationLodV0OrDetail;

pub use clb197::SetTessellationLodU1OrW0;

pub use clb197::SetTessellationLodV1;

pub use clb197::SetTgLodInteriorU;

pub use clb197::SetTgLodInteriorV;

pub use clb197::ReservedTg07;

pub use clb197::ReservedTg08;

pub use clb197::ReservedTg09;

pub use clb197::ReservedTg10;

pub use clb197::ReservedTg11;

pub use clb197::ReservedTg12;

pub use clb197::ReservedTg13;

pub use clb197::ReservedTg14;

pub use clb197::ReservedTg15;

pub use clb197::SetSubtilingPerfKnobA;

pub use clb197::SetSubtilingPerfKnobB;

pub use clb197::SetSubtilingPerfKnobC;

pub use clb197::SetZcullSubregionToReport;

pub use clb197::SetZcullSubregionReportType;
pub use clb197::SetZcullSubregionReportTypeType;

pub use clb197::SetBalancedPrimitiveWorkload;

pub use clb197::SetMaxPatchesPerBatch;

pub use clb197::SetRasterEnable;

pub use clb197::SetStreamOutBufferEnable;

pub use clb197::SetStreamOutBufferAddressA;

pub use clb197::SetStreamOutBufferAddressB;

pub use clb197::SetStreamOutBufferSize;

pub use clb197::SetStreamOutBufferLoadWritePointer;

pub use clb197::SetStreamOutControlStream;

pub use clb197::SetStreamOutControlComponentCount;

pub use clb197::SetStreamOutControlStride;

pub use clb197::SetRasterInput;

pub use clb197::SetStreamOutput;

pub use clb197::SetDaPrimitiveRestartTopologyChange;

pub use clb197::SetAlphaFraction;

pub use clb197::SetHybridAntiAliasControl;
pub use clb197::SetHybridAntiAliasControlCentroid;

pub use clb197::SetShaderLocalMemoryWindow;

pub use clb197::SetShaderLocalMemoryA;

pub use clb197::SetShaderLocalMemoryB;

pub use clb197::SetShaderLocalMemoryC;

pub use clb197::SetShaderLocalMemoryD;

pub use clb197::SetShaderLocalMemoryE;

pub use clb197::SetColorZeroBandwidthClear;

pub use clb197::SetZZeroBandwidthClear;

pub use clb197::SetIsbeSaveRestoreProgram;

pub use clb197::SetZcullRegionSizeA;

pub use clb197::SetZcullRegionSizeB;

pub use clb197::SetZcullRegionSizeC;

pub use clb197::SetZcullRegionPixelOffsetC;

pub use clb197::SetCullBeforeFetch;

pub use clb197::SetZcullRegionLocation;

pub use clb197::SetZcullRegionAliquots;

pub use clb197::SetZcullStorageA;

pub use clb197::SetZcullStorageB;

pub use clb197::SetZcullStorageC;

pub use clb197::SetZcullStorageD;

pub use clb197::SetZtReadOnly;

pub use clb197::SetColorTargetA;

pub use clb197::SetColorTargetB;

pub use clb197::SetColorTargetWidth;

pub use clb197::SetColorTargetHeight;

pub use clb197::SetColorTargetFormat;
pub use clb197::SetColorTargetFormatV;

pub use clb197::SetColorTargetMemory;
pub use clb197::SetColorTargetMemoryBlockDepth;
pub use clb197::SetColorTargetMemoryBlockHeight;
pub use clb197::SetColorTargetMemoryBlockWidth;
pub use clb197::SetColorTargetMemoryLayout;
pub use clb197::SetColorTargetMemoryThirdDimensionControl;

pub use clb197::SetColorTargetThirdDimension;

pub use clb197::SetColorTargetArrayPitch;

pub use clb197::SetColorTargetLayer;

pub use clb197::SetColorTargetMark;

pub use clb197::SetViewportScaleX;

pub use clb197::SetViewportScaleY;

pub use clb197::SetViewportScaleZ;

pub use clb197::SetViewportOffsetX;

pub use clb197::SetViewportOffsetY;

pub use clb197::SetViewportOffsetZ;

pub use clb197::SetViewportCoordinateSwizzle;
pub use clb197::SetViewportCoordinateSwizzleW;
pub use clb197::SetViewportCoordinateSwizzleX;
pub use clb197::SetViewportCoordinateSwizzleY;
pub use clb197::SetViewportCoordinateSwizzleZ;

pub use clb197::SetViewportIncreaseSnapGridPrecision;

pub use clb197::SetViewportClipHorizontal;

pub use clb197::SetViewportClipVertical;

pub use clb197::SetViewportClipMinZ;

pub use clb197::SetViewportClipMaxZ;

pub use clb197::SetWindowClipHorizontal;

pub use clb197::SetWindowClipVertical;

pub use clb197::SetClipIdExtentX;

pub use clb197::SetClipIdExtentY;

pub use clb197::SetMaxStreamOutputGsInstancesPerTask;

pub use clb197::SetApiVisibleCallLimit;
pub use clb197::SetApiVisibleCallLimitV;

pub use clb197::SetStatisticsCounter;

pub use clb197::SetClearRectHorizontal;

pub use clb197::SetClearRectVertical;

pub use clb197::SetVertexArrayStart;

pub use clb197::DrawVertexArray;

pub use clb197::SetViewportZClip;
pub use clb197::SetViewportZClipRange;

pub use clb197::SetColorClearValue;

pub use clb197::SetZClearValue;

pub use clb197::SetShaderCacheControl;

pub use clb197::ForceTransitionToBeta;

pub use clb197::SetReduceColorThresholdsEnable;

pub use clb197::SetStencilClearValue;

pub use clb197::InvalidateShaderCachesNoWfi;

pub use clb197::SetZcullSerialization;
pub use clb197::SetZcullSerializationApplied;

pub use clb197::SetFrontPolygonMode;
pub use clb197::SetFrontPolygonModeV;

pub use clb197::SetBackPolygonMode;
pub use clb197::SetBackPolygonModeV;

pub use clb197::SetPolySmooth;

pub use clb197::SetZtMark;

pub use clb197::SetZcullDirFormat;
pub use clb197::SetZcullDirFormatZdir;
pub use clb197::SetZcullDirFormatZformat;

pub use clb197::SetPolyOffsetPoint;

pub use clb197::SetPolyOffsetLine;

pub use clb197::SetPolyOffsetFill;

pub use clb197::SetPatch;

pub use clb197::SetIteratedBlend;

pub use clb197::SetIteratedBlendPass;

pub use clb197::SetZcullCriterion;
pub use clb197::SetZcullCriterionSfunc;

pub use clb197::PixelShaderBarrier;

pub use clb197::SetSmTimeoutInterval;

pub use clb197::SetDaPrimitiveRestartVertexArray;

pub use clb197::LoadIteratedBlendInstructionPointer;

pub use clb197::LoadIteratedBlendInstruction;
pub use clb197::LoadIteratedBlendInstructionConstantInputSelect;
pub use clb197::LoadIteratedBlendInstructionOperandASelect;
pub use clb197::LoadIteratedBlendInstructionOperandBSelect;
pub use clb197::LoadIteratedBlendInstructionOperandCSelect;
pub use clb197::LoadIteratedBlendInstructionOperandDSelect;
pub use clb197::LoadIteratedBlendInstructionOperation;
pub use clb197::LoadIteratedBlendInstructionOutputSwizzle;
pub use clb197::LoadIteratedBlendInstructionOutputWriteMask;
pub use clb197::LoadIteratedBlendInstructionPassOutput;
pub use clb197::LoadIteratedBlendInstructionTestCc;

pub use clb197::SetWindowOffsetX;

pub use clb197::SetWindowOffsetY;

pub use clb197::SetScissorEnable;

pub use clb197::SetScissorHorizontal;

pub use clb197::SetScissorVertical;

pub use clb197::SetSelectMaxwellTextureHeaders;

pub use clb197::SetVpcPerfKnob;

pub use clb197::PmLocalTrigger;

pub use clb197::SetPostZPsImask;

pub use clb197::SetConstantColorRendering;

pub use clb197::SetConstantColorRenderingRed;

pub use clb197::SetConstantColorRenderingGreen;

pub use clb197::SetConstantColorRenderingBlue;

pub use clb197::SetConstantColorRenderingAlpha;

pub use clb197::SetBackStencilFuncRef;

pub use clb197::SetBackStencilMask;

pub use clb197::SetBackStencilFuncMask;

pub use clb197::SetVertexStreamSubstituteA;

pub use clb197::SetVertexStreamSubstituteB;

pub use clb197::SetLineModePolygonClip;
pub use clb197::SetLineModePolygonClipGeneratedEdge;

pub use clb197::SetSingleCtWriteControl;

pub use clb197::SetVtgWarpWatermarks;

pub use clb197::SetDepthBoundsMin;

pub use clb197::SetDepthBoundsMax;

pub use clb197::SetSampleMask;

pub use clb197::SetColorTargetSampleMask;

pub use clb197::SetCtMrtEnable;

pub use clb197::SetNonmultisampledZ;
pub use clb197::SetNonmultisampledZV;

pub use clb197::SetTir;
pub use clb197::SetTirMode;

pub use clb197::SetAntiAliasRaster;
pub use clb197::SetAntiAliasRasterSamples;

pub use clb197::SetSampleMaskX0Y0;

pub use clb197::SetSampleMaskX1Y0;

pub use clb197::SetSampleMaskX0Y1;

pub use clb197::SetSampleMaskX1Y1;

pub use clb197::SetSurfaceClipIdMemoryA;

pub use clb197::SetSurfaceClipIdMemoryB;

pub use clb197::SetTirModulation;
pub use clb197::SetTirModulationComponentSelect;

pub use clb197::SetTirModulationFunction;
pub use clb197::SetTirModulationFunctionSelect;

pub use clb197::SetBlendOptControl;

pub use clb197::SetZtA;

pub use clb197::SetZtB;

pub use clb197::SetZtFormat;
pub use clb197::SetZtFormatV;

pub use clb197::SetZtBlockSize;
pub use clb197::SetZtBlockSizeDepth;
pub use clb197::SetZtBlockSizeHeight;
pub use clb197::SetZtBlockSizeWidth;

pub use clb197::SetZtArrayPitch;

pub use clb197::SetSurfaceClipHorizontal;

pub use clb197::SetSurfaceClipVertical;

pub use clb197::SetTiledCacheBundleControl;

pub use clb197::SetL2CacheControlForVafRequests;
pub use clb197::SetL2CacheControlForVafRequestsPolicy;

pub use clb197::SetViewportMulticast;
pub use clb197::SetViewportMulticastOrder;

pub use clb197::SetTessellationCutHeight;

pub use clb197::SetMaxGsInstancesPerTask;

pub use clb197::SetMaxGsOutputVerticesPerTask;

pub use clb197::SetReservedSwMethod00;

pub use clb197::SetGsOutputCbStorageMultiplier;

pub use clb197::SetBetaCbStorageConstraint;

pub use clb197::SetTiOutputCbStorageMultiplier;

pub use clb197::SetAlphaCbStorageConstraint;

pub use clb197::SetReservedSwMethod01;

pub use clb197::SetReservedSwMethod02;

pub use clb197::SetTirModulationCoefficientTable;

pub use clb197::SetSpareNoop01;

pub use clb197::SetSpareNoop02;

pub use clb197::SetSpareNoop03;

pub use clb197::SetSpareNoop04;

pub use clb197::SetSpareNoop05;

pub use clb197::SetSpareNoop06;

pub use clb197::SetSpareNoop07;

pub use clb197::SetSpareNoop08;

pub use clb197::SetSpareNoop09;

pub use clb197::SetSpareNoop10;

pub use clb197::SetSpareNoop11;

pub use clb197::SetSpareNoop12;

pub use clb197::SetSpareNoop13;

pub use clb197::SetSpareNoop14;

pub use clb197::SetSpareNoop15;

pub use clb197::SetReservedSwMethod03;

pub use clb197::SetReservedSwMethod04;

pub use clb197::SetReservedSwMethod05;

pub use clb197::SetReservedSwMethod06;

pub use clb197::SetReservedSwMethod07;

pub use clb197::SetReservedSwMethod08;

pub use clb197::SetReservedSwMethod09;

pub use clb197::SetReduceColorThresholdsUnorm8;

pub use clb197::SetReservedSwMethod10;

pub use clb197::SetReservedSwMethod11;

pub use clb197::SetReservedSwMethod12;

pub use clb197::SetReservedSwMethod13;

pub use clb197::SetReduceColorThresholdsUnorm10;

pub use clb197::SetReduceColorThresholdsUnorm16;

pub use clb197::SetReduceColorThresholdsFp11;

pub use clb197::SetReduceColorThresholdsFp16;

pub use clb197::SetReduceColorThresholdsSrgb8;

pub use clb197::UnbindAll;

pub use clb197::SetClearSurfaceControl;

pub use clb197::SetL2CacheControlForRopNoninterlockedReadRequests;
pub use clb197::SetL2CacheControlForRopNoninterlockedReadRequestsPolicy;

pub use clb197::SetReservedSwMethod14;

pub use clb197::SetReservedSwMethod15;

pub use clb197::NoOperationDataHi;

pub use clb197::SetDepthBiasControl;

pub use clb197::PmTriggerEnd;

pub use clb197::SetVertexIdBase;

pub use clb197::SetStencilCompression;

pub use clb197::SetDaOutputAttributeSkipMaskA;

pub use clb197::SetDaOutputAttributeSkipMaskB;

pub use clb197::SetTirControl;
pub use clb197::SetTirControlAlphaToCoverageUseRasterSamples;
pub use clb197::SetTirControlReduceCoverage;
pub use clb197::SetTirControlZPassPixelCountUseRasterSamples;

pub use clb197::SetMutableMethodControl;

pub use clb197::SetPostPsInitialCoverage;

pub use clb197::SetFillViaTriangle;
pub use clb197::SetFillViaTriangleMode;

pub use clb197::SetBlendPerFormatEnable;

pub use clb197::FlushPendingWrites;

pub use clb197::SetConservativeRaster;

pub use clb197::SetVertexAttributeA;
pub use clb197::SetVertexAttributeAComponentBitWidths;
pub use clb197::SetVertexAttributeANumericalType;
pub use clb197::SetVertexAttributeASource;

pub use clb197::SetVertexAttributeB;
pub use clb197::SetVertexAttributeBComponentBitWidths;
pub use clb197::SetVertexAttributeBNumericalType;
pub use clb197::SetVertexAttributeBSource;

pub use clb197::SetAntiAliasSamplePositions;

pub use clb197::SetOffsetRenderTargetIndex;

pub use clb197::ForceHeavyweightMethodSync;

pub use clb197::SetCoverageToColor;

pub use clb197::DecompressZetaSurface;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetScreenStateMask {
    pub mask: u32,
}

impl Mthd for SetScreenStateMask {
    const ADDR: u16 = 0x1204;
    const CLASS: u16 = 0xc097;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.mask;
        assert!(field_u32 < (1 << 4));
        val |= field_u32;

        val
    }
}

pub use clb197::SetZtSparse;
pub use clb197::SetZtSparseUnmappedCompare;

pub use clb197::InvalidateSamplerCacheAll;

pub use clb197::InvalidateTextureHeaderCacheAll;

pub use clb197::DrawVertexArrayBeginEndInstanceFirst;
pub use clb197::DrawVertexArrayBeginEndInstanceFirstTopology;

pub use clb197::DrawVertexArrayBeginEndInstanceSubsequent;
pub use clb197::DrawVertexArrayBeginEndInstanceSubsequentTopology;

pub use clb197::SetCtSelect;

pub use clb197::SetCompressionThreshold;
pub use clb197::SetCompressionThresholdSamples;

pub use clb197::SetPixelShaderInterlockControl;
pub use clb197::SetPixelShaderInterlockControlTileCoalescerFragmentOrder;
pub use clb197::SetPixelShaderInterlockControlTileCoalescerMode;
pub use clb197::SetPixelShaderInterlockControlTileCoalescerTileSize;

pub use clb197::SetZtSizeA;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetZtSizeB {
    pub height: u32,
}

impl Mthd for SetZtSizeB {
    const ADDR: u16 = 0x122c;
    const CLASS: u16 = 0xc097;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.height;
        assert!(field_u32 < (1 << 18));
        val |= field_u32;

        val
    }
}

pub use clb197::SetZtSizeC;
pub use clb197::SetZtSizeCControl;

pub use clb197::SetSamplerBinding;
pub use clb197::SetSamplerBindingV;

pub use clb197::DrawAuto;

pub use clb197::SetPostVtgShaderAttributeSkipMask;

pub use clb197::SetPixelShaderTicketDispenserValue;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetBackEndCopyA {
    pub dwords: u32,
    pub saturate32_enable: bool,
    pub timestamp_enable: bool,
}

impl Mthd for SetBackEndCopyA {
    const ADDR: u16 = 0x1264;
    const CLASS: u16 = 0xc097;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.dwords;
        assert!(field_u32 < (1 << 8));
        val |= field_u32;

        let field_u32 = self.saturate32_enable as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 8;

        let field_u32 = self.timestamp_enable as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 12;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetBackEndCopyB {
    pub src_address_upper: u32,
}

impl Mthd for SetBackEndCopyB {
    const ADDR: u16 = 0x1268;
    const CLASS: u16 = 0xc097;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.src_address_upper;
        assert!(field_u32 < (1 << 8));
        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetBackEndCopyC {
    pub src_address_lower: u32,
}

impl Mthd for SetBackEndCopyC {
    const ADDR: u16 = 0x126c;
    const CLASS: u16 = 0xc097;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.src_address_lower;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetBackEndCopyD {
    pub dest_address_upper: u32,
}

impl Mthd for SetBackEndCopyD {
    const ADDR: u16 = 0x1270;
    const CLASS: u16 = 0xc097;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.dest_address_upper;
        assert!(field_u32 < (1 << 8));
        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetBackEndCopyE {
    pub dest_address_lower: u32,
}

impl Mthd for SetBackEndCopyE {
    const ADDR: u16 = 0x1274;
    const CLASS: u16 = 0xc097;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.dest_address_lower;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetCircularBufferSize {
    pub cache_lines_per_sm: u32,
}

impl Mthd for SetCircularBufferSize {
    const ADDR: u16 = 0x1280;
    const CLASS: u16 = 0xc097;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.cache_lines_per_sm;
        assert!(field_u32 < (1 << 22));
        val |= field_u32;

        val
    }
}

pub use clb197::SetVtgRegisterWatermarks;

pub use clb197::InvalidateTextureDataCacheNoWfi;
pub use clb197::InvalidateTextureDataCacheNoWfiLines;

pub use clb197::SetL2CacheControlForRopInterlockedReadRequests;
pub use clb197::SetL2CacheControlForRopInterlockedReadRequestsPolicy;

pub use clb197::SetDaPrimitiveRestartIndexTopologyChange;

pub use clb197::ClearZcullRegion;

pub use clb197::SetDepthTest;

pub use clb197::SetFillMode;
pub use clb197::SetFillModeV;

pub use clb197::SetShadeMode;
pub use clb197::SetShadeModeV;

pub use clb197::SetL2CacheControlForRopNoninterlockedWriteRequests;
pub use clb197::SetL2CacheControlForRopNoninterlockedWriteRequestsPolicy;

pub use clb197::SetL2CacheControlForRopInterlockedWriteRequests;
pub use clb197::SetL2CacheControlForRopInterlockedWriteRequestsPolicy;

pub use clb197::SetAlphaToCoverageDitherControl;
pub use clb197::SetAlphaToCoverageDitherControlDitherFootprint;

pub use clb197::SetBlendStatePerTarget;

pub use clb197::SetDepthWrite;

pub use clb197::SetAlphaTest;

pub use clb197::SetInlineIndex4X8Align;

pub use clb197::DrawInlineIndex4X8;

pub use clb197::D3DSetCullMode;
pub use clb197::D3DSetCullModeV;

pub use clb197::SetDepthFunc;
pub use clb197::SetDepthFuncV;

pub use clb197::SetAlphaRef;

pub use clb197::SetAlphaFunc;
pub use clb197::SetAlphaFuncV;

pub use clb197::SetDrawAutoStride;

pub use clb197::SetBlendConstRed;

pub use clb197::SetBlendConstGreen;

pub use clb197::SetBlendConstBlue;

pub use clb197::SetBlendConstAlpha;

pub use clb197::InvalidateSamplerCache;
pub use clb197::InvalidateSamplerCacheLines;

pub use clb197::InvalidateTextureHeaderCache;
pub use clb197::InvalidateTextureHeaderCacheLines;

pub use clb197::InvalidateTextureDataCache;
pub use clb197::InvalidateTextureDataCacheLines;

pub use clb197::SetBlendSeparateForAlpha;

pub use clb197::SetBlendColorOp;
pub use clb197::SetBlendColorOpV;

pub use clb197::SetBlendColorSourceCoeff;
pub use clb197::SetBlendColorSourceCoeffV;

pub use clb197::SetBlendColorDestCoeff;
pub use clb197::SetBlendColorDestCoeffV;

pub use clb197::SetBlendAlphaOp;
pub use clb197::SetBlendAlphaOpV;

pub use clb197::SetBlendAlphaSourceCoeff;
pub use clb197::SetBlendAlphaSourceCoeffV;

pub use clb197::SetGlobalColorKey;

pub use clb197::SetBlendAlphaDestCoeff;
pub use clb197::SetBlendAlphaDestCoeffV;

pub use clb197::SetSingleRopControl;

pub use clb197::SetBlend;

pub use clb197::SetStencilTest;

pub use clb197::SetStencilOpFail;
pub use clb197::SetStencilOpFailV;

pub use clb197::SetStencilOpZfail;
pub use clb197::SetStencilOpZfailV;

pub use clb197::SetStencilOpZpass;
pub use clb197::SetStencilOpZpassV;

pub use clb197::SetStencilFunc;
pub use clb197::SetStencilFuncV;

pub use clb197::SetStencilFuncRef;

pub use clb197::SetStencilFuncMask;

pub use clb197::SetStencilMask;

pub use clb197::SetDrawAutoStart;

pub use clb197::SetPsSaturate;
pub use clb197::SetPsSaturateClampRange0;
pub use clb197::SetPsSaturateClampRange1;
pub use clb197::SetPsSaturateClampRange2;
pub use clb197::SetPsSaturateClampRange3;
pub use clb197::SetPsSaturateClampRange4;
pub use clb197::SetPsSaturateClampRange5;
pub use clb197::SetPsSaturateClampRange6;
pub use clb197::SetPsSaturateClampRange7;

pub use clb197::SetWindowOrigin;
pub use clb197::SetWindowOriginMode;

pub use clb197::SetLineWidthFloat;

pub use clb197::SetAliasedLineWidthFloat;

pub use clb197::SetLineMultisampleOverride;

pub use clb197::SetAlphaHysteresis;

pub use clb197::InvalidateSamplerCacheNoWfi;
pub use clb197::InvalidateSamplerCacheNoWfiLines;

pub use clb197::InvalidateTextureHeaderCacheNoWfi;
pub use clb197::InvalidateTextureHeaderCacheNoWfiLines;

pub use clb197::SetGlobalBaseVertexIndex;

pub use clb197::SetGlobalBaseInstanceIndex;

pub use clb197::SetPsWarpWatermarks;

pub use clb197::SetPsRegisterWatermarks;

pub use clb197::StoreZcull;

pub use clb197::SetIteratedBlendConstantRed;

pub use clb197::SetIteratedBlendConstantGreen;

pub use clb197::SetIteratedBlendConstantBlue;

pub use clb197::LoadZcull;

pub use clb197::SetSurfaceClipIdHeight;

pub use clb197::SetClipIdClearRectHorizontal;

pub use clb197::SetClipIdClearRectVertical;

pub use clb197::SetUserClipEnable;

pub use clb197::SetZpassPixelCount;

pub use clb197::SetPointSize;

pub use clb197::SetZcullStats;

pub use clb197::SetPointSprite;

pub use clb197::SetShaderExceptions;

pub use clb197::ClearReportValue;
pub use clb197::ClearReportValueType;

pub use clb197::SetAntiAliasEnable;

pub use clb197::SetZtSelect;

pub use clb197::SetAntiAliasAlphaControl;
pub use clb197::SetAntiAliasAlphaControlAlphaToCoverage;
pub use clb197::SetAntiAliasAlphaControlAlphaToOne;

pub use clb197::SetRenderEnableA;

pub use clb197::SetRenderEnableB;

pub use clb197::SetRenderEnableC;
pub use clb197::SetRenderEnableCMode;

pub use clb197::SetTexSamplerPoolA;

pub use clb197::SetTexSamplerPoolB;

pub use clb197::SetTexSamplerPoolC;

pub use clb197::SetSlopeScaleDepthBias;

pub use clb197::SetAntiAliasedLine;

pub use clb197::SetTexHeaderPoolA;

pub use clb197::SetTexHeaderPoolB;

pub use clb197::SetTexHeaderPoolC;

pub use clb197::SetActiveZcullRegion;

pub use clb197::SetTwoSidedStencilTest;

pub use clb197::SetBackStencilOpFail;
pub use clb197::SetBackStencilOpFailV;

pub use clb197::SetBackStencilOpZfail;
pub use clb197::SetBackStencilOpZfailV;

pub use clb197::SetBackStencilOpZpass;
pub use clb197::SetBackStencilOpZpassV;

pub use clb197::SetBackStencilFunc;
pub use clb197::SetBackStencilFuncV;

pub use clb197::SetSrgbWrite;

pub use clb197::SetDepthBias;

pub use clb197::SetZcullRegionFormat;
pub use clb197::SetZcullRegionFormatType;

pub use clb197::SetRtLayer;
pub use clb197::SetRtLayerControl;

pub use clb197::SetAntiAlias;
pub use clb197::SetAntiAliasSamples;

pub use clb197::SetEdgeFlag;

pub use clb197::DrawInlineIndex;

pub use clb197::SetInlineIndex2X16Align;

pub use clb197::DrawInlineIndex2X16;

pub use clb197::SetVertexGlobalBaseOffsetA;

pub use clb197::SetVertexGlobalBaseOffsetB;

pub use clb197::SetZcullRegionPixelOffsetA;

pub use clb197::SetZcullRegionPixelOffsetB;

pub use clb197::SetPointSpriteSelect;
pub use clb197::SetPointSpriteSelectOrigin;
pub use clb197::SetPointSpriteSelectRmode;
pub use clb197::SetPointSpriteSelectTexture0;
pub use clb197::SetPointSpriteSelectTexture1;
pub use clb197::SetPointSpriteSelectTexture2;
pub use clb197::SetPointSpriteSelectTexture3;
pub use clb197::SetPointSpriteSelectTexture4;
pub use clb197::SetPointSpriteSelectTexture5;
pub use clb197::SetPointSpriteSelectTexture6;
pub use clb197::SetPointSpriteSelectTexture7;
pub use clb197::SetPointSpriteSelectTexture8;
pub use clb197::SetPointSpriteSelectTexture9;

pub use clb197::SetProgramRegionA;

pub use clb197::SetProgramRegionB;

pub use clb197::SetAttributeDefault;
pub use clb197::SetAttributeDefaultColorFrontDiffuse;
pub use clb197::SetAttributeDefaultColorFrontSpecular;
pub use clb197::SetAttributeDefaultDx9Color0;
pub use clb197::SetAttributeDefaultDx9Color1ToColor15;
pub use clb197::SetAttributeDefaultFixedFncTexture;
pub use clb197::SetAttributeDefaultGenericVector;

pub use clb197::End;

pub use clb197::Begin;
pub use clb197::BeginInstanceId;
pub use clb197::BeginOp;
pub use clb197::BeginPrimitiveId;
pub use clb197::BeginSplitMode;

pub use clb197::SetVertexIdCopy;

pub use clb197::AddToPrimitiveId;

pub use clb197::LoadPrimitiveId;

pub use clb197::SetShaderBasedCull;

pub use clb197::SetClassVersion;

pub use clb197::SetDaPrimitiveRestart;

pub use clb197::SetDaPrimitiveRestartIndex;

pub use clb197::SetDaOutput;

pub use clb197::SetAntiAliasedPoint;

pub use clb197::SetPointCenterMode;
pub use clb197::SetPointCenterModeV;

pub use clb197::SetLineSmoothParameters;
pub use clb197::SetLineSmoothParametersFalloff;

pub use clb197::SetLineStipple;

pub use clb197::SetLineSmoothEdgeTable;

pub use clb197::SetLineStippleParameters;

pub use clb197::SetProvokingVertex;
pub use clb197::SetProvokingVertexV;

pub use clb197::SetTwoSidedLight;

pub use clb197::SetPolygonStipple;

pub use clb197::SetShaderControl;
pub use clb197::SetShaderControlDefaultPartial;
pub use clb197::SetShaderControlFp32F2INanBehavior;
pub use clb197::SetShaderControlFp32NanBehavior;

pub use clb197::CheckClassVersion;

pub use clb197::SetSphVersion;

pub use clb197::CheckSphVersion;

pub use clb197::SetAlphaToCoverageOverride;
pub use clb197::SetAlphaToCoverageOverrideQualifyByAntiAliasEnable;
pub use clb197::SetAlphaToCoverageOverrideQualifyByPsSampleMaskOutput;

pub use clb197::SetPolygonStipplePattern;

pub use clb197::SetAamVersion;

pub use clb197::CheckAamVersion;

pub use clb197::SetZtLayer;

pub use clb197::SetIndexBufferA;

pub use clb197::SetIndexBufferB;

pub use clb197::SetIndexBufferC;

pub use clb197::SetIndexBufferD;

pub use clb197::SetIndexBufferE;
pub use clb197::SetIndexBufferEIndexSize;

pub use clb197::SetIndexBufferF;

pub use clb197::DrawIndexBuffer;

pub use clb197::DrawIndexBuffer32BeginEndInstanceFirst;
pub use clb197::DrawIndexBuffer32BeginEndInstanceFirstTopology;

pub use clb197::DrawIndexBuffer16BeginEndInstanceFirst;
pub use clb197::DrawIndexBuffer16BeginEndInstanceFirstTopology;

pub use clb197::DrawIndexBuffer8BeginEndInstanceFirst;
pub use clb197::DrawIndexBuffer8BeginEndInstanceFirstTopology;

pub use clb197::DrawIndexBuffer32BeginEndInstanceSubsequent;
pub use clb197::DrawIndexBuffer32BeginEndInstanceSubsequentTopology;

pub use clb197::DrawIndexBuffer16BeginEndInstanceSubsequent;
pub use clb197::DrawIndexBuffer16BeginEndInstanceSubsequentTopology;

pub use clb197::DrawIndexBuffer8BeginEndInstanceSubsequent;
pub use clb197::DrawIndexBuffer8BeginEndInstanceSubsequentTopology;

pub use clb197::SetDepthBiasClamp;

pub use clb197::SetVertexStreamInstanceA;

pub use clb197::SetVertexStreamInstanceB;

pub use clb197::SetAttributePointSize;

pub use clb197::OglSetCull;

pub use clb197::OglSetFrontFace;
pub use clb197::OglSetFrontFaceV;

pub use clb197::OglSetCullFace;
pub use clb197::OglSetCullFaceV;

pub use clb197::SetViewportPixel;
pub use clb197::SetViewportPixelCenter;

pub use clb197::SetViewportScaleOffset;

pub use clb197::SetViewportClipControl;
pub use clb197::SetViewportClipControlGeometryClip;
pub use clb197::SetViewportClipControlGeometryGuardband;
pub use clb197::SetViewportClipControlGeometryGuardbandZ;
pub use clb197::SetViewportClipControlLinePointCullGuardband;
pub use clb197::SetViewportClipControlPixelMaxZ;
pub use clb197::SetViewportClipControlPixelMinZ;

pub use clb197::SetUserClipOp;
pub use clb197::SetUserClipOpPlane0;
pub use clb197::SetUserClipOpPlane1;
pub use clb197::SetUserClipOpPlane2;
pub use clb197::SetUserClipOpPlane3;
pub use clb197::SetUserClipOpPlane4;
pub use clb197::SetUserClipOpPlane5;
pub use clb197::SetUserClipOpPlane6;
pub use clb197::SetUserClipOpPlane7;

pub use clb197::SetRenderEnableOverride;
pub use clb197::SetRenderEnableOverrideMode;

pub use clb197::SetPrimitiveTopologyControl;
pub use clb197::SetPrimitiveTopologyControlOverride;

pub use clb197::SetWindowClipEnable;

pub use clb197::SetWindowClipType;
pub use clb197::SetWindowClipTypeV;

pub use clb197::InvalidateZcull;
pub use clb197::InvalidateZcullV;

pub use clb197::SetZcull;

pub use clb197::SetZcullBounds;

pub use clb197::SetPrimitiveTopology;
pub use clb197::SetPrimitiveTopologyV;

pub use clb197::ZcullSync;

pub use clb197::SetClipIdTest;

pub use clb197::SetSurfaceClipIdWidth;

pub use clb197::SetClipId;

pub use clb197::SetDepthBoundsTest;

pub use clb197::SetBlendFloatOption;

pub use clb197::SetLogicOp;

pub use clb197::SetLogicOpFunc;
pub use clb197::SetLogicOpFuncV;

pub use clb197::SetZCompression;

pub use clb197::ClearSurface;

pub use clb197::ClearClipIdSurface;

pub use clb197::SetColorCompression;

pub use clb197::SetCtWrite;

pub use clb197::PipeNop;

pub use clb197::SetSpare00;

pub use clb197::SetSpare01;

pub use clb197::SetSpare02;

pub use clb197::SetSpare03;

pub use clb197::SetReportSemaphoreA;

pub use clb197::SetReportSemaphoreB;

pub use clb197::SetReportSemaphoreC;

#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum SetReportSemaphoreDOperation {
    Release = 0x00000000,
    Acquire = 0x00000001,
    ReportOnly = 0x00000002,
    Trap = 0x00000003,
}
#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum SetReportSemaphoreDRelease {
    AfterAllPreceedingReadsComplete = 0x00000000,
    AfterAllPreceedingWritesComplete = 0x00000001,
}
#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum SetReportSemaphoreDAcquire {
    BeforeAnyFollowingWritesStart = 0x00000000,
    BeforeAnyFollowingReadsStart = 0x00000001,
}
#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum SetReportSemaphoreDPipelineLocation {
    None = 0x00000000,
    DataAssembler = 0x00000001,
    VertexShader = 0x00000002,
    TesselationInitShader = 0x00000008,
    TesselationShader = 0x00000009,
    GeometryShader = 0x00000006,
    StreamingOutput = 0x00000005,
    Vpc = 0x00000004,
    Zcull = 0x00000007,
    PixelShader = 0x0000000a,
    DepthTest = 0x0000000c,
    All = 0x0000000f,
}
#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum SetReportSemaphoreDComparison {
    Eq = 0x00000000,
    Ge = 0x00000001,
}
#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum SetReportSemaphoreDReport {
    None = 0x00000000,
    DaVerticesGenerated = 0x00000001,
    DaPrimitivesGenerated = 0x00000003,
    VsInvocations = 0x00000005,
    TiInvocations = 0x0000001b,
    TsInvocations = 0x0000001d,
    TsPrimitivesGenerated = 0x0000001f,
    GsInvocations = 0x00000007,
    GsPrimitivesGenerated = 0x00000009,
    AlphaBetaClocks = 0x00000004,
    VtgPrimitivesOut = 0x00000012,
    TotalStreamingPrimitivesNeededMinusSucceeded = 0x0000001e,
    StreamingPrimitivesSucceeded = 0x0000000b,
    StreamingPrimitivesNeeded = 0x0000000d,
    StreamingPrimitivesNeededMinusSucceeded = 0x00000006,
    StreamingByteCount = 0x0000001a,
    ClipperInvocations = 0x0000000f,
    ClipperPrimitivesGenerated = 0x00000011,
    ZcullStats0 = 0x0000000a,
    ZcullStats1 = 0x0000000c,
    ZcullStats2 = 0x0000000e,
    ZcullStats3 = 0x00000010,
    PsInvocations = 0x00000013,
    ZpassPixelCnt = 0x00000002,
    ZpassPixelCnt64 = 0x00000015,
    TiledZpassPixelCnt64 = 0x00000017,
    IeeeCleanColorTarget = 0x00000018,
    IeeeCleanZetaTarget = 0x00000019,
    BoundingRectangle = 0x0000001c,
}
#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum SetReportSemaphoreDStructureSize {
    FourWords = 0x00000000,
    OneWord = 0x00000001,
}
#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum SetReportSemaphoreDReductionOp {
    RedAdd = 0x00000000,
    RedMin = 0x00000001,
    RedMax = 0x00000002,
    RedInc = 0x00000003,
    RedDec = 0x00000004,
    RedAnd = 0x00000005,
    RedOr = 0x00000006,
    RedXor = 0x00000007,
}
#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum SetReportSemaphoreDReductionFormat {
    Unsigned32 = 0x00000000,
    Signed32 = 0x00000001,
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetReportSemaphoreD {
    pub operation: SetReportSemaphoreDOperation,
    pub release: SetReportSemaphoreDRelease,
    pub acquire: SetReportSemaphoreDAcquire,
    pub pipeline_location: SetReportSemaphoreDPipelineLocation,
    pub comparison: SetReportSemaphoreDComparison,
    pub awaken_enable: bool,
    pub report: SetReportSemaphoreDReport,
    pub structure_size: SetReportSemaphoreDStructureSize,
    pub sub_report: u32,
    pub report_dword_number: u32,
    pub flush_disable: bool,
    pub reduction_enable: bool,
    pub reduction_op: SetReportSemaphoreDReductionOp,
    pub reduction_format: SetReportSemaphoreDReductionFormat,
}

impl Mthd for SetReportSemaphoreD {
    const ADDR: u16 = 0x1b0c;
    const CLASS: u16 = 0xc097;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.operation as u32;
        assert!(field_u32 < (1 << 2));
        val |= field_u32;

        let field_u32 = self.release as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 4;

        let field_u32 = self.acquire as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 8;

        let field_u32 = self.pipeline_location as u32;
        assert!(field_u32 < (1 << 4));
        val |= field_u32 << 12;

        let field_u32 = self.comparison as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 16;

        let field_u32 = self.awaken_enable as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 20;

        let field_u32 = self.report as u32;
        assert!(field_u32 < (1 << 5));
        val |= field_u32 << 23;

        let field_u32 = self.structure_size as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 28;

        let field_u32 = self.sub_report;
        assert!(field_u32 < (1 << 3));
        val |= field_u32 << 5;

        let field_u32 = self.report_dword_number;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 21;

        let field_u32 = self.flush_disable as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 2;

        let field_u32 = self.reduction_enable as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 3;

        let field_u32 = self.reduction_op as u32;
        assert!(field_u32 < (1 << 3));
        val |= field_u32 << 9;

        let field_u32 = self.reduction_format as u32;
        assert!(field_u32 < (1 << 2));
        val |= field_u32 << 17;

        val
    }
}

pub use clb197::SetVertexStreamAFormat;

pub use clb197::SetVertexStreamALocationA;

pub use clb197::SetVertexStreamALocationB;

pub use clb197::SetVertexStreamAFrequency;

pub use clb197::SetVertexStreamBFormat;

pub use clb197::SetVertexStreamBLocationA;

pub use clb197::SetVertexStreamBLocationB;

pub use clb197::SetVertexStreamBFrequency;

pub use clb197::SetBlendPerTargetSeparateForAlpha;

pub use clb197::SetBlendPerTargetColorOp;
pub use clb197::SetBlendPerTargetColorOpV;

pub use clb197::SetBlendPerTargetColorSourceCoeff;
pub use clb197::SetBlendPerTargetColorSourceCoeffV;

pub use clb197::SetBlendPerTargetColorDestCoeff;
pub use clb197::SetBlendPerTargetColorDestCoeffV;

pub use clb197::SetBlendPerTargetAlphaOp;
pub use clb197::SetBlendPerTargetAlphaOpV;

pub use clb197::SetBlendPerTargetAlphaSourceCoeff;
pub use clb197::SetBlendPerTargetAlphaSourceCoeffV;

pub use clb197::SetBlendPerTargetAlphaDestCoeff;
pub use clb197::SetBlendPerTargetAlphaDestCoeffV;

pub use clb197::SetVertexStreamLimitAA;

pub use clb197::SetVertexStreamLimitAB;

pub use clb197::SetVertexStreamLimitBA;

pub use clb197::SetVertexStreamLimitBB;

pub use clb197::SetPipelineShader;
pub use clb197::SetPipelineShaderType;

pub use clb197::SetPipelineProgram;

pub use clb197::SetPipelineReservedA;

pub use clb197::SetPipelineRegisterCount;

pub use clb197::SetPipelineBinding;

pub use clb197::SetPipelineReservedB;

pub use clb197::SetPipelineReservedC;

pub use clb197::SetPipelineReservedD;

pub use clb197::SetPipelineReservedE;

pub use clb197::SetFalcon00;

pub use clb197::SetFalcon01;

pub use clb197::SetFalcon02;

pub use clb197::SetFalcon03;

pub use clb197::SetFalcon04;

pub use clb197::SetFalcon05;

pub use clb197::SetFalcon06;

pub use clb197::SetFalcon07;

pub use clb197::SetFalcon08;

pub use clb197::SetFalcon09;

pub use clb197::SetFalcon10;

pub use clb197::SetFalcon11;

pub use clb197::SetFalcon12;

pub use clb197::SetFalcon13;

pub use clb197::SetFalcon14;

pub use clb197::SetFalcon15;

pub use clb197::SetFalcon16;

pub use clb197::SetFalcon17;

pub use clb197::SetFalcon18;

pub use clb197::SetFalcon19;

pub use clb197::SetFalcon20;

pub use clb197::SetFalcon21;

pub use clb197::SetFalcon22;

pub use clb197::SetFalcon23;

pub use clb197::SetFalcon24;

pub use clb197::SetFalcon25;

pub use clb197::SetFalcon26;

pub use clb197::SetFalcon27;

pub use clb197::SetFalcon28;

pub use clb197::SetFalcon29;

pub use clb197::SetFalcon30;

pub use clb197::SetFalcon31;

pub use clb197::SetConstantBufferSelectorA;

pub use clb197::SetConstantBufferSelectorB;

pub use clb197::SetConstantBufferSelectorC;

pub use clb197::LoadConstantBufferOffset;

pub use clb197::LoadConstantBuffer;

pub use clb197::BindGroupReservedA;

pub use clb197::BindGroupReservedB;

pub use clb197::BindGroupReservedC;

pub use clb197::BindGroupReservedD;

pub use clb197::BindGroupConstantBuffer;

pub use clb197::SetColorClamp;

pub use clb197::SetBindlessTexture;

pub use clb197::SetTrapHandler;

pub use clb197::SetShaderPerformanceCounterValueUpper;

pub use clb197::SetShaderPerformanceCounterValue;

pub use clb197::SetShaderPerformanceCounterEvent;

pub use clb197::SetShaderPerformanceCounterControlA;

pub use clb197::SetShaderPerformanceCounterControlB;

pub use clb197::SetShaderPerformanceCounterTrapControl;

pub use clb197::StartShaderPerformanceCounter;

pub use clb197::StopShaderPerformanceCounter;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetShaderPerformanceCounterSctlFilter {
    pub v: u32,
}

impl Mthd for SetShaderPerformanceCounterSctlFilter {
    const ADDR: u16 = 0x33e8;
    const CLASS: u16 = 0xc097;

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
    const CLASS: u16 = 0xc097;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.v;

        val |= field_u32;

        val
    }
}

pub use clb197::SetMmeShadowScratch;

pub use clb197::CallMmeMacro;

pub use clb197::CallMmeData;
