use crate::ArrayMthd;
use crate::Mthd;

use crate::classes::clcd97::mthd as clcd97;

// parsed class NVCE97

pub use clcd97::SetObject;

pub use clcd97::NoOperation;

pub use clcd97::SetNotifyA;

pub use clcd97::SetNotifyB;

pub use clcd97::Notify;
pub use clcd97::NotifyType;

pub use clcd97::WaitForIdle;

pub use clcd97::LoadMmeInstructionRamPointer;

pub use clcd97::LoadMmeInstructionRam;

pub use clcd97::LoadMmeStartAddressRamPointer;

pub use clcd97::LoadMmeStartAddressRam;

pub use clcd97::SetMmeShadowRamControl;
pub use clcd97::SetMmeShadowRamControlMode;

pub use clcd97::PeerSemaphoreReleaseOffsetUpper;

pub use clcd97::PeerSemaphoreReleaseOffset;

pub use clcd97::SetGlobalRenderEnableA;

pub use clcd97::SetGlobalRenderEnableB;

pub use clcd97::SetGlobalRenderEnableC;
pub use clcd97::SetGlobalRenderEnableCMode;

pub use clcd97::SendGoIdle;

pub use clcd97::PmTrigger;

pub use clcd97::PmTriggerWfi;

pub use clcd97::FeAtomicSequenceBegin;

pub use clcd97::FeAtomicSequenceEnd;

pub use clcd97::SetInstrumentationMethodHeader;

pub use clcd97::SetInstrumentationMethodData;

pub use clcd97::SetReportSemaphorePayloadLower;

pub use clcd97::SetReportSemaphorePayloadUpper;

pub use clcd97::SetReportSemaphoreAddressLower;

pub use clcd97::SetReportSemaphoreAddressUpper;

pub use clcd97::ReportSemaphoreExecute;
pub use clcd97::ReportSemaphoreExecuteOperation;
pub use clcd97::ReportSemaphoreExecutePipelineLocation;
pub use clcd97::ReportSemaphoreExecuteReductionFormat;
pub use clcd97::ReportSemaphoreExecuteReductionOp;
pub use clcd97::ReportSemaphoreExecuteReport;
pub use clcd97::ReportSemaphoreExecuteStructureSize;
pub use clcd97::ReportSemaphoreExecuteTrapType;

pub use clcd97::LineLengthIn;

pub use clcd97::LineCount;

pub use clcd97::OffsetOutUpper;

pub use clcd97::OffsetOut;

pub use clcd97::PitchOut;

pub use clcd97::LaunchDma;
pub use clcd97::LaunchDmaCompletionType;
pub use clcd97::LaunchDmaDstMemoryLayout;
pub use clcd97::LaunchDmaInterruptType;
pub use clcd97::LaunchDmaReductionFormat;
pub use clcd97::LaunchDmaReductionOp;
pub use clcd97::LaunchDmaSemaphoreStructSize;

pub use clcd97::LoadInlineData;

pub use clcd97::SetI2MSemaphoreA;

pub use clcd97::SetI2MSemaphoreB;

pub use clcd97::SetI2MSemaphoreC;

pub use clcd97::SetMmeSwitchState;

pub use clcd97::SetI2MSpareNoop00;

pub use clcd97::SetI2MSpareNoop01;

pub use clcd97::SetI2MSpareNoop02;

pub use clcd97::SetI2MSpareNoop03;

pub use clcd97::RunDsNow;

pub use clcd97::SetOpportunisticEarlyZHysteresis;
pub use clcd97::SetOpportunisticEarlyZHysteresisAccumulatedPrimAreaThreshold;

pub use clcd97::SetGsMode;
pub use clcd97::SetGsModeType;

pub use clcd97::SetAliasedLineWidthEnable;

pub use clcd97::SetApiMandatedEarlyZ;

pub use clcd97::SetGsDmFifo;

pub use clcd97::SetL2CacheControlForRopPrefetchReadRequests;
pub use clcd97::SetL2CacheControlForRopPrefetchReadRequestsPolicy;

pub use clcd97::InvalidateShaderCaches;

pub use clcd97::SetInstanceCount;

pub use clcd97::SetPositionWScaledOffsetEnable;

pub use clcd97::SetMultiView;

pub use clcd97::SetGoIdleTimeout;

pub use clcd97::SetConservativeRasterControl;
pub use clcd97::SetConservativeRasterControlExtraPrimBloat;
pub use clcd97::SetConservativeRasterControlLineAndPointSnapMode;
pub use clcd97::SetConservativeRasterControlTriangleSnapMode;
pub use clcd97::SetConservativeRasterControlUncertaintyRegionSize;

pub use clcd97::SetMmeVersion;

pub use clcd97::SetIndexBufferSizeA;

pub use clcd97::SetIndexBufferSizeB;

pub use clcd97::SetRootTableVisibility;

pub use clcd97::SetDrawControlA;
pub use clcd97::SetDrawControlAInstanceId;
pub use clcd97::SetDrawControlAPrimitiveId;
pub use clcd97::SetDrawControlASplitMode;
pub use clcd97::SetDrawControlATopology;

pub use clcd97::SetDrawControlB;

pub use clcd97::DrawIndexBufferBeginEndA;

pub use clcd97::DrawIndexBufferBeginEndB;

pub use clcd97::DrawVertexArrayBeginEndA;

pub use clcd97::DrawVertexArrayBeginEndB;

pub use clcd97::InvalidateRasterCacheNoWfi;

pub use clcd97::SetVariablePixelRateSampleOrder;

pub use clcd97::SetColorRenderToZetaSurface;

pub use clcd97::SetZcullVisiblePrimOptimization;

pub use clcd97::IncrementSyncPoint;
pub use clcd97::IncrementSyncPointCondition;

pub use clcd97::SetVariablePixelRateShadingTableSelect;
pub use clcd97::SetVariablePixelRateShadingTableSelectSource;

pub use clcd97::SetRootTablePrefetch;

pub use clcd97::FlushAndInvalidateRopMiniCache;

pub use clcd97::SetSurfaceClipIdBlockSize;
pub use clcd97::SetSurfaceClipIdBlockSizeDepth;
pub use clcd97::SetSurfaceClipIdBlockSizeHeight;
pub use clcd97::SetSurfaceClipIdBlockSizeWidth;

pub use clcd97::SetAlphaCircularBufferSize;

pub use clcd97::DecompressSurface;

pub use clcd97::SetZcullRopBypass;

pub use clcd97::SetZcullSubregion;

pub use clcd97::SetRasterBoundingBox;
pub use clcd97::SetRasterBoundingBoxMode;

pub use clcd97::PeerSemaphoreRelease;

