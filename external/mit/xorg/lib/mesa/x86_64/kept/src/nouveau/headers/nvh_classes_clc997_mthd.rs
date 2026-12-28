use crate::ArrayMthd;
use crate::Mthd;

use crate::classes::clc797::mthd as clc797;

// parsed class NVC997

pub use clc797::SetObject;

pub use clc797::NoOperation;

pub use clc797::SetNotifyA;

pub use clc797::SetNotifyB;

pub use clc797::Notify;
pub use clc797::NotifyType;

pub use clc797::WaitForIdle;

pub use clc797::LoadMmeInstructionRamPointer;

pub use clc797::LoadMmeInstructionRam;

pub use clc797::LoadMmeStartAddressRamPointer;

pub use clc797::LoadMmeStartAddressRam;

pub use clc797::SetMmeShadowRamControl;
pub use clc797::SetMmeShadowRamControlMode;

pub use clc797::PeerSemaphoreReleaseOffsetUpper;

pub use clc797::PeerSemaphoreReleaseOffset;

pub use clc797::SetGlobalRenderEnableA;

pub use clc797::SetGlobalRenderEnableB;

pub use clc797::SetGlobalRenderEnableC;
pub use clc797::SetGlobalRenderEnableCMode;

pub use clc797::SendGoIdle;

pub use clc797::PmTrigger;

pub use clc797::PmTriggerWfi;

pub use clc797::FeAtomicSequenceBegin;

pub use clc797::FeAtomicSequenceEnd;

pub use clc797::SetInstrumentationMethodHeader;

pub use clc797::SetInstrumentationMethodData;

pub use clc797::SetReportSemaphorePayloadLower;

pub use clc797::SetReportSemaphorePayloadUpper;

pub use clc797::SetReportSemaphoreAddressLower;

pub use clc797::SetReportSemaphoreAddressUpper;

pub use clc797::ReportSemaphoreExecute;
pub use clc797::ReportSemaphoreExecuteOperation;
pub use clc797::ReportSemaphoreExecutePipelineLocation;
pub use clc797::ReportSemaphoreExecuteReductionFormat;
pub use clc797::ReportSemaphoreExecuteReductionOp;
pub use clc797::ReportSemaphoreExecuteReport;
pub use clc797::ReportSemaphoreExecuteStructureSize;
pub use clc797::ReportSemaphoreExecuteTrapType;

pub use clc797::LineLengthIn;

pub use clc797::LineCount;

pub use clc797::OffsetOutUpper;

pub use clc797::OffsetOut;

pub use clc797::PitchOut;

pub use clc797::SetDstBlockSize;
pub use clc797::SetDstBlockSizeDepth;
pub use clc797::SetDstBlockSizeHeight;
pub use clc797::SetDstBlockSizeWidth;

pub use clc797::SetDstWidth;

pub use clc797::SetDstHeight;

pub use clc797::SetDstDepth;

pub use clc797::SetDstLayer;

pub use clc797::SetDstOriginBytesX;

pub use clc797::SetDstOriginSamplesY;

pub use clc797::LaunchDma;
pub use clc797::LaunchDmaCompletionType;
pub use clc797::LaunchDmaDstMemoryLayout;
pub use clc797::LaunchDmaInterruptType;
pub use clc797::LaunchDmaReductionFormat;
pub use clc797::LaunchDmaReductionOp;
pub use clc797::LaunchDmaSemaphoreStructSize;

pub use clc797::LoadInlineData;

pub use clc797::SetI2MSemaphoreA;

pub use clc797::SetI2MSemaphoreB;

pub use clc797::SetI2MSemaphoreC;

pub use clc797::SetMmeSwitchState;

pub use clc797::SetI2MSpareNoop00;

pub use clc797::SetI2MSpareNoop01;

pub use clc797::SetI2MSpareNoop02;

pub use clc797::SetI2MSpareNoop03;

pub use clc797::RunDsNow;

pub use clc797::SetOpportunisticEarlyZHysteresis;
pub use clc797::SetOpportunisticEarlyZHysteresisAccumulatedPrimAreaThreshold;

pub use clc797::SetGsMode;
pub use clc797::SetGsModeType;

pub use clc797::SetAliasedLineWidthEnable;

pub use clc797::SetApiMandatedEarlyZ;

pub use clc797::SetGsDmFifo;

pub use clc797::SetL2CacheControlForRopPrefetchReadRequests;
pub use clc797::SetL2CacheControlForRopPrefetchReadRequestsPolicy;

pub use clc797::InvalidateShaderCaches;

pub use clc797::SetInstanceCount;

pub use clc797::SetPositionWScaledOffsetEnable;

pub use clc797::SetMultiView;

pub use clc797::SetGoIdleTimeout;

pub use clc797::SetConservativeRasterControl;
pub use clc797::SetConservativeRasterControlExtraPrimBloat;
pub use clc797::SetConservativeRasterControlLineAndPointSnapMode;
pub use clc797::SetConservativeRasterControlTriangleSnapMode;
pub use clc797::SetConservativeRasterControlUncertaintyRegionSize;

pub use clc797::SetMmeVersion;

pub use clc797::SetIndexBufferSizeA;

pub use clc797::SetIndexBufferSizeB;

pub use clc797::SetRootTableVisibility;

pub use clc797::SetDrawControlA;
pub use clc797::SetDrawControlAInstanceId;
pub use clc797::SetDrawControlAPrimitiveId;
pub use clc797::SetDrawControlASplitMode;
pub use clc797::SetDrawControlATopology;

pub use clc797::SetDrawControlB;

pub use clc797::DrawIndexBufferBeginEndA;

pub use clc797::DrawIndexBufferBeginEndB;

pub use clc797::DrawVertexArrayBeginEndA;

pub use clc797::DrawVertexArrayBeginEndB;

pub use clc797::InvalidateRasterCacheNoWfi;

pub use clc797::SetVariablePixelRateSampleOrder;

pub use clc797::SetColorRenderToZetaSurface;

pub use clc797::SetZcullVisiblePrimOptimization;

pub use clc797::IncrementSyncPoint;
pub use clc797::IncrementSyncPointCondition;

pub use clc797::SetVariablePixelRateShadingTableSelect;
pub use clc797::SetVariablePixelRateShadingTableSelectSource;

pub use clc797::SetRootTablePrefetch;

