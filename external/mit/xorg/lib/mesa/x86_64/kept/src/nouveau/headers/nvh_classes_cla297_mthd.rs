use crate::ArrayMthd;
use crate::Mthd;

use crate::classes::cla197::mthd as cla197;

// parsed class NVA297

pub use cla197::SetObject;

pub use cla197::NoOperation;

pub use cla197::SetNotifyA;

pub use cla197::SetNotifyB;

pub use cla197::Notify;
pub use cla197::NotifyType;

pub use cla197::WaitForIdle;

pub use cla197::LoadMmeInstructionRamPointer;

pub use cla197::LoadMmeInstructionRam;

pub use cla197::LoadMmeStartAddressRamPointer;

pub use cla197::LoadMmeStartAddressRam;

pub use cla197::SetMmeShadowRamControl;
pub use cla197::SetMmeShadowRamControlMode;

pub use cla197::PeerSemaphoreReleaseOffsetUpper;

pub use cla197::PeerSemaphoreReleaseOffset;

pub use cla197::SetGlobalRenderEnableA;

pub use cla197::SetGlobalRenderEnableB;

pub use cla197::SetGlobalRenderEnableC;
pub use cla197::SetGlobalRenderEnableCMode;

pub use cla197::SendGoIdle;

pub use cla197::PmTrigger;

pub use cla197::PmTriggerWfi;

pub use cla197::SetInstrumentationMethodHeader;

pub use cla197::SetInstrumentationMethodData;

pub use cla197::LineLengthIn;

pub use cla197::LineCount;

pub use cla197::OffsetOutUpper;

pub use cla197::OffsetOut;

pub use cla197::PitchOut;

pub use cla197::SetDstBlockSize;
pub use cla197::SetDstBlockSizeDepth;
pub use cla197::SetDstBlockSizeHeight;
pub use cla197::SetDstBlockSizeWidth;

pub use cla197::SetDstWidth;

pub use cla197::SetDstHeight;

pub use cla197::SetDstDepth;

pub use cla197::SetDstLayer;

pub use cla197::SetDstOriginBytesX;

pub use cla197::SetDstOriginSamplesY;

pub use cla197::LaunchDma;
pub use cla197::LaunchDmaCompletionType;
pub use cla197::LaunchDmaDstMemoryLayout;
pub use cla197::LaunchDmaInterruptType;
pub use cla197::LaunchDmaReductionFormat;
pub use cla197::LaunchDmaReductionOp;
pub use cla197::LaunchDmaSemaphoreStructSize;

pub use cla197::LoadInlineData;

pub use cla197::SetI2MSemaphoreA;

pub use cla197::SetI2MSemaphoreB;

pub use cla197::SetI2MSemaphoreC;

pub use cla197::SetI2MSpareNoop00;

pub use cla197::SetI2MSpareNoop01;

pub use cla197::SetI2MSpareNoop02;

pub use cla197::SetI2MSpareNoop03;

pub use cla197::RunDsNow;

pub use cla197::SetOpportunisticEarlyZHysteresis;
pub use cla197::SetOpportunisticEarlyZHysteresisAccumulatedPrimAreaThreshold;

pub use cla197::SetRasterPipeSyncControl;

pub use cla197::SetAliasedLineWidthEnable;

pub use cla197::SetApiMandatedEarlyZ;

pub use cla197::SetGsDmFifo;

pub use cla197::SetL2CacheControlForRopPrefetchReadRequests;
pub use cla197::SetL2CacheControlForRopPrefetchReadRequestsPolicy;

pub use cla197::InvalidateShaderCaches;

pub use cla197::SetVabVertex3F;

pub use cla197::SetVabVertex4F;

pub use cla197::SetVabNormal3F;

pub use cla197::SetVabColor3F;

pub use cla197::SetVabColor4F;

pub use cla197::SetVabColor4Ub;

pub use cla197::SetVabTexCoord1F;

pub use cla197::SetVabTexCoord2F;

pub use cla197::SetVabTexCoord3F;

pub use cla197::SetVabTexCoord4F;

pub use cla197::SetGlobalLoadViaTexture;

#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum IncrementSyncPointCondition {
    StreamOutWritesDone = 0x00000000,
    RopWritesDone = 0x00000001,
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct IncrementSyncPoint {
    pub index: u32,
    pub clean_l2: bool,
    pub condition: IncrementSyncPointCondition,
}

impl Mthd for IncrementSyncPoint {
    const ADDR: u16 = 0x02c8;
    const CLASS: u16 = 0xa297;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.index;
        assert!(field_u32 < (1 << 12));
        val |= field_u32;

        let field_u32 = self.clean_l2 as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 16;

        let field_u32 = self.condition as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 20;

        val
    }
}

pub use cla197::SetTaskCircularBufferThrottle;

pub use cla197::SetPrimCircularBufferThrottle;

pub use cla197::FlushAndInvalidateRopMiniCache;

pub use cla197::SetSurfaceClipIdBlockSize;
pub use cla197::SetSurfaceClipIdBlockSizeDepth;
pub use cla197::SetSurfaceClipIdBlockSizeHeight;
pub use cla197::SetSurfaceClipIdBlockSizeWidth;

pub use cla197::SetAlphaCircularBufferSize;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct DecompressSurface {
    pub mrt_select: u32,
    pub rt_array_index: u32,
}

impl Mthd for DecompressSurface {
    const ADDR: u16 = 0x02e0;
    const CLASS: u16 = 0xa297;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.mrt_select;
        assert!(field_u32 < (1 << 3));
        val |= field_u32;

        let field_u32 = self.rt_array_index;
        assert!(field_u32 < (1 << 16));
        val |= field_u32 << 4;

        val
    }
}

pub use cla197::SetZcullRopBypass;

pub use cla197::SetZcullSubregion;

pub use cla197::SetRasterBoundingBox;
pub use cla197::SetRasterBoundingBoxMode;

pub use cla197::PeerSemaphoreRelease;

#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum SetIteratedBlendOptimizationNoop {
    Never = 0x00000000,
    SourceRgba0000 = 0x00000001,
    SourceAlpha0 = 0x00000002,
    SourceRgba0001 = 0x00000003,
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetIteratedBlendOptimization {
    pub noop: SetIteratedBlendOptimizationNoop,
}

impl Mthd for SetIteratedBlendOptimization {
    const ADDR: u16 = 0x02f4;
    const CLASS: u16 = 0xa297;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.noop as u32;
        assert!(field_u32 < (1 << 2));
        val |= field_u32;

        val
    }
}

pub use cla197::SetZcullSubregionAllocation;
pub use cla197::SetZcullSubregionAllocationFormat;

pub use cla197::AssignZcullSubregions;
pub use cla197::AssignZcullSubregionsAlgorithm;