pub use clcd97::SetIteratedBlendOptimization;
pub use clcd97::SetIteratedBlendOptimizationNoop;

pub use clcd97::SetZcullSubregionAllocation;
pub use clcd97::SetZcullSubregionAllocationFormat;

pub use clcd97::AssignZcullSubregions;
pub use clcd97::AssignZcullSubregionsAlgorithm;

pub use clcd97::SetPsOutputSampleMaskUsage;
pub use clcd97::SetPsOutputSampleMaskUsageQualifyByAntiAliasEnable;

pub use clcd97::DrawZeroIndex;

pub use clcd97::SetL1Configuration;
pub use clcd97::SetL1ConfigurationDirectlyAddressableMemory;

pub use clcd97::SetRenderEnableControl;

pub use clcd97::SetSpaVersion;

pub use clcd97::SetTimesliceBatchLimit;

pub use clcd97::SetSnapGridLine;
pub use clcd97::SetSnapGridLineLocationsPerPixel;
pub use clcd97::SetSnapGridLineRoundingMode;

pub use clcd97::SetSnapGridNonLine;
pub use clcd97::SetSnapGridNonLineLocationsPerPixel;
pub use clcd97::SetSnapGridNonLineRoundingMode;

pub use clcd97::SetTessellationParameters;
pub use clcd97::SetTessellationParametersDomainType;
pub use clcd97::SetTessellationParametersOutputPrimitives;
pub use clcd97::SetTessellationParametersSpacing;

pub use clcd97::SetTessellationLodU0OrDensity;

pub use clcd97::SetTessellationLodV0OrDetail;

pub use clcd97::SetTessellationLodU1OrW0;

pub use clcd97::SetTessellationLodV1;

pub use clcd97::SetTgLodInteriorU;

pub use clcd97::SetTgLodInteriorV;

pub use clcd97::ReservedTg07;

pub use clcd97::ReservedTg08;

pub use clcd97::ReservedTg09;

pub use clcd97::ReservedTg10;

pub use clcd97::ReservedTg11;

pub use clcd97::ReservedTg12;

pub use clcd97::ReservedTg13;

pub use clcd97::ReservedTg14;

pub use clcd97::ReservedTg15;

pub use clcd97::SetSubtilingPerfKnobA;

pub use clcd97::SetSubtilingPerfKnobB;

pub use clcd97::SetSubtilingPerfKnobC;

pub use clcd97::SetZcullSubregionToReport;

pub use clcd97::SetZcullSubregionReportType;
pub use clcd97::SetZcullSubregionReportTypeType;

pub use clcd97::SetBalancedPrimitiveWorkload;

pub use clcd97::SetMaxPatchesPerBatch;

pub use clcd97::SetRasterEnable;

pub use clcd97::SetStreamOutBufferEnable;

pub use clcd97::SetStreamOutBufferAddressA;

pub use clcd97::SetStreamOutBufferAddressB;

pub use clcd97::SetStreamOutBufferSize;

pub use clcd97::SetStreamOutBufferLoadWritePointer;

pub use clcd97::SetPositionWScaledOffsetScaleA;

pub use clcd97::SetPositionWScaledOffsetScaleB;

pub use clcd97::SetPositionWScaledOffsetReservedA;

pub use clcd97::SetPositionWScaledOffsetReservedB;

pub use clcd97::SetZRopSliceMap;

pub use clcd97::SetRootTableSelector;

pub use clcd97::LoadRootTable;

pub use clcd97::SetMmeMemAddressA;

pub use clcd97::SetMmeMemAddressB;

pub use clcd97::SetMmeDataRamAddress;

pub use clcd97::MmeDmaRead;

pub use clcd97::MmeDmaReadFifoed;

pub use clcd97::MmeDmaWrite;

pub use clcd97::MmeDmaReduction;
pub use clcd97::MmeDmaReductionReductionFormat;
pub use clcd97::MmeDmaReductionReductionOp;
pub use clcd97::MmeDmaReductionReductionSize;

pub use clcd97::MmeDmaSysmembar;

pub use clcd97::MmeDmaSync;

pub use clcd97::SetVertexStreamSizeA;

pub use clcd97::SetVertexStreamSizeB;

pub use clcd97::SetStreamOutControlStream;

pub use clcd97::SetStreamOutControlComponentCount;

pub use clcd97::SetStreamOutControlStride;

pub use clcd97::SetRasterInput;

pub use clcd97::SetStreamOutput;

pub use clcd97::SetDaPrimitiveRestartTopologyChange;

pub use clcd97::SetHybridAntiAliasControl;
pub use clcd97::SetHybridAntiAliasControlCentroid;

pub use clcd97::SetShaderLocalMemoryWindow;

pub use clcd97::SetShaderLocalMemoryA;

pub use clcd97::SetShaderLocalMemoryB;

pub use clcd97::SetShaderLocalMemoryC;

pub use clcd97::SetShaderLocalMemoryD;

pub use clcd97::SetShaderLocalMemoryE;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetColorZeroBandwidthClear {
    pub slot_disable_mask: u32,
}

impl Mthd for SetColorZeroBandwidthClear {
    const ADDR: u16 = 0x07a4;
    const CLASS: u16 = 0xce97;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.slot_disable_mask;
        assert!(field_u32 < (1 << 30));
        val |= field_u32;

        val
    }
}

pub use clcd97::SetZZeroBandwidthClear;

pub use clcd97::SetTextureHeaderVersion;

pub use clcd97::SetStencilZeroBandwidthClear;

pub use clcd97::SetZcullRegionSizeA;

pub use clcd97::SetZcullRegionSizeB;

pub use clcd97::SetZcullRegionSizeC;

pub use clcd97::SetZcullRegionPixelOffsetC;

pub use clcd97::SetCullBeforeFetch;

pub use clcd97::SetZcullRegionLocation;

pub use clcd97::SetZcullRegionAliquots;

pub use clcd97::SetZcullStorageA;

pub use clcd97::SetZcullStorageB;

pub use clcd97::SetZcullStorageC;

pub use clcd97::SetZcullStorageD;

pub use clcd97::SetZtReadOnly;

pub use clcd97::ThrottleSm;

pub use clcd97::SetColorTargetA;

pub use clcd97::SetColorTargetB;

pub use clcd97::SetColorTargetWidth;

pub use clcd97::SetColorTargetHeight;

pub use clcd97::SetColorTargetFormat;
pub use clcd97::SetColorTargetFormatV;

pub use clcd97::SetColorTargetMemory;
pub use clcd97::SetColorTargetMemoryBlockDepth;
pub use clcd97::SetColorTargetMemoryBlockHeight;
pub use clcd97::SetColorTargetMemoryBlockWidth;
pub use clcd97::SetColorTargetMemoryLayout;
pub use clcd97::SetColorTargetMemoryThirdDimensionControl;