pub use clc797::FlushAndInvalidateRopMiniCache;

pub use clc797::SetSurfaceClipIdBlockSize;
pub use clc797::SetSurfaceClipIdBlockSizeDepth;
pub use clc797::SetSurfaceClipIdBlockSizeHeight;
pub use clc797::SetSurfaceClipIdBlockSizeWidth;

pub use clc797::SetAlphaCircularBufferSize;

pub use clc797::DecompressSurface;

pub use clc797::SetZcullRopBypass;

pub use clc797::SetZcullSubregion;

pub use clc797::SetRasterBoundingBox;
pub use clc797::SetRasterBoundingBoxMode;

pub use clc797::PeerSemaphoreRelease;

pub use clc797::SetIteratedBlendOptimization;
pub use clc797::SetIteratedBlendOptimizationNoop;

pub use clc797::SetZcullSubregionAllocation;
pub use clc797::SetZcullSubregionAllocationFormat;

pub use clc797::AssignZcullSubregions;
pub use clc797::AssignZcullSubregionsAlgorithm;

pub use clc797::SetPsOutputSampleMaskUsage;
pub use clc797::SetPsOutputSampleMaskUsageQualifyByAntiAliasEnable;

pub use clc797::DrawZeroIndex;

pub use clc797::SetL1Configuration;
pub use clc797::SetL1ConfigurationDirectlyAddressableMemory;

pub use clc797::SetRenderEnableControl;

pub use clc797::SetSpaVersion;

pub use clc797::SetTimesliceBatchLimit;

pub use clc797::SetSnapGridLine;
pub use clc797::SetSnapGridLineLocationsPerPixel;
pub use clc797::SetSnapGridLineRoundingMode;

pub use clc797::SetSnapGridNonLine;
pub use clc797::SetSnapGridNonLineLocationsPerPixel;
pub use clc797::SetSnapGridNonLineRoundingMode;

pub use clc797::SetTessellationParameters;
pub use clc797::SetTessellationParametersDomainType;
pub use clc797::SetTessellationParametersOutputPrimitives;
pub use clc797::SetTessellationParametersSpacing;

pub use clc797::SetTessellationLodU0OrDensity;

pub use clc797::SetTessellationLodV0OrDetail;

pub use clc797::SetTessellationLodU1OrW0;

pub use clc797::SetTessellationLodV1;

pub use clc797::SetTgLodInteriorU;

pub use clc797::SetTgLodInteriorV;

pub use clc797::ReservedTg07;

pub use clc797::ReservedTg08;

pub use clc797::ReservedTg09;

pub use clc797::ReservedTg10;

pub use clc797::ReservedTg11;

pub use clc797::ReservedTg12;

pub use clc797::ReservedTg13;

pub use clc797::ReservedTg14;

pub use clc797::ReservedTg15;

pub use clc797::SetSubtilingPerfKnobA;

pub use clc797::SetSubtilingPerfKnobB;

pub use clc797::SetSubtilingPerfKnobC;

pub use clc797::SetZcullSubregionToReport;

pub use clc797::SetZcullSubregionReportType;
pub use clc797::SetZcullSubregionReportTypeType;

pub use clc797::SetBalancedPrimitiveWorkload;

pub use clc797::SetMaxPatchesPerBatch;

pub use clc797::SetRasterEnable;

pub use clc797::SetStreamOutBufferEnable;

pub use clc797::SetStreamOutBufferAddressA;

pub use clc797::SetStreamOutBufferAddressB;

pub use clc797::SetStreamOutBufferSize;

pub use clc797::SetStreamOutBufferLoadWritePointer;

pub use clc797::SetPositionWScaledOffsetScaleA;

pub use clc797::SetPositionWScaledOffsetScaleB;

pub use clc797::SetPositionWScaledOffsetReservedA;

pub use clc797::SetPositionWScaledOffsetReservedB;

pub use clc797::SetZRopSliceMap;

pub use clc797::SetRootTableSelector;

pub use clc797::LoadRootTable;

pub use clc797::SetMmeMemAddressA;

pub use clc797::SetMmeMemAddressB;

pub use clc797::SetMmeDataRamAddress;

pub use clc797::MmeDmaRead;

pub use clc797::MmeDmaReadFifoed;

pub use clc797::MmeDmaWrite;

pub use clc797::MmeDmaReduction;
pub use clc797::MmeDmaReductionReductionFormat;
pub use clc797::MmeDmaReductionReductionOp;
pub use clc797::MmeDmaReductionReductionSize;

pub use clc797::MmeDmaSysmembar;

pub use clc797::MmeDmaSync;

pub use clc797::SetMmeDataFifoConfig;
pub use clc797::SetMmeDataFifoConfigFifoSize;

pub use clc797::SetVertexStreamSizeA;

pub use clc797::SetVertexStreamSizeB;

pub use clc797::SetStreamOutControlStream;

pub use clc797::SetStreamOutControlComponentCount;

pub use clc797::SetStreamOutControlStride;

pub use clc797::SetRasterInput;

pub use clc797::SetStreamOutput;

pub use clc797::SetDaPrimitiveRestartTopologyChange;

pub use clc797::SetHybridAntiAliasControl;
pub use clc797::SetHybridAntiAliasControlCentroid;

pub use clc797::SetShaderLocalMemoryWindow;

pub use clc797::SetShaderLocalMemoryA;

pub use clc797::SetShaderLocalMemoryB;

pub use clc797::SetShaderLocalMemoryC;

pub use clc797::SetShaderLocalMemoryD;

pub use clc797::SetShaderLocalMemoryE;

pub use clc797::SetColorZeroBandwidthClear;

pub use clc797::SetZZeroBandwidthClear;

pub use clc797::SetStencilZeroBandwidthClear;

pub use clc797::SetZcullRegionSizeA;

pub use clc797::SetZcullRegionSizeB;

pub use clc797::SetZcullRegionSizeC;

pub use clc797::SetZcullRegionPixelOffsetC;

pub use clc797::SetCullBeforeFetch;

pub use clc797::SetZcullRegionLocation;

pub use clc797::SetZcullRegionAliquots;

pub use clc797::SetZcullStorageA;

pub use clc797::SetZcullStorageB;

pub use clc797::SetZcullStorageC;

pub use clc797::SetZcullStorageD;

pub use clc797::SetZtReadOnly;