pub use cla197::SetPsOutputSampleMaskUsage;
pub use cla197::SetPsOutputSampleMaskUsageQualifyByAntiAliasEnable;

pub use cla197::DrawZeroIndex;

pub use cla197::SetL1Configuration;
pub use cla197::SetL1ConfigurationDirectlyAddressableMemory;

pub use cla197::SetRenderEnableControl;

pub use cla197::SetSpaVersion;

pub use cla197::SetIeeeCleanUpdate;

pub use cla197::SetSnapGridLine;
pub use cla197::SetSnapGridLineLocationsPerPixel;
pub use cla197::SetSnapGridLineRoundingMode;

pub use cla197::SetSnapGridNonLine;
pub use cla197::SetSnapGridNonLineLocationsPerPixel;
pub use cla197::SetSnapGridNonLineRoundingMode;

pub use cla197::SetTessellationParameters;
pub use cla197::SetTessellationParametersDomainType;
pub use cla197::SetTessellationParametersOutputPrimitives;
pub use cla197::SetTessellationParametersSpacing;

pub use cla197::SetTessellationLodU0OrDensity;

pub use cla197::SetTessellationLodV0OrDetail;

pub use cla197::SetTessellationLodU1OrW0;

pub use cla197::SetTessellationLodV1;

pub use cla197::SetTgLodInteriorU;

pub use cla197::SetTgLodInteriorV;

pub use cla197::ReservedTg07;

pub use cla197::ReservedTg08;

pub use cla197::ReservedTg09;

pub use cla197::ReservedTg10;

pub use cla197::ReservedTg11;

pub use cla197::ReservedTg12;

pub use cla197::ReservedTg13;

pub use cla197::ReservedTg14;

pub use cla197::ReservedTg15;

pub use cla197::SetSubtilingPerfKnobA;

pub use cla197::SetSubtilingPerfKnobB;

pub use cla197::SetSubtilingPerfKnobC;

pub use cla197::SetZcullSubregionToReport;

pub use cla197::SetZcullSubregionReportType;
pub use cla197::SetZcullSubregionReportTypeType;

pub use cla197::SetBalancedPrimitiveWorkload;

pub use cla197::SetMaxPatchesPerBatch;

pub use cla197::SetRasterEnable;

pub use cla197::SetStreamOutBufferEnable;

pub use cla197::SetStreamOutBufferAddressA;

pub use cla197::SetStreamOutBufferAddressB;

pub use cla197::SetStreamOutBufferSize;

pub use cla197::SetStreamOutBufferLoadWritePointer;

pub use cla197::SetVabDataTypeless;

pub use cla197::SetStreamOutControlStream;

pub use cla197::SetStreamOutControlComponentCount;

pub use cla197::SetStreamOutControlStride;

pub use cla197::SetRasterInput;

pub use cla197::SetStreamOutput;

pub use cla197::SetDaPrimitiveRestartTopologyChange;

pub use cla197::SetAlphaFraction;

pub use cla197::SetHybridAntiAliasControl;
pub use cla197::SetHybridAntiAliasControlCentroid;

pub use cla197::SetMaxTiWarpsPerBatch;

pub use cla197::SetShaderLocalMemoryWindow;

pub use cla197::SetShaderLocalMemoryA;

pub use cla197::SetShaderLocalMemoryB;

pub use cla197::SetShaderLocalMemoryC;

pub use cla197::SetShaderLocalMemoryD;

pub use cla197::SetShaderLocalMemoryE;

pub use cla197::SetColorZeroBandwidthClear;

pub use cla197::SetZZeroBandwidthClear;

pub use cla197::SetIsbeSaveRestoreProgram;

pub use cla197::SetVabVertex2F;

pub use cla197::SetZcullRegionSizeA;

pub use cla197::SetZcullRegionSizeB;

pub use cla197::SetZcullRegionSizeC;

pub use cla197::SetZcullRegionPixelOffsetC;

pub use cla197::SetCullBeforeFetch;

pub use cla197::SetZcullRegionLocation;

pub use cla197::SetZcullRegionAliquots;

pub use cla197::SetZcullStorageA;

pub use cla197::SetZcullStorageB;

pub use cla197::SetZcullStorageC;

pub use cla197::SetZcullStorageD;

pub use cla197::SetZtReadOnly;

pub use cla197::SetTextureInstructionOperand;
pub use cla197::SetTextureInstructionOperandOrdering;

pub use cla197::SetColorTargetA;

pub use cla197::SetColorTargetB;

pub use cla197::SetColorTargetWidth;

pub use cla197::SetColorTargetHeight;

pub use cla197::SetColorTargetFormat;
pub use cla197::SetColorTargetFormatV;

pub use cla197::SetColorTargetMemory;
pub use cla197::SetColorTargetMemoryBlockDepth;
pub use cla197::SetColorTargetMemoryBlockHeight;
pub use cla197::SetColorTargetMemoryBlockWidth;
pub use cla197::SetColorTargetMemoryLayout;
pub use cla197::SetColorTargetMemoryThirdDimensionControl;

pub use cla197::SetColorTargetThirdDimension;

pub use cla197::SetColorTargetArrayPitch;

pub use cla197::SetColorTargetLayer;

pub use cla197::SetColorTargetMark;

pub use cla197::SetViewportScaleX;

pub use cla197::SetViewportScaleY;

pub use cla197::SetViewportScaleZ;

pub use cla197::SetViewportOffsetX;

pub use cla197::SetViewportOffsetY;

pub use cla197::SetViewportOffsetZ;

pub use cla197::SetViewportClipHorizontal;

pub use cla197::SetViewportClipVertical;

pub use cla197::SetViewportClipMinZ;

pub use cla197::SetViewportClipMaxZ;

pub use cla197::SetWindowClipHorizontal;

pub use cla197::SetWindowClipVertical;

pub use cla197::SetClipIdExtentX;

pub use cla197::SetClipIdExtentY;

pub use cla197::SetMaxStreamOutputGsInstancesPerTask;

pub use cla197::SetApiVisibleCallLimit;
pub use cla197::SetApiVisibleCallLimitV;

pub use cla197::SetStatisticsCounter;

pub use cla197::SetClearRectHorizontal;

pub use cla197::SetClearRectVertical;

pub use cla197::SetVertexArrayStart;

pub use cla197::DrawVertexArray;

pub use cla197::SetViewportZClip;
pub use cla197::SetViewportZClipRange;

pub use cla197::SetColorClearValue;

pub use cla197::SetZClearValue;

pub use cla197::SetShaderCacheControl;

pub use cla197::ForceTransitionToBeta;

pub use cla197::SetReduceColorThresholdsEnable;

pub use cla197::SetStencilClearValue;