pub use clcd97::SetColorTargetThirdDimension;

pub use clcd97::SetColorTargetArrayPitch;

pub use clcd97::SetColorTargetLayer;

pub use clcd97::SetColorTargetCRopSliceMap;

pub use clcd97::SetViewportScaleX;

pub use clcd97::SetViewportScaleY;

pub use clcd97::SetViewportScaleZ;

pub use clcd97::SetViewportOffsetX;

pub use clcd97::SetViewportOffsetY;

pub use clcd97::SetViewportOffsetZ;

pub use clcd97::SetViewportCoordinateSwizzle;
pub use clcd97::SetViewportCoordinateSwizzleW;
pub use clcd97::SetViewportCoordinateSwizzleX;
pub use clcd97::SetViewportCoordinateSwizzleY;
pub use clcd97::SetViewportCoordinateSwizzleZ;

pub use clcd97::SetViewportIncreaseSnapGridPrecision;

pub use clcd97::SetViewportClipHorizontal;

pub use clcd97::SetViewportClipVertical;

pub use clcd97::SetViewportClipMinZ;

pub use clcd97::SetViewportClipMaxZ;

pub use clcd97::SetWindowClipHorizontal;

pub use clcd97::SetWindowClipVertical;

pub use clcd97::SetClipIdExtentX;

pub use clcd97::SetClipIdExtentY;

pub use clcd97::SetMaxStreamOutputGsInstancesPerTask;

pub use clcd97::SetApiVisibleCallLimit;
pub use clcd97::SetApiVisibleCallLimitV;

pub use clcd97::SetStatisticsCounter;

pub use clcd97::SetClearRectHorizontal;

pub use clcd97::SetClearRectVertical;

pub use clcd97::SetVertexArrayStart;

pub use clcd97::DrawVertexArray;

pub use clcd97::SetViewportZClip;
pub use clcd97::SetViewportZClipRange;

pub use clcd97::SetColorClearValue;

pub use clcd97::SetZClearValue;

pub use clcd97::SetShaderCacheControl;

pub use clcd97::ForceTransitionToBeta;

pub use clcd97::SetReduceColorThresholdsEnable;

pub use clcd97::SetStencilClearValue;

pub use clcd97::InvalidateShaderCachesNoWfi;

pub use clcd97::SetZcullSerialization;
pub use clcd97::SetZcullSerializationApplied;

pub use clcd97::SetFrontPolygonMode;
pub use clcd97::SetFrontPolygonModeV;

pub use clcd97::SetBackPolygonMode;
pub use clcd97::SetBackPolygonModeV;

pub use clcd97::SetPolySmooth;

pub use clcd97::SetZcullDirFormat;
pub use clcd97::SetZcullDirFormatZdir;
pub use clcd97::SetZcullDirFormatZformat;

pub use clcd97::SetPolyOffsetPoint;

pub use clcd97::SetPolyOffsetLine;

pub use clcd97::SetPolyOffsetFill;

pub use clcd97::SetPatch;

pub use clcd97::SetIteratedBlend;

pub use clcd97::SetIteratedBlendPass;

pub use clcd97::SetZcullCriterion;
pub use clcd97::SetZcullCriterionSfunc;

pub use clcd97::PixelShaderBarrier;
pub use clcd97::PixelShaderBarrierBarrierLocation;

pub use clcd97::SetSmTimeoutInterval;

pub use clcd97::SetDaPrimitiveRestartVertexArray;

pub use clcd97::MmeDmaWriteMethodBarrier;

pub use clcd97::LoadIteratedBlendInstructionPointer;

pub use clcd97::LoadIteratedBlendInstruction;
pub use clcd97::LoadIteratedBlendInstructionConstantInputSelect;
pub use clcd97::LoadIteratedBlendInstructionOperandASelect;
pub use clcd97::LoadIteratedBlendInstructionOperandBSelect;
pub use clcd97::LoadIteratedBlendInstructionOperandCSelect;
pub use clcd97::LoadIteratedBlendInstructionOperandDSelect;
pub use clcd97::LoadIteratedBlendInstructionOperation;
pub use clcd97::LoadIteratedBlendInstructionOutputSwizzle;
pub use clcd97::LoadIteratedBlendInstructionOutputWriteMask;
pub use clcd97::LoadIteratedBlendInstructionPassOutput;
pub use clcd97::LoadIteratedBlendInstructionTestCc;

pub use clcd97::SetWindowOffsetX;

pub use clcd97::SetWindowOffsetY;

pub use clcd97::SetScissorEnable;

pub use clcd97::SetScissorHorizontal;

pub use clcd97::SetScissorVertical;

pub use clcd97::SetStA;

pub use clcd97::SetStB;

pub use clcd97::SetStBlockSize;
pub use clcd97::SetStBlockSizeDepth;
pub use clcd97::SetStBlockSizeHeight;
pub use clcd97::SetStBlockSizeWidth;

pub use clcd97::SetStArrayPitch;

pub use clcd97::SetVpcPerfKnob;

pub use clcd97::PmLocalTrigger;

pub use clcd97::SetPostZPsImask;

pub use clcd97::SetMultiViewRenderTargetArrayIndexOffset;

pub use clcd97::SetSpareMultiViewRenderTargetArrayIndexOffset;

pub use clcd97::SetConstantColorRendering;

pub use clcd97::SetConstantColorRenderingRed;

pub use clcd97::SetConstantColorRenderingGreen;

pub use clcd97::SetConstantColorRenderingBlue;

pub use clcd97::SetConstantColorRenderingAlpha;

pub use clcd97::SetBackStencilFuncRef;

pub use clcd97::SetBackStencilMask;

pub use clcd97::SetBackStencilFuncMask;

pub use clcd97::SetVertexStreamSubstituteA;

pub use clcd97::SetVertexStreamSubstituteB;

pub use clcd97::SetLineModePolygonClip;
pub use clcd97::SetLineModePolygonClipGeneratedEdge;

pub use clcd97::SetSingleCtWriteControl;

pub use clcd97::SetVtgWarpWatermarks;

pub use clcd97::SetDepthBoundsMin;

pub use clcd97::SetDepthBoundsMax;

pub use clcd97::SetSampleMask;

pub use clcd97::SetColorTargetSampleMask;

pub use clcd97::SetCtMrtEnable;

pub use clcd97::SetNonmultisampledZ;
pub use clcd97::SetNonmultisampledZV;

pub use clcd97::SetTir;
pub use clcd97::SetTirMode;

pub use clcd97::SetAntiAliasRaster;
pub use clcd97::SetAntiAliasRasterSamples;