pub use clc797::ThrottleSm;

pub use clc797::SetColorTargetA;

pub use clc797::SetColorTargetB;

pub use clc797::SetColorTargetWidth;

pub use clc797::SetColorTargetHeight;

pub use clc797::SetColorTargetFormat;
pub use clc797::SetColorTargetFormatV;

pub use clc797::SetColorTargetMemory;
pub use clc797::SetColorTargetMemoryBlockDepth;
pub use clc797::SetColorTargetMemoryBlockHeight;
pub use clc797::SetColorTargetMemoryBlockWidth;
pub use clc797::SetColorTargetMemoryLayout;
pub use clc797::SetColorTargetMemoryThirdDimensionControl;

pub use clc797::SetColorTargetThirdDimension;

pub use clc797::SetColorTargetArrayPitch;

pub use clc797::SetColorTargetLayer;

pub use clc797::SetColorTargetCRopSliceMap;

pub use clc797::SetViewportScaleX;

pub use clc797::SetViewportScaleY;

pub use clc797::SetViewportScaleZ;

pub use clc797::SetViewportOffsetX;

pub use clc797::SetViewportOffsetY;

pub use clc797::SetViewportOffsetZ;

pub use clc797::SetViewportCoordinateSwizzle;
pub use clc797::SetViewportCoordinateSwizzleW;
pub use clc797::SetViewportCoordinateSwizzleX;
pub use clc797::SetViewportCoordinateSwizzleY;
pub use clc797::SetViewportCoordinateSwizzleZ;

pub use clc797::SetViewportIncreaseSnapGridPrecision;

pub use clc797::SetViewportClipHorizontal;

pub use clc797::SetViewportClipVertical;

pub use clc797::SetViewportClipMinZ;

pub use clc797::SetViewportClipMaxZ;

pub use clc797::SetWindowClipHorizontal;

pub use clc797::SetWindowClipVertical;

pub use clc797::SetClipIdExtentX;

pub use clc797::SetClipIdExtentY;

pub use clc797::SetMaxStreamOutputGsInstancesPerTask;

pub use clc797::SetApiVisibleCallLimit;
pub use clc797::SetApiVisibleCallLimitV;

pub use clc797::SetStatisticsCounter;

pub use clc797::SetClearRectHorizontal;

pub use clc797::SetClearRectVertical;

pub use clc797::SetVertexArrayStart;

pub use clc797::DrawVertexArray;

pub use clc797::SetViewportZClip;
pub use clc797::SetViewportZClipRange;

pub use clc797::SetColorClearValue;

pub use clc797::SetZClearValue;

pub use clc797::SetShaderCacheControl;

pub use clc797::ForceTransitionToBeta;

pub use clc797::SetReduceColorThresholdsEnable;

pub use clc797::SetStencilClearValue;

pub use clc797::InvalidateShaderCachesNoWfi;

pub use clc797::SetZcullSerialization;
pub use clc797::SetZcullSerializationApplied;

pub use clc797::SetFrontPolygonMode;
pub use clc797::SetFrontPolygonModeV;

pub use clc797::SetBackPolygonMode;
pub use clc797::SetBackPolygonModeV;

pub use clc797::SetPolySmooth;

pub use clc797::SetZcullDirFormat;
pub use clc797::SetZcullDirFormatZdir;
pub use clc797::SetZcullDirFormatZformat;

pub use clc797::SetPolyOffsetPoint;

pub use clc797::SetPolyOffsetLine;

pub use clc797::SetPolyOffsetFill;

pub use clc797::SetPatch;

pub use clc797::SetIteratedBlend;

pub use clc797::SetIteratedBlendPass;

pub use clc797::SetZcullCriterion;
pub use clc797::SetZcullCriterionSfunc;

pub use clc797::PixelShaderBarrier;
pub use clc797::PixelShaderBarrierBarrierLocation;

pub use clc797::SetSmTimeoutInterval;

pub use clc797::SetDaPrimitiveRestartVertexArray;

pub use clc797::MmeDmaWriteMethodBarrier;

pub use clc797::LoadIteratedBlendInstructionPointer;

pub use clc797::LoadIteratedBlendInstruction;
pub use clc797::LoadIteratedBlendInstructionConstantInputSelect;
pub use clc797::LoadIteratedBlendInstructionOperandASelect;
pub use clc797::LoadIteratedBlendInstructionOperandBSelect;
pub use clc797::LoadIteratedBlendInstructionOperandCSelect;
pub use clc797::LoadIteratedBlendInstructionOperandDSelect;
pub use clc797::LoadIteratedBlendInstructionOperation;
pub use clc797::LoadIteratedBlendInstructionOutputSwizzle;
pub use clc797::LoadIteratedBlendInstructionOutputWriteMask;
pub use clc797::LoadIteratedBlendInstructionPassOutput;
pub use clc797::LoadIteratedBlendInstructionTestCc;

pub use clc797::SetWindowOffsetX;

pub use clc797::SetWindowOffsetY;

pub use clc797::SetScissorEnable;

pub use clc797::SetScissorHorizontal;

pub use clc797::SetScissorVertical;

pub use clc797::SetVpcPerfKnob;

pub use clc797::PmLocalTrigger;

pub use clc797::SetPostZPsImask;

pub use clc797::SetMultiViewRenderTargetArrayIndexOffset;

pub use clc797::SetSpareMultiViewRenderTargetArrayIndexOffset;

pub use clc797::SetConstantColorRendering;

pub use clc797::SetConstantColorRenderingRed;

pub use clc797::SetConstantColorRenderingGreen;

pub use clc797::SetConstantColorRenderingBlue;

pub use clc797::SetConstantColorRenderingAlpha;

pub use clc797::SetBackStencilFuncRef;

pub use clc797::SetBackStencilMask;

pub use clc797::SetBackStencilFuncMask;

pub use clc797::SetVertexStreamSubstituteA;

pub use clc797::SetVertexStreamSubstituteB;

pub use clc797::SetLineModePolygonClip;
pub use clc797::SetLineModePolygonClipGeneratedEdge;

pub use clc797::SetSingleCtWriteControl;

pub use clc797::SetVtgWarpWatermarks;

pub use clc797::SetDepthBoundsMin;

pub use clc797::SetDepthBoundsMax;

pub use clc797::SetSampleMask;