pub use cla197::InvalidateShaderCachesNoWfi;

#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum SetZcullSerializationApplied {
    Always = 0x00000000,
    LateZ = 0x00000001,
    OutOfGamutZ = 0x00000002,
    LateZOrOutOfGamutZ = 0x00000003,
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetZcullSerialization {
    pub enable: bool,
    pub applied: SetZcullSerializationApplied,
}

impl Mthd for SetZcullSerialization {
    const ADDR: u16 = 0x0da8;
    const CLASS: u16 = 0xa297;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.enable as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32;

        let field_u32 = self.applied as u32;
        assert!(field_u32 < (1 << 2));
        val |= field_u32 << 4;

        val
    }
}

pub use cla197::SetFrontPolygonMode;
pub use cla197::SetFrontPolygonModeV;

pub use cla197::SetBackPolygonMode;
pub use cla197::SetBackPolygonModeV;

pub use cla197::SetPolySmooth;

pub use cla197::SetZtMark;

pub use cla197::SetZcullDirFormat;
pub use cla197::SetZcullDirFormatZdir;
pub use cla197::SetZcullDirFormatZformat;

pub use cla197::SetPolyOffsetPoint;

pub use cla197::SetPolyOffsetLine;

pub use cla197::SetPolyOffsetFill;

pub use cla197::SetPatch;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetIteratedBlend {
    pub enable: bool,
    pub alpha_enable: bool,
}

impl Mthd for SetIteratedBlend {
    const ADDR: u16 = 0x0dd0;
    const CLASS: u16 = 0xa297;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.enable as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32;

        let field_u32 = self.alpha_enable as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 1;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetIteratedBlendPass {
    pub count: u32,
}

impl Mthd for SetIteratedBlendPass {
    const ADDR: u16 = 0x0dd4;
    const CLASS: u16 = 0xa297;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.count;
        assert!(field_u32 < (1 << 8));
        val |= field_u32;

        val
    }
}

pub use cla197::SetZcullCriterion;
pub use cla197::SetZcullCriterionSfunc;

pub use cla197::SetSmQuadrantSelectionControl;

pub use cla197::SetSmTimeoutInterval;

pub use cla197::SetDaPrimitiveRestartVertexArray;

pub use cla197::SetDrawInlineVertexVabUpdate;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct LoadIteratedBlendInstructionPointer {
    pub v: u32,
}

impl Mthd for LoadIteratedBlendInstructionPointer {
    const ADDR: u16 = 0x0df0;
    const CLASS: u16 = 0xa297;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.v;
        assert!(field_u32 < (1 << 8));
        val |= field_u32;

        val
    }
}

#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum LoadIteratedBlendInstructionTestCc {
    False = 0x00000000,
    True = 0x00000001,
    Eq = 0x00000002,
    Ne = 0x00000003,
    Lt = 0x00000004,
    Le = 0x00000005,
    Gt = 0x00000006,
    Ge = 0x00000007,
}
#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum LoadIteratedBlendInstructionOperation {
    AddProducts = 0x00000000,
    SubProducts = 0x00000001,
    Min = 0x00000002,
    Max = 0x00000003,
    Rcp = 0x00000004,
    Add = 0x00000005,
    Subtract = 0x00000006,
}
#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum LoadIteratedBlendInstructionConstantInputSelect {
    Constant0 = 0x00000000,
    Constant1 = 0x00000001,
    Constant2 = 0x00000002,
    Constant3 = 0x00000003,
    Constant4 = 0x00000004,
    Constant5 = 0x00000005,
    Constant6 = 0x00000006,
    Constant7 = 0x00000007,
}
#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum LoadIteratedBlendInstructionOperandASelect {
    SrcRgb = 0x00000000,
    DestRgb = 0x00000001,
    SrcAaa = 0x00000002,
    DestAaa = 0x00000003,
    Temp0Rgb = 0x00000004,
    Temp1Rgb = 0x00000005,
    Temp2Rgb = 0x00000006,
    PbrRgb = 0x00000007,
}
#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum LoadIteratedBlendInstructionOperandBSelect {
    Zero = 0x00000000,
    One = 0x00000001,
    SrcRgb = 0x00000002,
    SrcAaa = 0x00000003,
    OneMinusSrcAaa = 0x00000004,
    DestRgb = 0x00000005,
    DestAaa = 0x00000006,
    OneMinusDestAaa = 0x00000007,
    Temp0Rgb = 0x00000009,
    Temp1Rgb = 0x0000000a,
    Temp2Rgb = 0x0000000b,
    PbrRgb = 0x0000000c,
    ConstantRgb = 0x0000000d,
    ZeroATimesB = 0x0000000e,
}
#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum LoadIteratedBlendInstructionOperandCSelect {
    SrcRgb = 0x00000000,
    DestRgb = 0x00000001,
    SrcAaa = 0x00000002,
    DestAaa = 0x00000003,
    Temp0Rgb = 0x00000004,
    Temp1Rgb = 0x00000005,
    Temp2Rgb = 0x00000006,
    PbrRgb = 0x00000007,
}
#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum LoadIteratedBlendInstructionOperandDSelect {
    Zero = 0x00000000,
    One = 0x00000001,
    SrcRgb = 0x00000002,
    SrcAaa = 0x00000003,
    OneMinusSrcAaa = 0x00000004,
    DestRgb = 0x00000005,
    DestAaa = 0x00000006,
    OneMinusDestAaa = 0x00000007,
    Temp0Rgb = 0x00000009,
    Temp1Rgb = 0x0000000a,
    Temp2Rgb = 0x0000000b,
    PbrRgb = 0x0000000c,
    ConstantRgb = 0x0000000d,
    ZeroCTimesD = 0x0000000e,
}
#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum LoadIteratedBlendInstructionOutputSwizzle {
    Rgb = 0x00000000,
    Gbr = 0x00000001,
    Rrr = 0x00000002,
    Ggg = 0x00000003,
    Bbb = 0x00000004,
    RToA = 0x00000005,
}
#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum LoadIteratedBlendInstructionOutputWriteMask {
    Rgb = 0x00000000,
    ROnly = 0x00000001,
    GOnly = 0x00000002,
    BOnly = 0x00000003,
}
#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum LoadIteratedBlendInstructionPassOutput {
    Temp0 = 0x00000000,
    Temp1 = 0x00000001,
    Temp2 = 0x00000002,
    None = 0x00000003,
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct LoadIteratedBlendInstruction {
    pub test_cc: LoadIteratedBlendInstructionTestCc,
    pub operation: LoadIteratedBlendInstructionOperation,
    pub constant_input_select: LoadIteratedBlendInstructionConstantInputSelect,
    pub operand_a_select: LoadIteratedBlendInstructionOperandASelect,
    pub operand_b_select: LoadIteratedBlendInstructionOperandBSelect,
    pub operand_c_select: LoadIteratedBlendInstructionOperandCSelect,
    pub operand_d_select: LoadIteratedBlendInstructionOperandDSelect,
    pub output_swizzle: LoadIteratedBlendInstructionOutputSwizzle,
    pub output_write_mask: LoadIteratedBlendInstructionOutputWriteMask,
    pub pass_output: LoadIteratedBlendInstructionPassOutput,
    pub set_cc: bool,
}