pub use clcd97::SetSampleMaskX0Y0;

pub use clcd97::SetSampleMaskX1Y0;

pub use clcd97::SetSampleMaskX0Y1;

pub use clcd97::SetSampleMaskX1Y1;

pub use clcd97::SetSurfaceClipIdMemoryA;

pub use clcd97::SetSurfaceClipIdMemoryB;

pub use clcd97::SetTirModulation;
pub use clcd97::SetTirModulationComponentSelect;

pub use clcd97::SetTirModulationFunction;
pub use clcd97::SetTirModulationFunctionSelect;

pub use clcd97::SetBlendOptControl;

pub use clcd97::SetZtA;

pub use clcd97::SetZtB;

pub use clcd97::SetZtFormat;
pub use clcd97::SetZtFormatV;

pub use clcd97::SetZtBlockSize;
pub use clcd97::SetZtBlockSizeDepth;
pub use clcd97::SetZtBlockSizeHeight;
pub use clcd97::SetZtBlockSizeWidth;

pub use clcd97::SetZtArrayPitch;

pub use clcd97::SetSurfaceClipHorizontal;

pub use clcd97::SetSurfaceClipVertical;

pub use clcd97::SetL2CacheControlForVafRequests;
pub use clcd97::SetL2CacheControlForVafRequestsPolicy;

pub use clcd97::SetViewportMulticast;
pub use clcd97::SetViewportMulticastOrder;

pub use clcd97::SetTessellationCutHeight;

pub use clcd97::SetMaxGsInstancesPerTask;

pub use clcd97::SetMaxGsOutputVerticesPerTask;

pub use clcd97::SetReservedSwMethod00;

pub use clcd97::SetGsOutputCbStorageMultiplier;

pub use clcd97::SetBetaCbStorageConstraint;

pub use clcd97::SetTiOutputCbStorageMultiplier;

pub use clcd97::SetAlphaCbStorageConstraint;

pub use clcd97::SetReservedSwMethod01;

pub use clcd97::SetReservedSwMethod02;

pub use clcd97::SetTirModulationCoefficientTable;

pub use clcd97::SetSpareNoop01;

pub use clcd97::SetSpareNoop02;

pub use clcd97::SetSpareNoop03;

pub use clcd97::SetSpareNoop04;

pub use clcd97::SetSpareNoop05;

pub use clcd97::SetSpareNoop06;

pub use clcd97::SetSpareNoop07;

pub use clcd97::SetSpareNoop08;

pub use clcd97::SetSpareNoop09;

pub use clcd97::SetSpareNoop10;

pub use clcd97::SetSpareNoop11;

pub use clcd97::SetSpareNoop12;

pub use clcd97::SetSpareNoop13;

pub use clcd97::SetSpareNoop14;

pub use clcd97::SetSpareNoop15;

pub use clcd97::SetReservedSwMethod03;

pub use clcd97::SetReservedSwMethod04;

pub use clcd97::SetReservedSwMethod05;

pub use clcd97::SetReservedSwMethod06;

pub use clcd97::SetReservedSwMethod07;

pub use clcd97::SetReservedSwMethod08;

pub use clcd97::SetReservedSwMethod09;

pub use clcd97::SetReduceColorThresholdsUnorm8;

pub use clcd97::SetReservedSwMethod10;

pub use clcd97::SetReservedSwMethod11;

pub use clcd97::SetReservedSwMethod12;

pub use clcd97::SetReservedSwMethod13;

pub use clcd97::SetReduceColorThresholdsUnorm10;

pub use clcd97::SetReduceColorThresholdsUnorm16;

pub use clcd97::SetReduceColorThresholdsFp11;

pub use clcd97::SetReduceColorThresholdsFp16;

pub use clcd97::SetReduceColorThresholdsSrgb8;

pub use clcd97::UnbindAll;

pub use clcd97::SetClearSurfaceControl;

pub use clcd97::SetL2CacheControlForRopNoninterlockedReadRequests;
pub use clcd97::SetL2CacheControlForRopNoninterlockedReadRequestsPolicy;

pub use clcd97::SetReservedSwMethod14;

pub use clcd97::SetReservedSwMethod15;

pub use clcd97::NoOperationDataHi;

pub use clcd97::SetDepthBiasControl;

pub use clcd97::PmTriggerEnd;

pub use clcd97::SetVertexIdBase;

pub use clcd97::SetStencilCompression;

pub use clcd97::SetDaOutputAttributeSkipMaskA;

pub use clcd97::SetDaOutputAttributeSkipMaskB;

pub use clcd97::SetTirControl;
pub use clcd97::SetTirControlAlphaToCoverageUseRasterSamples;
pub use clcd97::SetTirControlReduceCoverage;
pub use clcd97::SetTirControlReductionMode;
pub use clcd97::SetTirControlZPassPixelCountUseRasterSamples;

pub use clcd97::SetMutableMethodControl;

pub use clcd97::SetPostPsInitialCoverage;

pub use clcd97::SetFillViaTriangle;
pub use clcd97::SetFillViaTriangleMode;

pub use clcd97::SetBlendPerFormatEnable;

pub use clcd97::FlushPendingWrites;

pub use clcd97::SetConservativeRaster;

pub use clcd97::SetMeshControl;

pub use clcd97::SetMeshShaderA;
pub use clcd97::SetMeshShaderAOutputTopology;

pub use clcd97::SetMeshShaderB;

pub use clcd97::SetMeshInitShader;

pub use clcd97::SetVertexAttributeA;
pub use clcd97::SetVertexAttributeAComponentBitWidths;
pub use clcd97::SetVertexAttributeANumericalType;
pub use clcd97::SetVertexAttributeASource;

pub use clcd97::SetVertexAttributeB;
pub use clcd97::SetVertexAttributeBComponentBitWidths;
pub use clcd97::SetVertexAttributeBNumericalType;
pub use clcd97::SetVertexAttributeBSource;

pub use clcd97::SetAntiAliasSamplePositions;

pub use clcd97::SetOffsetRenderTargetIndex;

pub use clcd97::ForceHeavyweightMethodSync;

pub use clcd97::SetCoverageToColor;

pub use clcd97::DecompressZetaSurface;

pub use clcd97::SetScreenStateMask;

pub use clcd97::SetZtSparse;
pub use clcd97::SetZtSparseUnmappedCompare;

pub use clcd97::SetStSizeA;

pub use clcd97::SetStSizeB;

pub use clcd97::DrawVertexArrayBeginEndInstanceFirst;
pub use clcd97::DrawVertexArrayBeginEndInstanceFirstTopology;

pub use clcd97::DrawVertexArrayBeginEndInstanceSubsequent;
pub use clcd97::DrawVertexArrayBeginEndInstanceSubsequentTopology;