pub use clc797::SetColorTargetSampleMask;

pub use clc797::SetCtMrtEnable;

pub use clc797::SetNonmultisampledZ;
pub use clc797::SetNonmultisampledZV;

pub use clc797::SetTir;
pub use clc797::SetTirMode;

pub use clc797::SetAntiAliasRaster;
pub use clc797::SetAntiAliasRasterSamples;

pub use clc797::SetSampleMaskX0Y0;

pub use clc797::SetSampleMaskX1Y0;

pub use clc797::SetSampleMaskX0Y1;

pub use clc797::SetSampleMaskX1Y1;

pub use clc797::SetSurfaceClipIdMemoryA;

pub use clc797::SetSurfaceClipIdMemoryB;

pub use clc797::SetTirModulation;
pub use clc797::SetTirModulationComponentSelect;

pub use clc797::SetTirModulationFunction;
pub use clc797::SetTirModulationFunctionSelect;

pub use clc797::SetBlendOptControl;

pub use clc797::SetZtA;

pub use clc797::SetZtB;

pub use clc797::SetZtFormat;
pub use clc797::SetZtFormatV;

pub use clc797::SetZtBlockSize;
pub use clc797::SetZtBlockSizeDepth;
pub use clc797::SetZtBlockSizeHeight;
pub use clc797::SetZtBlockSizeWidth;

pub use clc797::SetZtArrayPitch;

pub use clc797::SetSurfaceClipHorizontal;

pub use clc797::SetSurfaceClipVertical;

pub use clc797::SetL2CacheControlForVafRequests;
pub use clc797::SetL2CacheControlForVafRequestsPolicy;

pub use clc797::SetViewportMulticast;
pub use clc797::SetViewportMulticastOrder;

pub use clc797::SetTessellationCutHeight;

pub use clc797::SetMaxGsInstancesPerTask;

pub use clc797::SetMaxGsOutputVerticesPerTask;

pub use clc797::SetReservedSwMethod00;

pub use clc797::SetGsOutputCbStorageMultiplier;

pub use clc797::SetBetaCbStorageConstraint;

pub use clc797::SetTiOutputCbStorageMultiplier;

pub use clc797::SetAlphaCbStorageConstraint;

pub use clc797::SetReservedSwMethod01;

pub use clc797::SetReservedSwMethod02;

pub use clc797::SetTirModulationCoefficientTable;

pub use clc797::SetSpareNoop01;

pub use clc797::SetSpareNoop02;

pub use clc797::SetSpareNoop03;

pub use clc797::SetSpareNoop04;

pub use clc797::SetSpareNoop05;

pub use clc797::SetSpareNoop06;

pub use clc797::SetSpareNoop07;

pub use clc797::SetSpareNoop08;

pub use clc797::SetSpareNoop09;

pub use clc797::SetSpareNoop10;

pub use clc797::SetSpareNoop11;

pub use clc797::SetSpareNoop12;

pub use clc797::SetSpareNoop13;

pub use clc797::SetSpareNoop14;

pub use clc797::SetSpareNoop15;

pub use clc797::SetReservedSwMethod03;

pub use clc797::SetReservedSwMethod04;

pub use clc797::SetReservedSwMethod05;

pub use clc797::SetReservedSwMethod06;

pub use clc797::SetReservedSwMethod07;

pub use clc797::SetReservedSwMethod08;

pub use clc797::SetReservedSwMethod09;

pub use clc797::SetReduceColorThresholdsUnorm8;

pub use clc797::SetReservedSwMethod10;

pub use clc797::SetReservedSwMethod11;

pub use clc797::SetReservedSwMethod12;

pub use clc797::SetReservedSwMethod13;

pub use clc797::SetReduceColorThresholdsUnorm10;

pub use clc797::SetReduceColorThresholdsUnorm16;

pub use clc797::SetReduceColorThresholdsFp11;

pub use clc797::SetReduceColorThresholdsFp16;

pub use clc797::SetReduceColorThresholdsSrgb8;

pub use clc797::UnbindAll;

pub use clc797::SetClearSurfaceControl;

pub use clc797::SetL2CacheControlForRopNoninterlockedReadRequests;
pub use clc797::SetL2CacheControlForRopNoninterlockedReadRequestsPolicy;

pub use clc797::SetReservedSwMethod14;

pub use clc797::SetReservedSwMethod15;

pub use clc797::NoOperationDataHi;

pub use clc797::SetDepthBiasControl;

pub use clc797::PmTriggerEnd;

pub use clc797::SetVertexIdBase;

pub use clc797::SetStencilCompression;

pub use clc797::SetDaOutputAttributeSkipMaskA;

pub use clc797::SetDaOutputAttributeSkipMaskB;

pub use clc797::SetTirControl;
pub use clc797::SetTirControlAlphaToCoverageUseRasterSamples;
pub use clc797::SetTirControlReduceCoverage;
pub use clc797::SetTirControlReductionMode;
pub use clc797::SetTirControlZPassPixelCountUseRasterSamples;

pub use clc797::SetMutableMethodControl;

pub use clc797::SetPostPsInitialCoverage;

pub use clc797::SetFillViaTriangle;
pub use clc797::SetFillViaTriangleMode;

pub use clc797::SetBlendPerFormatEnable;

pub use clc797::FlushPendingWrites;

pub use clc797::SetConservativeRaster;

pub use clc797::SetMeshControl;

pub use clc797::SetMeshShaderA;
pub use clc797::SetMeshShaderAOutputTopology;

pub use clc797::SetMeshShaderB;

pub use clc797::SetMeshInitShader;

pub use clc797::SetVertexAttributeA;
pub use clc797::SetVertexAttributeAComponentBitWidths;
pub use clc797::SetVertexAttributeANumericalType;
pub use clc797::SetVertexAttributeASource;

pub use clc797::SetVertexAttributeB;
pub use clc797::SetVertexAttributeBComponentBitWidths;
pub use clc797::SetVertexAttributeBNumericalType;
pub use clc797::SetVertexAttributeBSource;

pub use clc797::SetAntiAliasSamplePositions;

pub use clc797::SetOffsetRenderTargetIndex;

pub use clc797::ForceHeavyweightMethodSync;

pub use clc797::SetCoverageToColor;

pub use clc797::DecompressZetaSurface;

pub use clc797::SetScreenStateMask;