impl Mthd for LoadIteratedBlendInstruction {
    const ADDR: u16 = 0x0df4;
    const CLASS: u16 = 0xa297;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.test_cc as u32;
        assert!(field_u32 < (1 << 3));
        val |= field_u32;

        let field_u32 = self.operation as u32;
        assert!(field_u32 < (1 << 3));
        val |= field_u32 << 3;

        let field_u32 = self.constant_input_select as u32;
        assert!(field_u32 < (1 << 3));
        val |= field_u32 << 6;

        let field_u32 = self.operand_a_select as u32;
        assert!(field_u32 < (1 << 3));
        val |= field_u32 << 9;

        let field_u32 = self.operand_b_select as u32;
        assert!(field_u32 < (1 << 4));
        val |= field_u32 << 12;

        let field_u32 = self.operand_c_select as u32;
        assert!(field_u32 < (1 << 3));
        val |= field_u32 << 16;

        let field_u32 = self.operand_d_select as u32;
        assert!(field_u32 < (1 << 4));
        val |= field_u32 << 19;

        let field_u32 = self.output_swizzle as u32;
        assert!(field_u32 < (1 << 3));
        val |= field_u32 << 23;

        let field_u32 = self.output_write_mask as u32;
        assert!(field_u32 < (1 << 2));
        val |= field_u32 << 26;

        let field_u32 = self.pass_output as u32;
        assert!(field_u32 < (1 << 2));
        val |= field_u32 << 28;

        let field_u32 = self.set_cc as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 31;

        val
    }
}

pub use cla197::SetWindowOffsetX;

pub use cla197::SetWindowOffsetY;

pub use cla197::SetScissorEnable;

pub use cla197::SetScissorHorizontal;

pub use cla197::SetScissorVertical;

pub use cla197::SetVabNormal3S;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetConstantColorRendering {
    pub enable: bool,
}

impl Mthd for SetConstantColorRendering {
    const ADDR: u16 = 0x0f40;
    const CLASS: u16 = 0xa297;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.enable as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetConstantColorRenderingRed {
    pub v: u32,
}

impl Mthd for SetConstantColorRenderingRed {
    const ADDR: u16 = 0x0f44;
    const CLASS: u16 = 0xa297;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.v;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetConstantColorRenderingGreen {
    pub v: u32,
}

impl Mthd for SetConstantColorRenderingGreen {
    const ADDR: u16 = 0x0f48;
    const CLASS: u16 = 0xa297;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.v;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetConstantColorRenderingBlue {
    pub v: u32,
}

impl Mthd for SetConstantColorRenderingBlue {
    const ADDR: u16 = 0x0f4c;
    const CLASS: u16 = 0xa297;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.v;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetConstantColorRenderingAlpha {
    pub v: u32,
}

impl Mthd for SetConstantColorRenderingAlpha {
    const ADDR: u16 = 0x0f50;
    const CLASS: u16 = 0xa297;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.v;

        val |= field_u32;