pub use clcd97::SetCtSelect;

pub use clcd97::SetCompressionThreshold;
pub use clcd97::SetCompressionThresholdSamples;

pub use clcd97::SetPixelShaderInterlockControl;
pub use clcd97::SetPixelShaderInterlockControlTileCoalescerFragmentOrder;
pub use clcd97::SetPixelShaderInterlockControlTileCoalescerMode;
pub use clcd97::SetPixelShaderInterlockControlTileCoalescerTileSize;

pub use clcd97::SetZtSizeA;

pub use clcd97::SetZtSizeB;

pub use clcd97::SetZtSizeC;
pub use clcd97::SetZtSizeCControl;

pub use clcd97::SetSamplerBinding;
pub use clcd97::SetSamplerBindingV;

pub use clcd97::DrawAuto;

pub use clcd97::SetPostVtgShaderAttributeSkipMask;

pub use clcd97::SetPixelShaderTicketDispenserValue;

pub use clcd97::SetBackEndCopyA;

pub use clcd97::SetBackEndCopyB;

pub use clcd97::SetBackEndCopyC;

pub use clcd97::SetBackEndCopyD;

pub use clcd97::SetBackEndCopyE;

pub use clcd97::SetCircularBufferSize;

pub use clcd97::SetVtgRegisterWatermarks;

pub use clcd97::InvalidateTextureDataCacheNoWfi;
pub use clcd97::InvalidateTextureDataCacheNoWfiLines;

pub use clcd97::SetL2CacheControlForRopInterlockedReadRequests;
pub use clcd97::SetL2CacheControlForRopInterlockedReadRequestsPolicy;

pub use clcd97::SetDaPrimitiveRestartIndexTopologyChange;

pub use clcd97::SetShadingRateIndexSurfaceAddressA;

pub use clcd97::SetShadingRateIndexSurfaceAddressB;

pub use clcd97::SetShadingRateIndexSurfaceSizeA;

pub use clcd97::SetShadingRateIndexSurfaceSizeB;

pub use clcd97::SetShadingRateIndexSurfaceLayer;

pub use clcd97::SetShadingRateIndexSurfaceArrayPitch;

pub use clcd97::SetShadingRateIndexSurfaceBlockSize;
pub use clcd97::SetShadingRateIndexSurfaceBlockSizeDepth;
pub use clcd97::SetShadingRateIndexSurfaceBlockSizeHeight;
pub use clcd97::SetShadingRateIndexSurfaceBlockSizeWidth;

pub use clcd97::SetShadingRateIndexSurfaceAllocatedSize;

pub use clcd97::ClearZcullRegion;

pub use clcd97::SetDepthTest;

pub use clcd97::SetFillMode;
pub use clcd97::SetFillModeV;

pub use clcd97::SetShadeMode;
pub use clcd97::SetShadeModeV;

pub use clcd97::SetL2CacheControlForRopNoninterlockedWriteRequests;
pub use clcd97::SetL2CacheControlForRopNoninterlockedWriteRequestsPolicy;

pub use clcd97::SetL2CacheControlForRopInterlockedWriteRequests;
pub use clcd97::SetL2CacheControlForRopInterlockedWriteRequestsPolicy;

pub use clcd97::SetAlphaToCoverageDitherControl;
pub use clcd97::SetAlphaToCoverageDitherControlDitherFootprint;

pub use clcd97::SetBlendStatePerTarget;

pub use clcd97::SetDepthWrite;

pub use clcd97::SetAlphaTest;

pub use clcd97::SetInlineIndex4X8Align;

pub use clcd97::DrawInlineIndex4X8;

pub use clcd97::D3DSetCullMode;
pub use clcd97::D3DSetCullModeV;

pub use clcd97::SetDepthFunc;
pub use clcd97::SetDepthFuncV;

pub use clcd97::SetAlphaRef;

pub use clcd97::SetAlphaFunc;
pub use clcd97::SetAlphaFuncV;

pub use clcd97::SetDrawAutoStride;

pub use clcd97::SetBlendConstRed;

pub use clcd97::SetBlendConstGreen;

pub use clcd97::SetBlendConstBlue;

pub use clcd97::SetBlendConstAlpha;

pub use clcd97::InvalidateSamplerCache;
pub use clcd97::InvalidateSamplerCacheLines;

pub use clcd97::InvalidateTextureHeaderCache;
pub use clcd97::InvalidateTextureHeaderCacheLines;

pub use clcd97::InvalidateTextureDataCache;
pub use clcd97::InvalidateTextureDataCacheLines;

pub use clcd97::SetBlendSeparateForAlpha;

pub use clcd97::SetBlendColorOp;
pub use clcd97::SetBlendColorOpV;

pub use clcd97::SetBlendColorSourceCoeff;
pub use clcd97::SetBlendColorSourceCoeffV;

pub use clcd97::SetBlendColorDestCoeff;
pub use clcd97::SetBlendColorDestCoeffV;

pub use clcd97::SetBlendAlphaOp;
pub use clcd97::SetBlendAlphaOpV;

pub use clcd97::SetBlendAlphaSourceCoeff;
pub use clcd97::SetBlendAlphaSourceCoeffV;

pub use clcd97::SetGlobalColorKey;

pub use clcd97::SetBlendAlphaDestCoeff;
pub use clcd97::SetBlendAlphaDestCoeffV;

pub use clcd97::SetSingleRopControl;

pub use clcd97::SetBlend;

pub use clcd97::SetStencilTest;

pub use clcd97::SetStencilOpFail;
pub use clcd97::SetStencilOpFailV;

pub use clcd97::SetStencilOpZfail;
pub use clcd97::SetStencilOpZfailV;

pub use clcd97::SetStencilOpZpass;
pub use clcd97::SetStencilOpZpassV;

pub use clcd97::SetStencilFunc;
pub use clcd97::SetStencilFuncV;

pub use clcd97::SetStencilFuncRef;

pub use clcd97::SetStencilFuncMask;

pub use clcd97::SetStencilMask;

pub use clcd97::SetDrawAutoStart;

pub use clcd97::SetPsSaturate;
pub use clcd97::SetPsSaturateClampRange0;
pub use clcd97::SetPsSaturateClampRange1;
pub use clcd97::SetPsSaturateClampRange2;
pub use clcd97::SetPsSaturateClampRange3;
pub use clcd97::SetPsSaturateClampRange4;
pub use clcd97::SetPsSaturateClampRange5;
pub use clcd97::SetPsSaturateClampRange6;
pub use clcd97::SetPsSaturateClampRange7;

pub use clcd97::SetWindowOrigin;
pub use clcd97::SetWindowOriginMode;