pub use clc797::SetZtSparse;
pub use clc797::SetZtSparseUnmappedCompare;

pub use clc797::DrawVertexArrayBeginEndInstanceFirst;
pub use clc797::DrawVertexArrayBeginEndInstanceFirstTopology;

pub use clc797::DrawVertexArrayBeginEndInstanceSubsequent;
pub use clc797::DrawVertexArrayBeginEndInstanceSubsequentTopology;

pub use clc797::SetCtSelect;

pub use clc797::SetCompressionThreshold;
pub use clc797::SetCompressionThresholdSamples;

pub use clc797::SetPixelShaderInterlockControl;
pub use clc797::SetPixelShaderInterlockControlTileCoalescerFragmentOrder;
pub use clc797::SetPixelShaderInterlockControlTileCoalescerMode;
pub use clc797::SetPixelShaderInterlockControlTileCoalescerTileSize;

pub use clc797::SetZtSizeA;

pub use clc797::SetZtSizeB;

pub use clc797::SetZtSizeC;
pub use clc797::SetZtSizeCControl;

pub use clc797::SetSamplerBinding;
pub use clc797::SetSamplerBindingV;

pub use clc797::DrawAuto;

pub use clc797::SetPostVtgShaderAttributeSkipMask;

pub use clc797::SetPixelShaderTicketDispenserValue;

pub use clc797::SetBackEndCopyA;

pub use clc797::SetBackEndCopyB;

pub use clc797::SetBackEndCopyC;

pub use clc797::SetBackEndCopyD;

pub use clc797::SetBackEndCopyE;

pub use clc797::SetCircularBufferSize;

pub use clc797::SetVtgRegisterWatermarks;

pub use clc797::InvalidateTextureDataCacheNoWfi;
pub use clc797::InvalidateTextureDataCacheNoWfiLines;

pub use clc797::SetL2CacheControlForRopInterlockedReadRequests;
pub use clc797::SetL2CacheControlForRopInterlockedReadRequestsPolicy;

pub use clc797::SetDaPrimitiveRestartIndexTopologyChange;

pub use clc797::SetShadingRateIndexSurfaceAddressA;

pub use clc797::SetShadingRateIndexSurfaceAddressB;

pub use clc797::SetShadingRateIndexSurfaceSizeA;

pub use clc797::SetShadingRateIndexSurfaceSizeB;

pub use clc797::SetShadingRateIndexSurfaceLayer;

pub use clc797::SetShadingRateIndexSurfaceArrayPitch;

pub use clc797::SetShadingRateIndexSurfaceBlockSize;
pub use clc797::SetShadingRateIndexSurfaceBlockSizeDepth;
pub use clc797::SetShadingRateIndexSurfaceBlockSizeHeight;
pub use clc797::SetShadingRateIndexSurfaceBlockSizeWidth;

pub use clc797::SetShadingRateIndexSurfaceAllocatedSize;

pub use clc797::ClearZcullRegion;

pub use clc797::SetDepthTest;

pub use clc797::SetFillMode;
pub use clc797::SetFillModeV;

pub use clc797::SetShadeMode;
pub use clc797::SetShadeModeV;

pub use clc797::SetL2CacheControlForRopNoninterlockedWriteRequests;
pub use clc797::SetL2CacheControlForRopNoninterlockedWriteRequestsPolicy;

pub use clc797::SetL2CacheControlForRopInterlockedWriteRequests;
pub use clc797::SetL2CacheControlForRopInterlockedWriteRequestsPolicy;

pub use clc797::SetAlphaToCoverageDitherControl;
pub use clc797::SetAlphaToCoverageDitherControlDitherFootprint;

pub use clc797::SetBlendStatePerTarget;

pub use clc797::SetDepthWrite;

pub use clc797::SetAlphaTest;

pub use clc797::SetInlineIndex4X8Align;

pub use clc797::DrawInlineIndex4X8;

pub use clc797::D3DSetCullMode;
pub use clc797::D3DSetCullModeV;

pub use clc797::SetDepthFunc;
pub use clc797::SetDepthFuncV;

pub use clc797::SetAlphaRef;

pub use clc797::SetAlphaFunc;
pub use clc797::SetAlphaFuncV;

pub use clc797::SetDrawAutoStride;

pub use clc797::SetBlendConstRed;

pub use clc797::SetBlendConstGreen;

pub use clc797::SetBlendConstBlue;

pub use clc797::SetBlendConstAlpha;

pub use clc797::InvalidateSamplerCache;
pub use clc797::InvalidateSamplerCacheLines;

pub use clc797::InvalidateTextureHeaderCache;
pub use clc797::InvalidateTextureHeaderCacheLines;

pub use clc797::InvalidateTextureDataCache;
pub use clc797::InvalidateTextureDataCacheLines;

pub use clc797::SetBlendSeparateForAlpha;

pub use clc797::SetBlendColorOp;
pub use clc797::SetBlendColorOpV;

pub use clc797::SetBlendColorSourceCoeff;
pub use clc797::SetBlendColorSourceCoeffV;

pub use clc797::SetBlendColorDestCoeff;
pub use clc797::SetBlendColorDestCoeffV;

pub use clc797::SetBlendAlphaOp;
pub use clc797::SetBlendAlphaOpV;

pub use clc797::SetBlendAlphaSourceCoeff;
pub use clc797::SetBlendAlphaSourceCoeffV;

pub use clc797::SetGlobalColorKey;

pub use clc797::SetBlendAlphaDestCoeff;
pub use clc797::SetBlendAlphaDestCoeffV;

pub use clc797::SetSingleRopControl;

pub use clc797::SetBlend;

pub use clc797::SetStencilTest;

pub use clc797::SetStencilOpFail;
pub use clc797::SetStencilOpFailV;

pub use clc797::SetStencilOpZfail;
pub use clc797::SetStencilOpZfailV;

pub use clc797::SetStencilOpZpass;
pub use clc797::SetStencilOpZpassV;

pub use clc797::SetStencilFunc;
pub use clc797::SetStencilFuncV;

pub use clc797::SetStencilFuncRef;

pub use clc797::SetStencilFuncMask;

pub use clc797::SetStencilMask;

pub use clc797::SetDrawAutoStart;