        val
    }
}

pub use cla197::SetBackStencilFuncRef;

pub use cla197::SetBackStencilMask;

pub use cla197::SetBackStencilFuncMask;

pub use cla197::SetVertexStreamSubstituteA;

pub use cla197::SetVertexStreamSubstituteB;

pub use cla197::SetLineModePolygonClip;
pub use cla197::SetLineModePolygonClipGeneratedEdge;

pub use cla197::SetSingleCtWriteControl;

pub use cla197::SetVtgWarpWatermarks;

pub use cla197::SetDepthBoundsMin;

pub use cla197::SetDepthBoundsMax;

pub use cla197::SetCtMrtEnable;

pub use cla197::SetNonmultisampledZ;
pub use cla197::SetNonmultisampledZV;

pub use cla197::SetSampleMaskX0Y0;

pub use cla197::SetSampleMaskX1Y0;

pub use cla197::SetSampleMaskX0Y1;

pub use cla197::SetSampleMaskX1Y1;

pub use cla197::SetSurfaceClipIdMemoryA;

pub use cla197::SetSurfaceClipIdMemoryB;

pub use cla197::SetBlendOptControl;

pub use cla197::SetZtA;

pub use cla197::SetZtB;

pub use cla197::SetZtFormat;
pub use cla197::SetZtFormatV;

pub use cla197::SetZtBlockSize;
pub use cla197::SetZtBlockSizeDepth;
pub use cla197::SetZtBlockSizeHeight;
pub use cla197::SetZtBlockSizeWidth;

pub use cla197::SetZtArrayPitch;

pub use cla197::SetSurfaceClipHorizontal;

pub use cla197::SetSurfaceClipVertical;

pub use cla197::SetL2CacheControlForVafRequests;
pub use cla197::SetL2CacheControlForVafRequestsPolicy;

pub use cla197::SetTessellationCutHeight;

pub use cla197::SetMaxGsInstancesPerTask;

pub use cla197::SetMaxGsOutputVerticesPerTask;

pub use cla197::SetGsOutputCbStorageMultiplier;

pub use cla197::SetBetaCbStorageConstraint;

pub use cla197::SetTiOutputCbStorageMultiplier;

pub use cla197::SetAlphaCbStorageConstraint;

pub use cla197::SetSpareNoop01;

pub use cla197::SetSpareNoop02;

pub use cla197::SetSpareNoop03;

pub use cla197::SetSpareNoop04;

pub use cla197::SetSpareNoop05;

pub use cla197::SetSpareNoop06;

pub use cla197::SetSpareNoop07;

pub use cla197::SetSpareNoop08;

pub use cla197::SetSpareNoop09;

pub use cla197::SetSpareNoop10;

pub use cla197::SetSpareNoop11;

pub use cla197::SetSpareNoop12;

pub use cla197::SetSpareNoop13;

pub use cla197::SetSpareNoop14;

pub use cla197::SetSpareNoop15;

pub use cla197::SetReduceColorThresholdsUnorm8;

pub use cla197::SetReduceColorThresholdsUnorm10;

pub use cla197::SetReduceColorThresholdsUnorm16;

pub use cla197::SetReduceColorThresholdsFp11;

pub use cla197::SetReduceColorThresholdsFp16;

pub use cla197::SetReduceColorThresholdsSrgb8;

pub use cla197::UnbindAll;

pub use cla197::SetClearSurfaceControl;

pub use cla197::SetL2CacheControlForRopNoninterlockedReadRequests;
pub use cla197::SetL2CacheControlForRopNoninterlockedReadRequestsPolicy;

pub use cla197::NoOperationDataHi;

pub use cla197::SetDepthBiasControl;

pub use cla197::PmTriggerEnd;

pub use cla197::SetVertexIdBase;

pub use cla197::SetDaOutputAttributeSkipMaskA;

pub use cla197::SetDaOutputAttributeSkipMaskB;

pub use cla197::SetBlendPerFormatEnable;

pub use cla197::FlushPendingWrites;

pub use cla197::SetVabDataControl;
pub use cla197::SetVabDataControlFormat;

pub use cla197::SetVabData;

pub use cla197::SetVertexAttributeA;
pub use cla197::SetVertexAttributeAComponentBitWidths;
pub use cla197::SetVertexAttributeANumericalType;
pub use cla197::SetVertexAttributeASource;

pub use cla197::SetVertexAttributeB;
pub use cla197::SetVertexAttributeBComponentBitWidths;
pub use cla197::SetVertexAttributeBNumericalType;
pub use cla197::SetVertexAttributeBSource;

pub use cla197::DrawVertexArrayBeginEndInstanceFirst;
pub use cla197::DrawVertexArrayBeginEndInstanceFirstTopology;

pub use cla197::DrawVertexArrayBeginEndInstanceSubsequent;
pub use cla197::DrawVertexArrayBeginEndInstanceSubsequentTopology;

pub use cla197::SetCtSelect;

pub use cla197::SetCompressionThreshold;
pub use cla197::SetCompressionThresholdSamples;

pub use cla197::SetZtSizeA;

pub use cla197::SetZtSizeB;

pub use cla197::SetZtSizeC;
pub use cla197::SetZtSizeCControl;

pub use cla197::SetSamplerBinding;
pub use cla197::SetSamplerBindingV;

pub use cla197::DrawAuto;

pub use cla197::SetCircularBufferSize;

pub use cla197::SetVtgRegisterWatermarks;

pub use cla197::InvalidateTextureDataCacheNoWfi;
pub use cla197::InvalidateTextureDataCacheNoWfiLines;

pub use cla197::SetL2CacheControlForRopInterlockedReadRequests;
pub use cla197::SetL2CacheControlForRopInterlockedReadRequestsPolicy;

pub use cla197::SetDaPrimitiveRestartIndexTopologyChange;

pub use cla197::SetShaderScheduling;
pub use cla197::SetShaderSchedulingMode;

pub use cla197::ClearZcullRegion;

pub use cla197::SetDepthTest;

pub use cla197::SetFillMode;
pub use cla197::SetFillModeV;

pub use cla197::SetShadeMode;
pub use cla197::SetShadeModeV;

pub use cla197::SetL2CacheControlForRopNoninterlockedWriteRequests;
pub use cla197::SetL2CacheControlForRopNoninterlockedWriteRequestsPolicy;

pub use cla197::SetL2CacheControlForRopInterlockedWriteRequests;
pub use cla197::SetL2CacheControlForRopInterlockedWriteRequestsPolicy;

pub use cla197::SetAlphaToCoverageDitherControl;
pub use cla197::SetAlphaToCoverageDitherControlDitherFootprint;

pub use cla197::SetBlendStatePerTarget;

pub use cla197::SetDepthWrite;

pub use cla197::SetAlphaTest;

pub use cla197::SetInlineIndex4X8Align;

pub use cla197::DrawInlineIndex4X8;

pub use cla197::D3DSetCullMode;
pub use cla197::D3DSetCullModeV;

pub use cla197::SetDepthFunc;
pub use cla197::SetDepthFuncV;

pub use cla197::SetAlphaRef;

pub use cla197::SetAlphaFunc;
pub use cla197::SetAlphaFuncV;

pub use cla197::SetDrawAutoStride;

pub use cla197::SetBlendConstRed;

pub use cla197::SetBlendConstGreen;

pub use cla197::SetBlendConstBlue;

pub use cla197::SetBlendConstAlpha;

pub use cla197::InvalidateSamplerCache;
pub use cla197::InvalidateSamplerCacheLines;

pub use cla197::InvalidateTextureHeaderCache;
pub use cla197::InvalidateTextureHeaderCacheLines;

pub use cla197::InvalidateTextureDataCache;
pub use cla197::InvalidateTextureDataCacheLines;

pub use cla197::SetBlendSeparateForAlpha;

pub use cla197::SetBlendColorOp;
pub use cla197::SetBlendColorOpV;

pub use cla197::SetBlendColorSourceCoeff;
pub use cla197::SetBlendColorSourceCoeffV;

pub use cla197::SetBlendColorDestCoeff;
pub use cla197::SetBlendColorDestCoeffV;

pub use cla197::SetBlendAlphaOp;
pub use cla197::SetBlendAlphaOpV;

pub use cla197::SetBlendAlphaSourceCoeff;
pub use cla197::SetBlendAlphaSourceCoeffV;

pub use cla197::SetGlobalColorKey;

pub use cla197::SetBlendAlphaDestCoeff;
pub use cla197::SetBlendAlphaDestCoeffV;

pub use cla197::SetSingleRopControl;

pub use cla197::SetBlend;

pub use cla197::SetStencilTest;

pub use cla197::SetStencilOpFail;
pub use cla197::SetStencilOpFailV;

pub use cla197::SetStencilOpZfail;
pub use cla197::SetStencilOpZfailV;

pub use cla197::SetStencilOpZpass;
pub use cla197::SetStencilOpZpassV;

pub use cla197::SetStencilFunc;
pub use cla197::SetStencilFuncV;

pub use cla197::SetStencilFuncRef;

pub use cla197::SetStencilFuncMask;

pub use cla197::SetStencilMask;

pub use cla197::SetDrawAutoStart;

#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum SetPsSaturateClampRange0 {
    ZeroToPlusOne = 0x00000000,
    MinusOneToPlusOne = 0x00000001,
}
#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum SetPsSaturateClampRange1 {
    ZeroToPlusOne = 0x00000000,
    MinusOneToPlusOne = 0x00000001,
}
#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum SetPsSaturateClampRange2 {
    ZeroToPlusOne = 0x00000000,
    MinusOneToPlusOne = 0x00000001,
}
#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum SetPsSaturateClampRange3 {
    ZeroToPlusOne = 0x00000000,
    MinusOneToPlusOne = 0x00000001,
}
#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum SetPsSaturateClampRange4 {
    ZeroToPlusOne = 0x00000000,
    MinusOneToPlusOne = 0x00000001,
}
#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum SetPsSaturateClampRange5 {
    ZeroToPlusOne = 0x00000000,
    MinusOneToPlusOne = 0x00000001,
}
#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum SetPsSaturateClampRange6 {
    ZeroToPlusOne = 0x00000000,
    MinusOneToPlusOne = 0x00000001,
}
#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum SetPsSaturateClampRange7 {
    ZeroToPlusOne = 0x00000000,
    MinusOneToPlusOne = 0x00000001,
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetPsSaturate {
    pub output0: bool,
    pub clamp_range0: SetPsSaturateClampRange0,
    pub output1: bool,
    pub clamp_range1: SetPsSaturateClampRange1,
    pub output2: bool,
    pub clamp_range2: SetPsSaturateClampRange2,
    pub output3: bool,
    pub clamp_range3: SetPsSaturateClampRange3,
    pub output4: bool,
    pub clamp_range4: SetPsSaturateClampRange4,
    pub output5: bool,
    pub clamp_range5: SetPsSaturateClampRange5,
    pub output6: bool,
    pub clamp_range6: SetPsSaturateClampRange6,
    pub output7: bool,
    pub clamp_range7: SetPsSaturateClampRange7,
}