pub use clcd97::SetLineWidthFloat;

pub use clcd97::SetAliasedLineWidthFloat;

pub use clcd97::SetLineMultisampleOverride;

pub use clcd97::InvalidateSamplerCacheNoWfi;
pub use clcd97::InvalidateSamplerCacheNoWfiLines;

pub use clcd97::InvalidateTextureHeaderCacheNoWfi;
pub use clcd97::InvalidateTextureHeaderCacheNoWfiLines;

pub use clcd97::SetGlobalBaseVertexIndex;

pub use clcd97::SetGlobalBaseInstanceIndex;

pub use clcd97::SetPsWarpWatermarks;

pub use clcd97::SetPsRegisterWatermarks;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct InvalidateSamplerCacheByTag {
    pub tag: u32,
}

impl Mthd for InvalidateSamplerCacheByTag {
    const ADDR: u16 = 0x1458;
    const CLASS: u16 = 0xce97;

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
    const CLASS: u16 = 0xce97;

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
    const CLASS: u16 = 0xce97;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.tag;

        val |= field_u32;

        val
    }
}

pub use clcd97::StoreZcull;

pub use clcd97::SetIteratedBlendConstantRed;

pub use clcd97::SetIteratedBlendConstantGreen;

pub use clcd97::SetIteratedBlendConstantBlue;

pub use clcd97::LoadZcull;

pub use clcd97::SetSurfaceClipIdHeight;

pub use clcd97::SetClipIdClearRectHorizontal;

pub use clcd97::SetClipIdClearRectVertical;

pub use clcd97::SetUserClipEnable;

pub use clcd97::SetZpassPixelCount;

pub use clcd97::SetPointSize;

pub use clcd97::SetZcullStats;

pub use clcd97::SetPointSprite;

pub use clcd97::SetShaderExceptions;

pub use clcd97::ClearReportValue;
pub use clcd97::ClearReportValueType;

pub use clcd97::SetAntiAliasEnable;

pub use clcd97::SetZtSelect;

pub use clcd97::SetAntiAliasAlphaControl;
pub use clcd97::SetAntiAliasAlphaControlAlphaToCoverage;
pub use clcd97::SetAntiAliasAlphaControlAlphaToOne;

pub use clcd97::SetRenderEnableA;

pub use clcd97::SetRenderEnableB;

pub use clcd97::SetRenderEnableC;
pub use clcd97::SetRenderEnableCMode;

pub use clcd97::SetTexSamplerPoolA;

pub use clcd97::SetTexSamplerPoolB;

pub use clcd97::SetTexSamplerPoolC;

pub use clcd97::SetSlopeScaleDepthBias;

pub use clcd97::SetAntiAliasedLine;

pub use clcd97::SetTexHeaderPoolA;

pub use clcd97::SetTexHeaderPoolB;

pub use clcd97::SetTexHeaderPoolC;

pub use clcd97::SetActiveZcullRegion;

pub use clcd97::SetTwoSidedStencilTest;

pub use clcd97::SetBackStencilOpFail;
pub use clcd97::SetBackStencilOpFailV;

pub use clcd97::SetBackStencilOpZfail;
pub use clcd97::SetBackStencilOpZfailV;

pub use clcd97::SetBackStencilOpZpass;
pub use clcd97::SetBackStencilOpZpassV;

pub use clcd97::SetBackStencilFunc;
pub use clcd97::SetBackStencilFuncV;

pub use clcd97::SetSrgbWrite;

pub use clcd97::SetDepthBias;

pub use clcd97::SetZcullRegionFormat;
pub use clcd97::SetZcullRegionFormatType;

pub use clcd97::SetRtLayer;
pub use clcd97::SetRtLayerControl;

pub use clcd97::SetAntiAlias;
pub use clcd97::SetAntiAliasSamples;

pub use clcd97::SetEdgeFlag;

pub use clcd97::DrawInlineIndex;

pub use clcd97::SetInlineIndex2X16Align;

pub use clcd97::DrawInlineIndex2X16;

pub use clcd97::SetVertexGlobalBaseOffsetA;

pub use clcd97::SetVertexGlobalBaseOffsetB;

pub use clcd97::SetZcullRegionPixelOffsetA;

pub use clcd97::SetZcullRegionPixelOffsetB;

pub use clcd97::SetPointSpriteSelect;
pub use clcd97::SetPointSpriteSelectOrigin;
pub use clcd97::SetPointSpriteSelectRmode;
pub use clcd97::SetPointSpriteSelectTexture0;
pub use clcd97::SetPointSpriteSelectTexture1;
pub use clcd97::SetPointSpriteSelectTexture2;
pub use clcd97::SetPointSpriteSelectTexture3;
pub use clcd97::SetPointSpriteSelectTexture4;
pub use clcd97::SetPointSpriteSelectTexture5;
pub use clcd97::SetPointSpriteSelectTexture6;
pub use clcd97::SetPointSpriteSelectTexture7;
pub use clcd97::SetPointSpriteSelectTexture8;
pub use clcd97::SetPointSpriteSelectTexture9;

pub use clcd97::SetAttributeDefault;
pub use clcd97::SetAttributeDefaultColorFrontDiffuse;
pub use clcd97::SetAttributeDefaultColorFrontSpecular;
pub use clcd97::SetAttributeDefaultDx9Color0;
pub use clcd97::SetAttributeDefaultDx9Color1ToColor15;
pub use clcd97::SetAttributeDefaultFixedFncTexture;
pub use clcd97::SetAttributeDefaultGenericVector;

pub use clcd97::End;

pub use clcd97::Begin;
pub use clcd97::BeginInstanceId;
pub use clcd97::BeginOp;
pub use clcd97::BeginPrimitiveId;
pub use clcd97::BeginSplitMode;

pub use clcd97::SetVertexIdCopy;

pub use clcd97::AddToPrimitiveId;

pub use clcd97::LoadPrimitiveId;

pub use clcd97::SetShaderBasedCull;

pub use clcd97::SetClassVersion;

pub use clcd97::SetDaPrimitiveRestart;

pub use clcd97::SetDaPrimitiveRestartIndex;

pub use clcd97::SetDaOutput;

pub use clcd97::SetAntiAliasedPoint;

pub use clcd97::SetPointCenterMode;
pub use clcd97::SetPointCenterModeV;

pub use clcd97::SetLineSmoothParameters;
pub use clcd97::SetLineSmoothParametersFalloff;

pub use clcd97::SetLineStipple;

pub use clcd97::SetLineSmoothEdgeTable;

pub use clcd97::SetLineStippleParameters;

pub use clcd97::SetProvokingVertex;
pub use clcd97::SetProvokingVertexV;

pub use clcd97::SetTwoSidedLight;