pub use clc797::SetPsSaturate;
pub use clc797::SetPsSaturateClampRange0;
pub use clc797::SetPsSaturateClampRange1;
pub use clc797::SetPsSaturateClampRange2;
pub use clc797::SetPsSaturateClampRange3;
pub use clc797::SetPsSaturateClampRange4;
pub use clc797::SetPsSaturateClampRange5;
pub use clc797::SetPsSaturateClampRange6;
pub use clc797::SetPsSaturateClampRange7;

pub use clc797::SetWindowOrigin;
pub use clc797::SetWindowOriginMode;

pub use clc797::SetLineWidthFloat;

pub use clc797::SetAliasedLineWidthFloat;

pub use clc797::SetLineMultisampleOverride;

pub use clc797::InvalidateSamplerCacheNoWfi;
pub use clc797::InvalidateSamplerCacheNoWfiLines;

pub use clc797::InvalidateTextureHeaderCacheNoWfi;
pub use clc797::InvalidateTextureHeaderCacheNoWfiLines;

pub use clc797::SetGlobalBaseVertexIndex;

pub use clc797::SetGlobalBaseInstanceIndex;

pub use clc797::SetPsWarpWatermarks;

pub use clc797::SetPsRegisterWatermarks;

pub use clc797::StoreZcull;

pub use clc797::SetIteratedBlendConstantRed;

pub use clc797::SetIteratedBlendConstantGreen;

pub use clc797::SetIteratedBlendConstantBlue;

pub use clc797::LoadZcull;

pub use clc797::SetSurfaceClipIdHeight;

pub use clc797::SetClipIdClearRectHorizontal;

pub use clc797::SetClipIdClearRectVertical;

pub use clc797::SetUserClipEnable;

pub use clc797::SetZpassPixelCount;

pub use clc797::SetPointSize;

pub use clc797::SetZcullStats;

pub use clc797::SetPointSprite;

pub use clc797::SetShaderExceptions;

pub use clc797::ClearReportValue;
pub use clc797::ClearReportValueType;

pub use clc797::SetAntiAliasEnable;

pub use clc797::SetZtSelect;

pub use clc797::SetAntiAliasAlphaControl;
pub use clc797::SetAntiAliasAlphaControlAlphaToCoverage;
pub use clc797::SetAntiAliasAlphaControlAlphaToOne;

pub use clc797::SetRenderEnableA;

pub use clc797::SetRenderEnableB;

pub use clc797::SetRenderEnableC;
pub use clc797::SetRenderEnableCMode;

pub use clc797::SetTexSamplerPoolA;

pub use clc797::SetTexSamplerPoolB;

pub use clc797::SetTexSamplerPoolC;

pub use clc797::SetSlopeScaleDepthBias;

pub use clc797::SetAntiAliasedLine;

pub use clc797::SetTexHeaderPoolA;

pub use clc797::SetTexHeaderPoolB;

pub use clc797::SetTexHeaderPoolC;

pub use clc797::SetActiveZcullRegion;

pub use clc797::SetTwoSidedStencilTest;

pub use clc797::SetBackStencilOpFail;
pub use clc797::SetBackStencilOpFailV;

pub use clc797::SetBackStencilOpZfail;
pub use clc797::SetBackStencilOpZfailV;

pub use clc797::SetBackStencilOpZpass;
pub use clc797::SetBackStencilOpZpassV;

pub use clc797::SetBackStencilFunc;
pub use clc797::SetBackStencilFuncV;

pub use clc797::SetSrgbWrite;

pub use clc797::SetDepthBias;

pub use clc797::SetZcullRegionFormat;
pub use clc797::SetZcullRegionFormatType;

pub use clc797::SetRtLayer;
pub use clc797::SetRtLayerControl;

pub use clc797::SetAntiAlias;
pub use clc797::SetAntiAliasSamples;

pub use clc797::SetEdgeFlag;

pub use clc797::DrawInlineIndex;

pub use clc797::SetInlineIndex2X16Align;

pub use clc797::DrawInlineIndex2X16;

pub use clc797::SetVertexGlobalBaseOffsetA;

pub use clc797::SetVertexGlobalBaseOffsetB;

pub use clc797::SetZcullRegionPixelOffsetA;

pub use clc797::SetZcullRegionPixelOffsetB;

pub use clc797::SetPointSpriteSelect;
pub use clc797::SetPointSpriteSelectOrigin;
pub use clc797::SetPointSpriteSelectRmode;
pub use clc797::SetPointSpriteSelectTexture0;
pub use clc797::SetPointSpriteSelectTexture1;
pub use clc797::SetPointSpriteSelectTexture2;
pub use clc797::SetPointSpriteSelectTexture3;
pub use clc797::SetPointSpriteSelectTexture4;
pub use clc797::SetPointSpriteSelectTexture5;
pub use clc797::SetPointSpriteSelectTexture6;
pub use clc797::SetPointSpriteSelectTexture7;
pub use clc797::SetPointSpriteSelectTexture8;
pub use clc797::SetPointSpriteSelectTexture9;

pub use clc797::SetAttributeDefault;
pub use clc797::SetAttributeDefaultColorFrontDiffuse;
pub use clc797::SetAttributeDefaultColorFrontSpecular;
pub use clc797::SetAttributeDefaultDx9Color0;
pub use clc797::SetAttributeDefaultDx9Color1ToColor15;
pub use clc797::SetAttributeDefaultFixedFncTexture;
pub use clc797::SetAttributeDefaultGenericVector;

pub use clc797::End;

pub use clc797::Begin;
pub use clc797::BeginInstanceId;
pub use clc797::BeginOp;
pub use clc797::BeginPrimitiveId;
pub use clc797::BeginSplitMode;

pub use clc797::SetVertexIdCopy;

pub use clc797::AddToPrimitiveId;

pub use clc797::LoadPrimitiveId;

pub use clc797::SetShaderBasedCull;

pub use clc797::SetClassVersion;

pub use clc797::SetDaPrimitiveRestart;

pub use clc797::SetDaPrimitiveRestartIndex;

pub use clc797::SetDaOutput;

pub use clc797::SetAntiAliasedPoint;

pub use clc797::SetPointCenterMode;
pub use clc797::SetPointCenterModeV;

pub use clc797::SetLineSmoothParameters;
pub use clc797::SetLineSmoothParametersFalloff;

pub use clc797::SetLineStipple;

pub use clc797::SetLineSmoothEdgeTable;