impl Mthd for SetPsSaturate {
    const ADDR: u16 = 0x13a8;
    const CLASS: u16 = 0xa297;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.output0 as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32;

        let field_u32 = self.clamp_range0 as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 1;

        let field_u32 = self.output1 as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 4;

        let field_u32 = self.clamp_range1 as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 5;

        let field_u32 = self.output2 as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 8;

        let field_u32 = self.clamp_range2 as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 9;

        let field_u32 = self.output3 as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 12;

        let field_u32 = self.clamp_range3 as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 13;

        let field_u32 = self.output4 as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 16;

        let field_u32 = self.clamp_range4 as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 17;

        let field_u32 = self.output5 as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 20;

        let field_u32 = self.clamp_range5 as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 21;

        let field_u32 = self.output6 as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 24;

        let field_u32 = self.clamp_range6 as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 25;

        let field_u32 = self.output7 as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 28;

        let field_u32 = self.clamp_range7 as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 29;

        val
    }
}

pub use cla197::SetWindowOrigin;
pub use cla197::SetWindowOriginMode;

pub use cla197::SetLineWidthFloat;

pub use cla197::SetAliasedLineWidthFloat;

pub use cla197::SetLineMultisampleOverride;

pub use cla197::SetAlphaHysteresis;

pub use cla197::InvalidateSamplerCacheNoWfi;
pub use cla197::InvalidateSamplerCacheNoWfiLines;

pub use cla197::InvalidateTextureHeaderCacheNoWfi;
pub use cla197::InvalidateTextureHeaderCacheNoWfiLines;

pub use cla197::InvalidateDaDmaCache;

pub use cla197::SetGlobalBaseVertexIndex;

pub use cla197::SetGlobalBaseInstanceIndex;

pub use cla197::SetPsWarpWatermarks;

pub use cla197::SetPsRegisterWatermarks;

pub use cla197::StoreZcull;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetIteratedBlendConstantRed {
    pub v: u32,
}

impl ArrayMthd for SetIteratedBlendConstantRed {
    const CLASS: u16 = 0xa297;

    fn addr(i: usize) -> u16 {
        (0x1480 + i * 16).try_into().unwrap()
    }

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.v;
        assert!(field_u32 < (1 << 16));
        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetIteratedBlendConstantGreen {
    pub v: u32,
}

impl ArrayMthd for SetIteratedBlendConstantGreen {
    const CLASS: u16 = 0xa297;

    fn addr(i: usize) -> u16 {
        (0x1484 + i * 16).try_into().unwrap()
    }

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.v;
        assert!(field_u32 < (1 << 16));
        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetIteratedBlendConstantBlue {
    pub v: u32,
}

impl ArrayMthd for SetIteratedBlendConstantBlue {
    const CLASS: u16 = 0xa297;

    fn addr(i: usize) -> u16 {
        (0x1488 + i * 16).try_into().unwrap()
    }

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.v;
        assert!(field_u32 < (1 << 16));
        val |= field_u32;