pub use clcd97::SetPolygonStipple;

pub use clcd97::SetShaderControl;
pub use clcd97::SetShaderControlDefaultPartial;
pub use clcd97::SetShaderControlFp32F2INanBehavior;
pub use clcd97::SetShaderControlFp32NanBehavior;

pub use clcd97::CheckClassVersion;

pub use clcd97::SetSphVersion;

pub use clcd97::CheckSphVersion;

pub use clcd97::SetAlphaToCoverageOverride;
pub use clcd97::SetAlphaToCoverageOverrideQualifyByAntiAliasEnable;
pub use clcd97::SetAlphaToCoverageOverrideQualifyByPsSampleMaskOutput;

pub use clcd97::SetScgGraphicsPriority;

pub use clcd97::SetScgGraphicsSchedulingParameters;

pub use clcd97::SetPolygonStipplePattern;

pub use clcd97::SetAamVersion;

pub use clcd97::CheckAamVersion;

pub use clcd97::SetZtLayer;

pub use clcd97::SetIndexBufferA;

pub use clcd97::SetIndexBufferB;

pub use clcd97::SetIndexBufferE;
pub use clcd97::SetIndexBufferEIndexSize;

pub use clcd97::SetIndexBufferF;

pub use clcd97::DrawIndexBuffer;

pub use clcd97::DrawIndexBuffer32BeginEndInstanceFirst;
pub use clcd97::DrawIndexBuffer32BeginEndInstanceFirstTopology;

pub use clcd97::DrawIndexBuffer16BeginEndInstanceFirst;
pub use clcd97::DrawIndexBuffer16BeginEndInstanceFirstTopology;

pub use clcd97::DrawIndexBuffer8BeginEndInstanceFirst;
pub use clcd97::DrawIndexBuffer8BeginEndInstanceFirstTopology;

pub use clcd97::DrawIndexBuffer32BeginEndInstanceSubsequent;
pub use clcd97::DrawIndexBuffer32BeginEndInstanceSubsequentTopology;

pub use clcd97::DrawIndexBuffer16BeginEndInstanceSubsequent;
pub use clcd97::DrawIndexBuffer16BeginEndInstanceSubsequentTopology;

pub use clcd97::DrawIndexBuffer8BeginEndInstanceSubsequent;
pub use clcd97::DrawIndexBuffer8BeginEndInstanceSubsequentTopology;

pub use clcd97::SetDepthBiasClamp;

pub use clcd97::SetVertexStreamInstanceA;

pub use clcd97::SetVertexStreamInstanceB;

pub use clcd97::SetAttributePointSize;

pub use clcd97::OglSetCull;

pub use clcd97::OglSetFrontFace;
pub use clcd97::OglSetFrontFaceV;

pub use clcd97::OglSetCullFace;
pub use clcd97::OglSetCullFaceV;

pub use clcd97::SetViewportPixel;
pub use clcd97::SetViewportPixelCenter;

pub use clcd97::SetViewportScaleOffset;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct InvalidateSamplerCacheByTagNoWfi {
    pub tag: u32,
}

impl Mthd for InvalidateSamplerCacheByTagNoWfi {
    const ADDR: u16 = 0x1930;
    const CLASS: u16 = 0xce97;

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
    const CLASS: u16 = 0xce97;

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
    const CLASS: u16 = 0xce97;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.tag;

        val |= field_u32;

        val
    }
}

pub use clcd97::SetViewportClipControl;
pub use clcd97::SetViewportClipControlGeometryClip;
pub use clcd97::SetViewportClipControlGeometryGuardband;
pub use clcd97::SetViewportClipControlGeometryGuardbandZ;
pub use clcd97::SetViewportClipControlLinePointCullGuardband;
pub use clcd97::SetViewportClipControlPixelMaxZ;
pub use clcd97::SetViewportClipControlPixelMinZ;
pub use clcd97::SetViewportClipControlZClipRange;

pub use clcd97::SetUserClipOp;
pub use clcd97::SetUserClipOpPlane0;
pub use clcd97::SetUserClipOpPlane1;
pub use clcd97::SetUserClipOpPlane2;
pub use clcd97::SetUserClipOpPlane3;
pub use clcd97::SetUserClipOpPlane4;
pub use clcd97::SetUserClipOpPlane5;
pub use clcd97::SetUserClipOpPlane6;
pub use clcd97::SetUserClipOpPlane7;

pub use clcd97::SetRenderEnableOverride;
pub use clcd97::SetRenderEnableOverrideMode;

pub use clcd97::SetPrimitiveTopologyControl;
pub use clcd97::SetPrimitiveTopologyControlOverride;

pub use clcd97::SetWindowClipEnable;

pub use clcd97::SetWindowClipType;
pub use clcd97::SetWindowClipTypeV;

pub use clcd97::InvalidateZcull;
pub use clcd97::InvalidateZcullV;

pub use clcd97::SetZcull;

pub use clcd97::SetZcullBounds;

pub use clcd97::SetPrimitiveTopology;
pub use clcd97::SetPrimitiveTopologyV;

pub use clcd97::ZcullSync;

pub use clcd97::SetClipIdTest;

pub use clcd97::SetSurfaceClipIdWidth;

pub use clcd97::SetClipId;

pub use clcd97::SetDepthBoundsTest;

pub use clcd97::SetBlendFloatOption;

pub use clcd97::SetLogicOp;

pub use clcd97::SetLogicOpFunc;
pub use clcd97::SetLogicOpFuncV;

pub use clcd97::SetZCompression;

pub use clcd97::ClearSurface;

pub use clcd97::ClearClipIdSurface;

pub use clcd97::SetColorCompression;

pub use clcd97::SetCtWrite;

pub use clcd97::PipeNop;

pub use clcd97::SetSpare00;

pub use clcd97::SetSpare01;

pub use clcd97::SetSpare02;

pub use clcd97::SetSpare03;

pub use clcd97::SetReportSemaphoreA;

pub use clcd97::SetReportSemaphoreB;

pub use clcd97::SetReportSemaphoreC;

pub use clcd97::SetReportSemaphoreD;
pub use clcd97::SetReportSemaphoreDAcquire;
pub use clcd97::SetReportSemaphoreDComparison;
pub use clcd97::SetReportSemaphoreDOperation;
pub use clcd97::SetReportSemaphoreDPipelineLocation;
pub use clcd97::SetReportSemaphoreDReductionFormat;
pub use clcd97::SetReportSemaphoreDReductionOp;
pub use clcd97::SetReportSemaphoreDRelease;
pub use clcd97::SetReportSemaphoreDReport;
pub use clcd97::SetReportSemaphoreDStructureSize;