pub use clc797::SetLineStippleParameters;

pub use clc797::SetProvokingVertex;
pub use clc797::SetProvokingVertexV;

pub use clc797::SetTwoSidedLight;

pub use clc797::SetPolygonStipple;

pub use clc797::SetShaderControl;
pub use clc797::SetShaderControlDefaultPartial;
pub use clc797::SetShaderControlFp32F2INanBehavior;
pub use clc797::SetShaderControlFp32NanBehavior;

pub use clc797::CheckClassVersion;

pub use clc797::SetSphVersion;

pub use clc797::CheckSphVersion;

pub use clc797::SetAlphaToCoverageOverride;
pub use clc797::SetAlphaToCoverageOverrideQualifyByAntiAliasEnable;
pub use clc797::SetAlphaToCoverageOverrideQualifyByPsSampleMaskOutput;

pub use clc797::SetScgGraphicsPriority;

pub use clc797::SetScgGraphicsSchedulingParameters;

pub use clc797::SetPolygonStipplePattern;

pub use clc797::SetAamVersion;

pub use clc797::CheckAamVersion;

pub use clc797::SetZtLayer;

pub use clc797::SetIndexBufferA;

pub use clc797::SetIndexBufferB;

pub use clc797::SetIndexBufferE;
pub use clc797::SetIndexBufferEIndexSize;

pub use clc797::SetIndexBufferF;

pub use clc797::DrawIndexBuffer;

pub use clc797::DrawIndexBuffer32BeginEndInstanceFirst;
pub use clc797::DrawIndexBuffer32BeginEndInstanceFirstTopology;

pub use clc797::DrawIndexBuffer16BeginEndInstanceFirst;
pub use clc797::DrawIndexBuffer16BeginEndInstanceFirstTopology;

pub use clc797::DrawIndexBuffer8BeginEndInstanceFirst;
pub use clc797::DrawIndexBuffer8BeginEndInstanceFirstTopology;

pub use clc797::DrawIndexBuffer32BeginEndInstanceSubsequent;
pub use clc797::DrawIndexBuffer32BeginEndInstanceSubsequentTopology;

pub use clc797::DrawIndexBuffer16BeginEndInstanceSubsequent;
pub use clc797::DrawIndexBuffer16BeginEndInstanceSubsequentTopology;

pub use clc797::DrawIndexBuffer8BeginEndInstanceSubsequent;
pub use clc797::DrawIndexBuffer8BeginEndInstanceSubsequentTopology;

pub use clc797::SetDepthBiasClamp;

pub use clc797::SetVertexStreamInstanceA;

pub use clc797::SetVertexStreamInstanceB;

pub use clc797::SetAttributePointSize;

pub use clc797::OglSetCull;

pub use clc797::OglSetFrontFace;
pub use clc797::OglSetFrontFaceV;

pub use clc797::OglSetCullFace;
pub use clc797::OglSetCullFaceV;

pub use clc797::SetViewportPixel;
pub use clc797::SetViewportPixelCenter;

pub use clc797::SetViewportScaleOffset;

pub use clc797::SetViewportClipControl;
pub use clc797::SetViewportClipControlGeometryClip;
pub use clc797::SetViewportClipControlGeometryGuardband;
pub use clc797::SetViewportClipControlGeometryGuardbandZ;
pub use clc797::SetViewportClipControlLinePointCullGuardband;
pub use clc797::SetViewportClipControlPixelMaxZ;
pub use clc797::SetViewportClipControlPixelMinZ;
pub use clc797::SetViewportClipControlZClipRange;

pub use clc797::SetUserClipOp;
pub use clc797::SetUserClipOpPlane0;
pub use clc797::SetUserClipOpPlane1;
pub use clc797::SetUserClipOpPlane2;
pub use clc797::SetUserClipOpPlane3;
pub use clc797::SetUserClipOpPlane4;
pub use clc797::SetUserClipOpPlane5;
pub use clc797::SetUserClipOpPlane6;
pub use clc797::SetUserClipOpPlane7;

pub use clc797::SetRenderEnableOverride;
pub use clc797::SetRenderEnableOverrideMode;

pub use clc797::SetPrimitiveTopologyControl;
pub use clc797::SetPrimitiveTopologyControlOverride;

pub use clc797::SetWindowClipEnable;

pub use clc797::SetWindowClipType;
pub use clc797::SetWindowClipTypeV;

pub use clc797::InvalidateZcull;
pub use clc797::InvalidateZcullV;

pub use clc797::SetZcull;

pub use clc797::SetZcullBounds;

pub use clc797::SetPrimitiveTopology;
pub use clc797::SetPrimitiveTopologyV;

pub use clc797::ZcullSync;

pub use clc797::SetClipIdTest;

pub use clc797::SetSurfaceClipIdWidth;

pub use clc797::SetClipId;

pub use clc797::SetDepthBoundsTest;

pub use clc797::SetBlendFloatOption;

pub use clc797::SetLogicOp;

pub use clc797::SetLogicOpFunc;
pub use clc797::SetLogicOpFuncV;

pub use clc797::SetZCompression;

pub use clc797::ClearSurface;

pub use clc797::ClearClipIdSurface;

pub use clc797::SetColorCompression;

pub use clc797::SetCtWrite;

pub use clc797::PipeNop;

pub use clc797::SetSpare00;

pub use clc797::SetSpare01;

pub use clc797::SetSpare02;

pub use clc797::SetSpare03;

pub use clc797::SetReportSemaphoreA;

pub use clc797::SetReportSemaphoreB;

pub use clc797::SetReportSemaphoreC;

pub use clc797::SetReportSemaphoreD;
pub use clc797::SetReportSemaphoreDAcquire;
pub use clc797::SetReportSemaphoreDComparison;
pub use clc797::SetReportSemaphoreDOperation;
pub use clc797::SetReportSemaphoreDPipelineLocation;
pub use clc797::SetReportSemaphoreDReductionFormat;
pub use clc797::SetReportSemaphoreDReductionOp;
pub use clc797::SetReportSemaphoreDRelease;
pub use clc797::SetReportSemaphoreDReport;
pub use clc797::SetReportSemaphoreDStructureSize;

pub use clc797::SetVertexStreamAFormat;

pub use clc797::SetVertexStreamALocationA;