        val
    }
}

pub use cla197::LoadZcull;

pub use cla197::SetSurfaceClipIdHeight;

pub use cla197::SetClipIdClearRectHorizontal;

pub use cla197::SetClipIdClearRectVertical;

pub use cla197::SetUserClipEnable;

pub use cla197::SetZpassPixelCount;

pub use cla197::SetPointSize;

pub use cla197::SetZcullStats;

pub use cla197::SetPointSprite;

pub use cla197::SetShaderExceptions;

pub use cla197::ClearReportValue;
pub use cla197::ClearReportValueType;

pub use cla197::SetAntiAliasEnable;

pub use cla197::SetZtSelect;

pub use cla197::SetAntiAliasAlphaControl;
pub use cla197::SetAntiAliasAlphaControlAlphaToCoverage;
pub use cla197::SetAntiAliasAlphaControlAlphaToOne;

pub use cla197::SetRenderEnableA;

pub use cla197::SetRenderEnableB;

pub use cla197::SetRenderEnableC;
pub use cla197::SetRenderEnableCMode;

pub use cla197::SetTexSamplerPoolA;

pub use cla197::SetTexSamplerPoolB;

pub use cla197::SetTexSamplerPoolC;

pub use cla197::SetSlopeScaleDepthBias;

pub use cla197::SetAntiAliasedLine;

pub use cla197::SetTexHeaderPoolA;

pub use cla197::SetTexHeaderPoolB;

pub use cla197::SetTexHeaderPoolC;

pub use cla197::SetActiveZcullRegion;

pub use cla197::SetTwoSidedStencilTest;

pub use cla197::SetBackStencilOpFail;
pub use cla197::SetBackStencilOpFailV;

pub use cla197::SetBackStencilOpZfail;
pub use cla197::SetBackStencilOpZfailV;

pub use cla197::SetBackStencilOpZpass;
pub use cla197::SetBackStencilOpZpassV;

pub use cla197::SetBackStencilFunc;
pub use cla197::SetBackStencilFuncV;

pub use cla197::SetSrgbWrite;

pub use cla197::SetDepthBias;

pub use cla197::SetZcullRegionFormat;
pub use cla197::SetZcullRegionFormatType;

pub use cla197::SetRtLayer;
pub use cla197::SetRtLayerControl;

pub use cla197::SetAntiAlias;
pub use cla197::SetAntiAliasSamples;

pub use cla197::SetEdgeFlag;

pub use cla197::DrawInlineIndex;

pub use cla197::SetInlineIndex2X16Align;

pub use cla197::DrawInlineIndex2X16;

pub use cla197::SetVertexGlobalBaseOffsetA;

pub use cla197::SetVertexGlobalBaseOffsetB;

pub use cla197::SetZcullRegionPixelOffsetA;

pub use cla197::SetZcullRegionPixelOffsetB;

pub use cla197::SetPointSpriteSelect;
pub use cla197::SetPointSpriteSelectOrigin;
pub use cla197::SetPointSpriteSelectRmode;
pub use cla197::SetPointSpriteSelectTexture0;
pub use cla197::SetPointSpriteSelectTexture1;
pub use cla197::SetPointSpriteSelectTexture2;
pub use cla197::SetPointSpriteSelectTexture3;
pub use cla197::SetPointSpriteSelectTexture4;
pub use cla197::SetPointSpriteSelectTexture5;
pub use cla197::SetPointSpriteSelectTexture6;
pub use cla197::SetPointSpriteSelectTexture7;
pub use cla197::SetPointSpriteSelectTexture8;
pub use cla197::SetPointSpriteSelectTexture9;

pub use cla197::SetProgramRegionA;

pub use cla197::SetProgramRegionB;

pub use cla197::SetAttributeDefault;
pub use cla197::SetAttributeDefaultColorFrontDiffuse;
pub use cla197::SetAttributeDefaultColorFrontSpecular;
pub use cla197::SetAttributeDefaultDx9Color0;
pub use cla197::SetAttributeDefaultDx9Color1ToColor15;
pub use cla197::SetAttributeDefaultFixedFncTexture;
pub use cla197::SetAttributeDefaultGenericVector;

pub use cla197::End;

pub use cla197::Begin;
pub use cla197::BeginInstanceId;
pub use cla197::BeginOp;
pub use cla197::BeginPrimitiveId;
pub use cla197::BeginSplitMode;

pub use cla197::SetVertexIdCopy;

pub use cla197::AddToPrimitiveId;

pub use cla197::LoadPrimitiveId;

pub use cla197::SetShaderBasedCull;

pub use cla197::SetClassVersion;

pub use cla197::SetVabPage;
pub use cla197::SetVabPageReadSelect;

pub use cla197::DrawInlineVertex;

pub use cla197::SetDaPrimitiveRestart;

pub use cla197::SetDaPrimitiveRestartIndex;

pub use cla197::SetDaOutput;

pub use cla197::SetAntiAliasedPoint;

pub use cla197::SetPointCenterMode;
pub use cla197::SetPointCenterModeV;

pub use cla197::SetLineSmoothParameters;
pub use cla197::SetLineSmoothParametersFalloff;

pub use cla197::SetLineStipple;

pub use cla197::SetLineSmoothEdgeTable;

pub use cla197::SetLineStippleParameters;

pub use cla197::SetProvokingVertex;
pub use cla197::SetProvokingVertexV;

pub use cla197::SetTwoSidedLight;

pub use cla197::SetPolygonStipple;

pub use cla197::SetShaderControl;
pub use cla197::SetShaderControlDefaultPartial;
pub use cla197::SetShaderControlFp32F2INanBehavior;
pub use cla197::SetShaderControlFp32NanBehavior;

pub use cla197::LaunchVertex;

pub use cla197::CheckClassVersion;

pub use cla197::SetSphVersion;

pub use cla197::CheckSphVersion;

pub use cla197::SetAlphaToCoverageOverride;
pub use cla197::SetAlphaToCoverageOverrideQualifyByAntiAliasEnable;
pub use cla197::SetAlphaToCoverageOverrideQualifyByPsSampleMaskOutput;

pub use cla197::SetPolygonStipplePattern;

pub use cla197::SetAamVersion;

pub use cla197::CheckAamVersion;

pub use cla197::SetZtLayer;

pub use cla197::SetVabMemoryAreaA;

pub use cla197::SetVabMemoryAreaB;

pub use cla197::SetVabMemoryAreaC;
pub use cla197::SetVabMemoryAreaCSize;

pub use cla197::SetIndexBufferA;

pub use cla197::SetIndexBufferB;

pub use cla197::SetIndexBufferC;

pub use cla197::SetIndexBufferD;

pub use cla197::SetIndexBufferE;
pub use cla197::SetIndexBufferEIndexSize;

pub use cla197::SetIndexBufferF;

pub use cla197::DrawIndexBuffer;

pub use cla197::DrawIndexBuffer32BeginEndInstanceFirst;
pub use cla197::DrawIndexBuffer32BeginEndInstanceFirstTopology;

pub use cla197::DrawIndexBuffer16BeginEndInstanceFirst;
pub use cla197::DrawIndexBuffer16BeginEndInstanceFirstTopology;

pub use cla197::DrawIndexBuffer8BeginEndInstanceFirst;
pub use cla197::DrawIndexBuffer8BeginEndInstanceFirstTopology;

pub use cla197::DrawIndexBuffer32BeginEndInstanceSubsequent;
pub use cla197::DrawIndexBuffer32BeginEndInstanceSubsequentTopology;

pub use cla197::DrawIndexBuffer16BeginEndInstanceSubsequent;
pub use cla197::DrawIndexBuffer16BeginEndInstanceSubsequentTopology;

pub use cla197::DrawIndexBuffer8BeginEndInstanceSubsequent;
pub use cla197::DrawIndexBuffer8BeginEndInstanceSubsequentTopology;

pub use cla197::SetDepthBiasClamp;

pub use cla197::SetVertexStreamInstanceA;

pub use cla197::SetVertexStreamInstanceB;

pub use cla197::SetAttributePointSize;

pub use cla197::OglSetCull;

pub use cla197::OglSetFrontFace;
pub use cla197::OglSetFrontFaceV;

pub use cla197::OglSetCullFace;
pub use cla197::OglSetCullFaceV;

pub use cla197::SetViewportPixel;
pub use cla197::SetViewportPixelCenter;

pub use cla197::SetViewportScaleOffset;

pub use cla197::InvalidateConstantBufferCache;

pub use cla197::SetViewportClipControl;
pub use cla197::SetViewportClipControlGeometryClip;
pub use cla197::SetViewportClipControlGeometryGuardband;
pub use cla197::SetViewportClipControlGeometryGuardbandZ;
pub use cla197::SetViewportClipControlLinePointCullGuardband;
pub use cla197::SetViewportClipControlPixelMaxZ;
pub use cla197::SetViewportClipControlPixelMinZ;

pub use cla197::SetUserClipOp;
pub use cla197::SetUserClipOpPlane0;
pub use cla197::SetUserClipOpPlane1;
pub use cla197::SetUserClipOpPlane2;
pub use cla197::SetUserClipOpPlane3;
pub use cla197::SetUserClipOpPlane4;
pub use cla197::SetUserClipOpPlane5;
pub use cla197::SetUserClipOpPlane6;
pub use cla197::SetUserClipOpPlane7;

pub use cla197::SetRenderEnableOverride;
pub use cla197::SetRenderEnableOverrideMode;

pub use cla197::SetPrimitiveTopologyControl;
pub use cla197::SetPrimitiveTopologyControlOverride;

pub use cla197::SetWindowClipEnable;

pub use cla197::SetWindowClipType;
pub use cla197::SetWindowClipTypeV;

pub use cla197::InvalidateZcull;
pub use cla197::InvalidateZcullV;

pub use cla197::SetZcull;

pub use cla197::SetZcullBounds;

pub use cla197::SetPrimitiveTopology;
pub use cla197::SetPrimitiveTopologyV;

pub use cla197::ZcullSync;

pub use cla197::SetClipIdTest;

pub use cla197::SetSurfaceClipIdWidth;

pub use cla197::SetClipId;

pub use cla197::SetDepthBoundsTest;

pub use cla197::SetBlendFloatOption;

pub use cla197::SetLogicOp;

pub use cla197::SetLogicOpFunc;
pub use cla197::SetLogicOpFuncV;

pub use cla197::SetZCompression;

pub use cla197::ClearSurface;

pub use cla197::ClearClipIdSurface;

pub use cla197::SetColorCompression;

pub use cla197::SetCtWrite;

pub use cla197::PipeNop;

pub use cla197::SetSpare00;

pub use cla197::SetSpare01;

pub use cla197::SetSpare02;

pub use cla197::SetSpare03;

pub use cla197::SetReportSemaphoreA;

pub use cla197::SetReportSemaphoreB;

pub use cla197::SetReportSemaphoreC;

pub use cla197::SetReportSemaphoreD;
pub use cla197::SetReportSemaphoreDAcquire;
pub use cla197::SetReportSemaphoreDComparison;
pub use cla197::SetReportSemaphoreDOperation;
pub use cla197::SetReportSemaphoreDPipelineLocation;
pub use cla197::SetReportSemaphoreDReductionFormat;
pub use cla197::SetReportSemaphoreDReductionOp;
pub use cla197::SetReportSemaphoreDRelease;
pub use cla197::SetReportSemaphoreDReport;
pub use cla197::SetReportSemaphoreDStructureSize;

pub use cla197::SetVertexStreamAFormat;

pub use cla197::SetVertexStreamALocationA;

pub use cla197::SetVertexStreamALocationB;

pub use cla197::SetVertexStreamAFrequency;

pub use cla197::SetVertexStreamBFormat;

pub use cla197::SetVertexStreamBLocationA;

pub use cla197::SetVertexStreamBLocationB;

pub use cla197::SetVertexStreamBFrequency;

pub use cla197::SetBlendPerTargetSeparateForAlpha;

pub use cla197::SetBlendPerTargetColorOp;
pub use cla197::SetBlendPerTargetColorOpV;

pub use cla197::SetBlendPerTargetColorSourceCoeff;
pub use cla197::SetBlendPerTargetColorSourceCoeffV;

pub use cla197::SetBlendPerTargetColorDestCoeff;
pub use cla197::SetBlendPerTargetColorDestCoeffV;

pub use cla197::SetBlendPerTargetAlphaOp;
pub use cla197::SetBlendPerTargetAlphaOpV;

pub use cla197::SetBlendPerTargetAlphaSourceCoeff;
pub use cla197::SetBlendPerTargetAlphaSourceCoeffV;

pub use cla197::SetBlendPerTargetAlphaDestCoeff;
pub use cla197::SetBlendPerTargetAlphaDestCoeffV;

pub use cla197::SetVertexStreamLimitAA;

pub use cla197::SetVertexStreamLimitAB;

pub use cla197::SetVertexStreamLimitBA;

pub use cla197::SetVertexStreamLimitBB;

pub use cla197::SetPipelineShader;
pub use cla197::SetPipelineShaderType;

pub use cla197::SetPipelineProgram;

pub use cla197::SetPipelineReservedA;

pub use cla197::SetPipelineRegisterCount;

pub use cla197::SetPipelineBinding;

pub use cla197::SetPipelineReservedB;

pub use cla197::SetPipelineReservedC;

pub use cla197::SetPipelineReservedD;

pub use cla197::SetPipelineReservedE;

pub use cla197::SetFalcon00;

pub use cla197::SetFalcon01;

pub use cla197::SetFalcon02;

pub use cla197::SetFalcon03;

pub use cla197::SetFalcon04;

pub use cla197::SetFalcon05;

pub use cla197::SetFalcon06;

pub use cla197::SetFalcon07;

pub use cla197::SetFalcon08;

pub use cla197::SetFalcon09;

pub use cla197::SetFalcon10;

pub use cla197::SetFalcon11;

pub use cla197::SetFalcon12;

pub use cla197::SetFalcon13;

pub use cla197::SetFalcon14;

pub use cla197::SetFalcon15;

pub use cla197::SetFalcon16;

pub use cla197::SetFalcon17;

pub use cla197::SetFalcon18;

pub use cla197::SetFalcon19;

pub use cla197::SetFalcon20;

pub use cla197::SetFalcon21;

pub use cla197::SetFalcon22;

pub use cla197::SetFalcon23;

pub use cla197::SetFalcon24;

pub use cla197::SetFalcon25;

pub use cla197::SetFalcon26;

pub use cla197::SetFalcon27;

pub use cla197::SetFalcon28;

pub use cla197::SetFalcon29;

pub use cla197::SetFalcon30;

pub use cla197::SetFalcon31;

pub use cla197::SetConstantBufferSelectorA;

pub use cla197::SetConstantBufferSelectorB;

pub use cla197::SetConstantBufferSelectorC;

pub use cla197::LoadConstantBufferOffset;

pub use cla197::LoadConstantBuffer;

pub use cla197::BindGroupReservedA;

pub use cla197::BindGroupReservedB;

pub use cla197::BindGroupReservedC;

pub use cla197::BindGroupReservedD;

pub use cla197::BindGroupConstantBuffer;

pub use cla197::SetColorClamp;

pub use cla197::NoopXXXSetValve;
pub use cla197::NoopXXXSetValveHigherPriority;

pub use cla197::SetBindlessTexture;

pub use cla197::SetTrapHandler;

pub use cla197::SetShaderPerformanceCounterValue;

pub use cla197::SetShaderPerformanceCounterEvent;

pub use cla197::SetShaderPerformanceCounterControlA;

pub use cla197::SetShaderPerformanceCounterControlB;

pub use cla197::SetShaderPerformanceCounterTrapControl;

pub use cla197::SetMmeShadowScratch;

pub use cla197::CallMmeMacro;

pub use cla197::CallMmeData;