pub use clcd97::SetVertexStreamAFormat;

pub use clcd97::SetVertexStreamALocationA;

pub use clcd97::SetVertexStreamALocationB;

pub use clcd97::SetVertexStreamAFrequency;

pub use clcd97::SetVertexStreamBFormat;

pub use clcd97::SetVertexStreamBLocationA;

pub use clcd97::SetVertexStreamBLocationB;

pub use clcd97::SetVertexStreamBFrequency;

pub use clcd97::SetBlendPerTargetSeparateForAlpha;

pub use clcd97::SetBlendPerTargetColorOp;
pub use clcd97::SetBlendPerTargetColorOpV;

pub use clcd97::SetBlendPerTargetColorSourceCoeff;
pub use clcd97::SetBlendPerTargetColorSourceCoeffV;

pub use clcd97::SetBlendPerTargetColorDestCoeff;
pub use clcd97::SetBlendPerTargetColorDestCoeffV;

pub use clcd97::SetBlendPerTargetAlphaOp;
pub use clcd97::SetBlendPerTargetAlphaOpV;

pub use clcd97::SetBlendPerTargetAlphaSourceCoeff;
pub use clcd97::SetBlendPerTargetAlphaSourceCoeffV;

pub use clcd97::SetBlendPerTargetAlphaDestCoeff;
pub use clcd97::SetBlendPerTargetAlphaDestCoeffV;

pub use clcd97::SetPipelineShader;
pub use clcd97::SetPipelineShaderType;

pub use clcd97::SetPipelineReservedB;

pub use clcd97::SetPipelineReservedA;

pub use clcd97::SetPipelineRegisterCount;

pub use clcd97::SetPipelineBinding;

pub use clcd97::SetPipelineProgramAddressA;

pub use clcd97::SetPipelineProgramAddressB;

pub use clcd97::SetPipelineProgramPrefetch;

pub use clcd97::SetPipelineReservedE;

pub use clcd97::SetFalcon00;

pub use clcd97::SetFalcon01;

pub use clcd97::SetFalcon02;

pub use clcd97::SetFalcon03;

pub use clcd97::SetFalcon04;

pub use clcd97::SetFalcon05;

pub use clcd97::SetFalcon06;

pub use clcd97::SetFalcon07;

pub use clcd97::SetFalcon08;

pub use clcd97::SetFalcon09;

pub use clcd97::SetFalcon10;

pub use clcd97::SetFalcon11;

pub use clcd97::SetFalcon12;

pub use clcd97::SetFalcon13;

pub use clcd97::SetFalcon14;

pub use clcd97::SetFalcon15;

pub use clcd97::SetFalcon16;

pub use clcd97::SetFalcon17;

pub use clcd97::SetFalcon18;

pub use clcd97::SetFalcon19;

pub use clcd97::SetFalcon20;

pub use clcd97::SetFalcon21;

pub use clcd97::SetFalcon22;

pub use clcd97::SetFalcon23;

pub use clcd97::SetFalcon24;

pub use clcd97::SetFalcon25;

pub use clcd97::SetFalcon26;

pub use clcd97::SetFalcon27;

pub use clcd97::SetFalcon28;

pub use clcd97::SetFalcon29;

pub use clcd97::SetFalcon30;

pub use clcd97::SetFalcon31;

pub use clcd97::SetConstantBufferSelectorA;

pub use clcd97::SetConstantBufferSelectorB;

pub use clcd97::SetConstantBufferSelectorC;

pub use clcd97::LoadConstantBufferOffset;

pub use clcd97::LoadConstantBuffer;

pub use clcd97::BindGroupReservedA;

pub use clcd97::BindGroupReservedB;

pub use clcd97::BindGroupReservedC;

pub use clcd97::BindGroupReservedD;

pub use clcd97::BindGroupConstantBuffer;

pub use clcd97::SetTrapHandlerA;

pub use clcd97::SetTrapHandlerB;

pub use clcd97::SetColorClamp;

pub use clcd97::SetVariablePixelRateShadingControl;

pub use clcd97::SetVariablePixelRateShadingIndexToRateA;
pub use clcd97::SetVariablePixelRateShadingIndexToRateARateIndex0;
pub use clcd97::SetVariablePixelRateShadingIndexToRateARateIndex1;
pub use clcd97::SetVariablePixelRateShadingIndexToRateARateIndex2;
pub use clcd97::SetVariablePixelRateShadingIndexToRateARateIndex3;
pub use clcd97::SetVariablePixelRateShadingIndexToRateARateIndex4;
pub use clcd97::SetVariablePixelRateShadingIndexToRateARateIndex5;
pub use clcd97::SetVariablePixelRateShadingIndexToRateARateIndex6;
pub use clcd97::SetVariablePixelRateShadingIndexToRateARateIndex7;

pub use clcd97::SetVariablePixelRateShadingIndexToRateB;
pub use clcd97::SetVariablePixelRateShadingIndexToRateBRateIndex10;
pub use clcd97::SetVariablePixelRateShadingIndexToRateBRateIndex11;
pub use clcd97::SetVariablePixelRateShadingIndexToRateBRateIndex12;
pub use clcd97::SetVariablePixelRateShadingIndexToRateBRateIndex13;
pub use clcd97::SetVariablePixelRateShadingIndexToRateBRateIndex14;
pub use clcd97::SetVariablePixelRateShadingIndexToRateBRateIndex15;
pub use clcd97::SetVariablePixelRateShadingIndexToRateBRateIndex8;
pub use clcd97::SetVariablePixelRateShadingIndexToRateBRateIndex9;

pub use clcd97::SetVariablePixelRateShadingReservedA;

pub use clcd97::SetShaderPerformanceSnapshotCounterValue;

pub use clcd97::SetShaderPerformanceSnapshotCounterValueUpper;

pub use clcd97::EnableShaderPerformanceSnapshotCounter;

pub use clcd97::DisableShaderPerformanceSnapshotCounter;

pub use clcd97::SetShaderPerformanceCounterValueUpper;

pub use clcd97::SetShaderPerformanceCounterValue;

pub use clcd97::SetShaderPerformanceCounterEvent;

pub use clcd97::SetShaderPerformanceCounterControlA;

pub use clcd97::SetShaderPerformanceCounterControlB;

pub use clcd97::SetShaderPerformanceCounterTrapControl;

pub use clcd97::StartShaderPerformanceCounter;

pub use clcd97::StopShaderPerformanceCounter;

pub use clcd97::SetShaderPerformanceCounterSctlFilter;

pub use clcd97::SetShaderPerformanceCounterCoreMioFilter;

pub use clcd97::SetMmeShadowScratch;

pub use clcd97::CallMmeMacro;

pub use clcd97::CallMmeData;