pub use clc797::SetVertexStreamALocationB;

pub use clc797::SetVertexStreamAFrequency;

pub use clc797::SetVertexStreamBFormat;

pub use clc797::SetVertexStreamBLocationA;

pub use clc797::SetVertexStreamBLocationB;

pub use clc797::SetVertexStreamBFrequency;

pub use clc797::SetBlendPerTargetSeparateForAlpha;

pub use clc797::SetBlendPerTargetColorOp;
pub use clc797::SetBlendPerTargetColorOpV;

pub use clc797::SetBlendPerTargetColorSourceCoeff;
pub use clc797::SetBlendPerTargetColorSourceCoeffV;

pub use clc797::SetBlendPerTargetColorDestCoeff;
pub use clc797::SetBlendPerTargetColorDestCoeffV;

pub use clc797::SetBlendPerTargetAlphaOp;
pub use clc797::SetBlendPerTargetAlphaOpV;

pub use clc797::SetBlendPerTargetAlphaSourceCoeff;
pub use clc797::SetBlendPerTargetAlphaSourceCoeffV;

pub use clc797::SetBlendPerTargetAlphaDestCoeff;
pub use clc797::SetBlendPerTargetAlphaDestCoeffV;

pub use clc797::SetPipelineShader;
pub use clc797::SetPipelineShaderType;

pub use clc797::SetPipelineReservedB;

pub use clc797::SetPipelineReservedA;

pub use clc797::SetPipelineRegisterCount;

pub use clc797::SetPipelineBinding;

pub use clc797::SetPipelineProgramAddressA;

pub use clc797::SetPipelineProgramAddressB;

pub use clc797::SetPipelineProgramPrefetch;

pub use clc797::SetPipelineReservedE;

pub use clc797::SetFalcon00;

pub use clc797::SetFalcon01;

pub use clc797::SetFalcon02;

pub use clc797::SetFalcon03;

pub use clc797::SetFalcon04;

pub use clc797::SetFalcon05;

pub use clc797::SetFalcon06;

pub use clc797::SetFalcon07;

pub use clc797::SetFalcon08;

pub use clc797::SetFalcon09;

pub use clc797::SetFalcon10;

pub use clc797::SetFalcon11;

pub use clc797::SetFalcon12;

pub use clc797::SetFalcon13;

pub use clc797::SetFalcon14;

pub use clc797::SetFalcon15;

pub use clc797::SetFalcon16;

pub use clc797::SetFalcon17;

pub use clc797::SetFalcon18;

pub use clc797::SetFalcon19;

pub use clc797::SetFalcon20;

pub use clc797::SetFalcon21;

pub use clc797::SetFalcon22;

pub use clc797::SetFalcon23;

pub use clc797::SetFalcon24;

pub use clc797::SetFalcon25;

pub use clc797::SetFalcon26;

pub use clc797::SetFalcon27;

pub use clc797::SetFalcon28;

pub use clc797::SetFalcon29;

pub use clc797::SetFalcon30;

pub use clc797::SetFalcon31;

pub use clc797::SetConstantBufferSelectorA;

pub use clc797::SetConstantBufferSelectorB;

pub use clc797::SetConstantBufferSelectorC;

pub use clc797::LoadConstantBufferOffset;

pub use clc797::LoadConstantBuffer;

pub use clc797::BindGroupReservedA;

pub use clc797::BindGroupReservedB;

pub use clc797::BindGroupReservedC;

pub use clc797::BindGroupReservedD;

pub use clc797::BindGroupConstantBuffer;

pub use clc797::SetTrapHandlerA;

pub use clc797::SetTrapHandlerB;

pub use clc797::SetColorClamp;

pub use clc797::SetVariablePixelRateShadingControl;

pub use clc797::SetVariablePixelRateShadingIndexToRateA;
pub use clc797::SetVariablePixelRateShadingIndexToRateARateIndex0;
pub use clc797::SetVariablePixelRateShadingIndexToRateARateIndex1;
pub use clc797::SetVariablePixelRateShadingIndexToRateARateIndex2;
pub use clc797::SetVariablePixelRateShadingIndexToRateARateIndex3;
pub use clc797::SetVariablePixelRateShadingIndexToRateARateIndex4;
pub use clc797::SetVariablePixelRateShadingIndexToRateARateIndex5;
pub use clc797::SetVariablePixelRateShadingIndexToRateARateIndex6;
pub use clc797::SetVariablePixelRateShadingIndexToRateARateIndex7;

pub use clc797::SetVariablePixelRateShadingIndexToRateB;
pub use clc797::SetVariablePixelRateShadingIndexToRateBRateIndex10;
pub use clc797::SetVariablePixelRateShadingIndexToRateBRateIndex11;
pub use clc797::SetVariablePixelRateShadingIndexToRateBRateIndex12;
pub use clc797::SetVariablePixelRateShadingIndexToRateBRateIndex13;
pub use clc797::SetVariablePixelRateShadingIndexToRateBRateIndex14;
pub use clc797::SetVariablePixelRateShadingIndexToRateBRateIndex15;
pub use clc797::SetVariablePixelRateShadingIndexToRateBRateIndex8;
pub use clc797::SetVariablePixelRateShadingIndexToRateBRateIndex9;

pub use clc797::SetVariablePixelRateShadingReservedA;

pub use clc797::SetShaderPerformanceSnapshotCounterValue;

pub use clc797::SetShaderPerformanceSnapshotCounterValueUpper;

pub use clc797::EnableShaderPerformanceSnapshotCounter;

pub use clc797::DisableShaderPerformanceSnapshotCounter;

pub use clc797::SetShaderPerformanceCounterValueUpper;

pub use clc797::SetShaderPerformanceCounterValue;

pub use clc797::SetShaderPerformanceCounterEvent;

pub use clc797::SetShaderPerformanceCounterControlA;

pub use clc797::SetShaderPerformanceCounterControlB;

pub use clc797::SetShaderPerformanceCounterTrapControl;

pub use clc797::StartShaderPerformanceCounter;

pub use clc797::StopShaderPerformanceCounter;

pub use clc797::SetShaderPerformanceCounterSctlFilter;

pub use clc797::SetShaderPerformanceCounterCoreMioFilter;

pub use clc797::SetMmeShadowScratch;

pub use clc797::CallMmeMacro;

pub use clc797::CallMmeData;
