use crate::ArrayMthd;
use crate::Mthd;

use crate::classes::cl9097::mthd as cl9097;

// parsed class NV9297

pub use cl9097::SetObject;

pub use cl9097::NoOperation;

pub use cl9097::SetNotifyA;

pub use cl9097::SetNotifyB;

pub use cl9097::Notify;
pub use cl9097::NotifyType;

pub use cl9097::WaitForIdle;

pub use cl9097::LoadMmeInstructionRamPointer;

pub use cl9097::LoadMmeInstructionRam;

pub use cl9097::LoadMmeStartAddressRamPointer;

pub use cl9097::LoadMmeStartAddressRam;

pub use cl9097::SetMmeShadowRamControl;
pub use cl9097::SetMmeShadowRamControlMode;

pub use cl9097::PeerSemaphoreReleaseOffsetUpper;

pub use cl9097::PeerSemaphoreReleaseOffset;

pub use cl9097::SetGlobalRenderEnableA;

pub use cl9097::SetGlobalRenderEnableB;

pub use cl9097::SetGlobalRenderEnableC;
pub use cl9097::SetGlobalRenderEnableCMode;

pub use cl9097::SendGoIdle;

pub use cl9097::PmTrigger;

pub use cl9097::SetInstrumentationMethodHeader;

pub use cl9097::SetInstrumentationMethodData;

pub use cl9097::RunDsNow;

pub use cl9097::SetOpportunisticEarlyZHysteresis;
pub use cl9097::SetOpportunisticEarlyZHysteresisAccumulatedPrimAreaThreshold;

pub use cl9097::SetRasterPipeSyncControl;

pub use cl9097::SetAliasedLineWidthEnable;

pub use cl9097::SetApiMandatedEarlyZ;

pub use cl9097::SetGsDmFifo;

pub use cl9097::SetL2CacheControlForRopPrefetchReadRequests;
pub use cl9097::SetL2CacheControlForRopPrefetchReadRequestsPolicy;

pub use cl9097::InvalidateShaderCaches;

pub use cl9097::SetVabVertex3F;

pub use cl9097::SetVabVertex4F;

pub use cl9097::SetVabNormal3F;

pub use cl9097::SetVabColor3F;

pub use cl9097::SetVabColor4F;

pub use cl9097::SetVabColor4Ub;

pub use cl9097::SetVabTexCoord1F;

pub use cl9097::SetVabTexCoord2F;

pub use cl9097::SetVabTexCoord3F;

pub use cl9097::SetVabTexCoord4F;

pub use cl9097::SetGaToVaMappingMode;
pub use cl9097::SetGaToVaMappingModeV;

pub use cl9097::LoadGaToVaMappingEntry;

pub use cl9097::SetTaskCircularBufferThrottle;

pub use cl9097::SetPrimCircularBufferThrottle;

pub use cl9097::FlushAndInvalidateRopMiniCache;

pub use cl9097::SetSurfaceClipIdBlockSize;
pub use cl9097::SetSurfaceClipIdBlockSizeDepth;
pub use cl9097::SetSurfaceClipIdBlockSizeHeight;
pub use cl9097::SetSurfaceClipIdBlockSizeWidth;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetAlphaCircularBufferSize {
    pub cache_lines_per_sm: u32,
}

impl Mthd for SetAlphaCircularBufferSize {
    const ADDR: u16 = 0x02dc;
    const CLASS: u16 = 0x9297;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.cache_lines_per_sm;
        assert!(field_u32 < (1 << 10));
        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetTexHeaderExtendedDimensions {
    pub enable: bool,
}

impl Mthd for SetTexHeaderExtendedDimensions {
    const ADDR: u16 = 0x02e0;
    const CLASS: u16 = 0x9297;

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
pub struct SetZcullRopBypass {
    pub enable: bool,
    pub no_stall: bool,
    pub cull_everything: bool,
    pub threshold: u32,
}

impl Mthd for SetZcullRopBypass {
    const ADDR: u16 = 0x02e4;
    const CLASS: u16 = 0x9297;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.enable as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32;

        let field_u32 = self.no_stall as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 4;

        let field_u32 = self.cull_everything as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 8;

        let field_u32 = self.threshold;
        assert!(field_u32 < (1 << 4));
        val |= field_u32 << 12;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetZcullSubregion {
    pub enable: bool,
    pub normalized_aliquots: u32,
}

impl Mthd for SetZcullSubregion {
    const ADDR: u16 = 0x02e8;
    const CLASS: u16 = 0x9297;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.enable as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32;

        let field_u32 = self.normalized_aliquots;
        assert!(field_u32 < (1 << 24));
        val |= field_u32 << 4;

        val
    }
}

pub use cl9097::SetRasterBoundingBox;
pub use cl9097::SetRasterBoundingBoxMode;

pub use cl9097::PeerSemaphoreRelease;

#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum SetZcullSubregionAllocationFormat {
    Z16x16x2_4x4 = 0x00000000,
    Zs16x16_4x4 = 0x00000001,
    Z16x16_4x2 = 0x00000002,
    Z16x16_2x4 = 0x00000003,
    Z16x8_4x4 = 0x00000004,
    Z8x8_4x2 = 0x00000005,
    Z8x8_2x4 = 0x00000006,
    Z16x16_4x8 = 0x00000007,
    Z4x8_2x2 = 0x00000008,
    Zs16x8_4x2 = 0x00000009,
    Zs16x8_2x4 = 0x0000000a,
    Zs8x8_2x2 = 0x0000000b,
    Z4x8_1x1 = 0x0000000c,
    None = 0x0000000f,
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetZcullSubregionAllocation {
    pub subregion_id: u32,
    pub aliquots: u32,
    pub format: SetZcullSubregionAllocationFormat,
}

impl Mthd for SetZcullSubregionAllocation {
    const ADDR: u16 = 0x02f8;
    const CLASS: u16 = 0x9297;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.subregion_id;
        assert!(field_u32 < (1 << 8));
        val |= field_u32;

        let field_u32 = self.aliquots;
        assert!(field_u32 < (1 << 16));
        val |= field_u32 << 8;

        let field_u32 = self.format as u32;
        assert!(field_u32 < (1 << 4));
        val |= field_u32 << 24;

        val
    }
}

#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum AssignZcullSubregionsAlgorithm {
    Static = 0x00000000,
    Adaptive = 0x00000001,
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct AssignZcullSubregions {
    pub algorithm: AssignZcullSubregionsAlgorithm,
}

impl Mthd for AssignZcullSubregions {
    const ADDR: u16 = 0x02fc;
    const CLASS: u16 = 0x9297;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.algorithm as u32;
        assert!(field_u32 < (1 << 2));
        val |= field_u32;

        val
    }
}

pub use cl9097::SetPsOutputSampleMaskUsage;
pub use cl9097::SetPsOutputSampleMaskUsageQualifyByAntiAliasEnable;

pub use cl9097::DrawZeroIndex;

#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum SetL1ConfigurationDirectlyAddressableMemory {
    Size16kb = 0x00000001,
    Size48kb = 0x00000003,
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetL1Configuration {
    pub directly_addressable_memory: SetL1ConfigurationDirectlyAddressableMemory,
}

impl Mthd for SetL1Configuration {
    const ADDR: u16 = 0x0308;
    const CLASS: u16 = 0x9297;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.directly_addressable_memory as u32;
        assert!(field_u32 < (1 << 3));
        val |= field_u32;

        val
    }
}

pub use cl9097::SetRenderEnableControl;

pub use cl9097::XXXSetCtEnable;

pub use cl9097::SetIeeeCleanUpdate;

pub use cl9097::SetSnapGridLine;
pub use cl9097::SetSnapGridLineLocationsPerPixel;
pub use cl9097::SetSnapGridLineRoundingMode;

pub use cl9097::SetSnapGridNonLine;
pub use cl9097::SetSnapGridNonLineLocationsPerPixel;
pub use cl9097::SetSnapGridNonLineRoundingMode;

pub use cl9097::SetTessellationParameters;
pub use cl9097::SetTessellationParametersDomainType;
pub use cl9097::SetTessellationParametersOutputPrimitives;
pub use cl9097::SetTessellationParametersSpacing;

pub use cl9097::SetTessellationLodU0OrDensity;

pub use cl9097::SetTessellationLodV0OrDetail;

pub use cl9097::SetTessellationLodU1OrW0;

pub use cl9097::SetTessellationLodV1;

pub use cl9097::SetTgLodInteriorU;

pub use cl9097::SetTgLodInteriorV;

pub use cl9097::ReservedTg07;

pub use cl9097::ReservedTg08;

pub use cl9097::ReservedTg09;

pub use cl9097::ReservedTg10;

pub use cl9097::ReservedTg11;

pub use cl9097::ReservedTg12;

pub use cl9097::ReservedTg13;

pub use cl9097::ReservedTg14;

pub use cl9097::ReservedTg15;

pub use cl9097::SetSubtilingPerfKnobA;

pub use cl9097::SetSubtilingPerfKnobB;

pub use cl9097::SetSubtilingPerfKnobC;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetZcullSubregionToReport {
    pub enable: bool,
    pub subregion_id: u32,
}

impl Mthd for SetZcullSubregionToReport {
    const ADDR: u16 = 0x036c;
    const CLASS: u16 = 0x9297;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.enable as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32;

        let field_u32 = self.subregion_id;
        assert!(field_u32 < (1 << 8));
        val |= field_u32 << 4;

        val
    }
}

#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum SetZcullSubregionReportTypeType {
    DepthTest = 0x00000000,
    DepthTestNoAccept = 0x00000001,
    DepthTestLateZ = 0x00000002,
    StencilTest = 0x00000003,
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetZcullSubregionReportType {
    pub enable: bool,
    pub type_: SetZcullSubregionReportTypeType,
}

impl Mthd for SetZcullSubregionReportType {
    const ADDR: u16 = 0x0370;
    const CLASS: u16 = 0x9297;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.enable as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32;

        let field_u32 = self.type_ as u32;
        assert!(field_u32 < (1 << 3));
        val |= field_u32 << 4;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetBalancedPrimitiveWorkload {
    pub in_unpartitioned_mode: bool,
    pub in_timesliced_mode: bool,
}

impl Mthd for SetBalancedPrimitiveWorkload {
    const ADDR: u16 = 0x0374;
    const CLASS: u16 = 0x9297;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.in_unpartitioned_mode as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32;

        let field_u32 = self.in_timesliced_mode as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 4;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetMaxPatchesPerBatch {
    pub v: u32,
}

impl Mthd for SetMaxPatchesPerBatch {
    const ADDR: u16 = 0x0378;
    const CLASS: u16 = 0x9297;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.v;
        assert!(field_u32 < (1 << 6));
        val |= field_u32;

        val
    }
}

pub use cl9097::SetRasterEnable;

pub use cl9097::SetStreamOutBufferEnable;

pub use cl9097::SetStreamOutBufferAddressA;

pub use cl9097::SetStreamOutBufferAddressB;

pub use cl9097::SetStreamOutBufferSize;

pub use cl9097::SetStreamOutBufferLoadWritePointer;

pub use cl9097::SetVabDataTypeless;

pub use cl9097::SetStreamOutControlStream;

pub use cl9097::SetStreamOutControlComponentCount;

pub use cl9097::SetStreamOutControlStride;

pub use cl9097::SetRasterInput;

pub use cl9097::SetStreamOutput;

pub use cl9097::SetDaPrimitiveRestartTopologyChange;

pub use cl9097::SetAlphaFraction;

pub use cl9097::SetHybridAntiAliasControl;
pub use cl9097::SetHybridAntiAliasControlCentroid;

pub use cl9097::SetMaxTiWarpsPerBatch;

pub use cl9097::SetShaderLocalMemoryWindow;

pub use cl9097::SetShaderLocalMemoryA;

pub use cl9097::SetShaderLocalMemoryB;

pub use cl9097::SetShaderLocalMemoryC;

pub use cl9097::SetShaderLocalMemoryD;

pub use cl9097::SetShaderLocalMemoryE;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetColorZeroBandwidthClear {
    pub slot_disable_mask: u32,
}

impl Mthd for SetColorZeroBandwidthClear {
    const ADDR: u16 = 0x07a4;
    const CLASS: u16 = 0x9297;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.slot_disable_mask;
        assert!(field_u32 < (1 << 15));
        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetZZeroBandwidthClear {
    pub slot_disable_mask: u32,
}

impl Mthd for SetZZeroBandwidthClear {
    const ADDR: u16 = 0x07a8;
    const CLASS: u16 = 0x9297;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.slot_disable_mask;
        assert!(field_u32 < (1 << 15));
        val |= field_u32;

        val
    }
}

pub use cl9097::SetVabVertex2F;

pub use cl9097::SetZcullRegionSizeA;

pub use cl9097::SetZcullRegionSizeB;

pub use cl9097::SetZcullRegionSizeC;

pub use cl9097::SetZcullRegionPixelOffsetC;

pub use cl9097::SetCullBeforeFetch;

pub use cl9097::SetZcullRegionLocation;

pub use cl9097::SetZcullRegionAliquots;

pub use cl9097::SetZcullStorageA;

pub use cl9097::SetZcullStorageB;

pub use cl9097::SetZcullStorageC;

pub use cl9097::SetZcullStorageD;

pub use cl9097::SetZtReadOnly;

pub use cl9097::SetColorTargetA;

pub use cl9097::SetColorTargetB;

pub use cl9097::SetColorTargetWidth;

pub use cl9097::SetColorTargetHeight;

#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum SetColorTargetFormatV {
    Disabled = 0x00000000,
    Rf32Gf32Bf32Af32 = 0x000000c0,
    Rs32Gs32Bs32As32 = 0x000000c1,
    Ru32Gu32Bu32Au32 = 0x000000c2,
    Rf32Gf32Bf32X32 = 0x000000c3,
    Rs32Gs32Bs32X32 = 0x000000c4,
    Ru32Gu32Bu32X32 = 0x000000c5,
    R16G16B16A16 = 0x000000c6,
    Rn16Gn16Bn16An16 = 0x000000c7,
    Rs16Gs16Bs16As16 = 0x000000c8,
    Ru16Gu16Bu16Au16 = 0x000000c9,
    Rf16Gf16Bf16Af16 = 0x000000ca,
    Rf32Gf32 = 0x000000cb,
    Rs32Gs32 = 0x000000cc,
    Ru32Gu32 = 0x000000cd,
    Rf16Gf16Bf16X16 = 0x000000ce,
    A8R8G8B8 = 0x000000cf,
    A8Rl8Gl8Bl8 = 0x000000d0,
    A2B10G10R10 = 0x000000d1,
    Au2Bu10Gu10Ru10 = 0x000000d2,
    A8B8G8R8 = 0x000000d5,
    A8Bl8Gl8Rl8 = 0x000000d6,
    An8Bn8Gn8Rn8 = 0x000000d7,
    As8Bs8Gs8Rs8 = 0x000000d8,
    Au8Bu8Gu8Ru8 = 0x000000d9,
    R16G16 = 0x000000da,
    Rn16Gn16 = 0x000000db,
    Rs16Gs16 = 0x000000dc,
    Ru16Gu16 = 0x000000dd,
    Rf16Gf16 = 0x000000de,
    A2R10G10B10 = 0x000000df,
    Bf10Gf11Rf11 = 0x000000e0,
    Rs32 = 0x000000e3,
    Ru32 = 0x000000e4,
    Rf32 = 0x000000e5,
    X8R8G8B8 = 0x000000e6,
    X8Rl8Gl8Bl8 = 0x000000e7,
    R5G6B5 = 0x000000e8,
    A1R5G5B5 = 0x000000e9,
    G8R8 = 0x000000ea,
    Gn8Rn8 = 0x000000eb,
    Gs8Rs8 = 0x000000ec,
    Gu8Ru8 = 0x000000ed,
    R16 = 0x000000ee,
    Rn16 = 0x000000ef,
    Rs16 = 0x000000f0,
    Ru16 = 0x000000f1,
    Rf16 = 0x000000f2,
    R8 = 0x000000f3,
    Rn8 = 0x000000f4,
    Rs8 = 0x000000f5,
    Ru8 = 0x000000f6,
    A8 = 0x000000f7,
    X1R5G5B5 = 0x000000f8,
    X8B8G8R8 = 0x000000f9,
    X8Bl8Gl8Rl8 = 0x000000fa,
    Z1R5G5B5 = 0x000000fb,
    O1R5G5B5 = 0x000000fc,
    Z8R8G8B8 = 0x000000fd,
    O8R8G8B8 = 0x000000fe,
    R32 = 0x000000ff,
    A16 = 0x00000040,
    Af16 = 0x00000041,
    Af32 = 0x00000042,
    A8R8 = 0x00000043,
    R16A16 = 0x00000044,
    Rf16Af16 = 0x00000045,
    Rf32Af32 = 0x00000046,
    B8G8R8A8 = 0x00000047,
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetColorTargetFormat {
    pub v: SetColorTargetFormatV,
}

impl ArrayMthd for SetColorTargetFormat {
    const CLASS: u16 = 0x9297;

    fn addr(i: usize) -> u16 {
        (0x0810 + i * 64).try_into().unwrap()
    }

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.v as u32;
        assert!(field_u32 < (1 << 8));
        val |= field_u32;

        val
    }
}

pub use cl9097::SetColorTargetMemory;
pub use cl9097::SetColorTargetMemoryBlockDepth;
pub use cl9097::SetColorTargetMemoryBlockHeight;
pub use cl9097::SetColorTargetMemoryBlockWidth;
pub use cl9097::SetColorTargetMemoryLayout;
pub use cl9097::SetColorTargetMemoryThirdDimensionControl;

pub use cl9097::SetColorTargetThirdDimension;

pub use cl9097::SetColorTargetArrayPitch;

pub use cl9097::SetColorTargetLayer;

pub use cl9097::SetColorTargetMark;

pub use cl9097::SetViewportScaleX;

pub use cl9097::SetViewportScaleY;

pub use cl9097::SetViewportScaleZ;

pub use cl9097::SetViewportOffsetX;

pub use cl9097::SetViewportOffsetY;

pub use cl9097::SetViewportOffsetZ;

pub use cl9097::SetViewportClipHorizontal;

pub use cl9097::SetViewportClipVertical;

pub use cl9097::SetViewportClipMinZ;

pub use cl9097::SetViewportClipMaxZ;

pub use cl9097::SetWindowClipHorizontal;

pub use cl9097::SetWindowClipVertical;

pub use cl9097::SetClipIdExtentX;

pub use cl9097::SetClipIdExtentY;

pub use cl9097::SetMaxStreamOutputGsInstancesPerTask;

pub use cl9097::SetApiVisibleCallLimit;
pub use cl9097::SetApiVisibleCallLimitV;

pub use cl9097::SetStatisticsCounter;

pub use cl9097::SetClearRectHorizontal;

pub use cl9097::SetClearRectVertical;

pub use cl9097::SetVertexArrayStart;

pub use cl9097::DrawVertexArray;

pub use cl9097::SetViewportZClip;
pub use cl9097::SetViewportZClipRange;

pub use cl9097::SetColorClearValue;

pub use cl9097::SetZClearValue;

pub use cl9097::SetShaderCacheControl;

pub use cl9097::SetReduceColorThresholdsEnable;

pub use cl9097::SetStencilClearValue;

pub use cl9097::SetFrontPolygonMode;
pub use cl9097::SetFrontPolygonModeV;

pub use cl9097::SetBackPolygonMode;
pub use cl9097::SetBackPolygonModeV;

pub use cl9097::SetPolySmooth;

pub use cl9097::SetZtMark;

pub use cl9097::SetZcullDirFormat;
pub use cl9097::SetZcullDirFormatZdir;
pub use cl9097::SetZcullDirFormatZformat;

pub use cl9097::SetPolyOffsetPoint;

pub use cl9097::SetPolyOffsetLine;

pub use cl9097::SetPolyOffsetFill;

pub use cl9097::SetPatch;

pub use cl9097::SetZcullCriterion;
pub use cl9097::SetZcullCriterionSfunc;

pub use cl9097::XXXSetDaAttributeCacheLine;
pub use cl9097::XXXSetDaAttributeCacheLineV;

pub use cl9097::SetSmTimeoutInterval;

pub use cl9097::SetDaPrimitiveRestartVertexArray;

pub use cl9097::SetDrawInlineVertexVabUpdate;

pub use cl9097::XXXSetReduceColor;

pub use cl9097::SetWindowOffsetX;

pub use cl9097::SetWindowOffsetY;

pub use cl9097::SetScissorEnable;

pub use cl9097::SetScissorHorizontal;

pub use cl9097::SetScissorVertical;

pub use cl9097::SetVabNormal3S;

pub use cl9097::SetBackStencilFuncRef;

pub use cl9097::SetBackStencilMask;

pub use cl9097::SetBackStencilFuncMask;

pub use cl9097::SetVertexStreamSubstituteA;

pub use cl9097::SetVertexStreamSubstituteB;

pub use cl9097::SetLineModePolygonClip;
pub use cl9097::SetLineModePolygonClipGeneratedEdge;

pub use cl9097::SetSingleCtWriteControl;

pub use cl9097::SetVtgWarpWatermarks;

pub use cl9097::SetDepthBoundsMin;

pub use cl9097::SetDepthBoundsMax;

pub use cl9097::SetCtMrtEnable;

pub use cl9097::SetNonmultisampledZ;
pub use cl9097::SetNonmultisampledZV;

pub use cl9097::SetSampleMaskX0Y0;

pub use cl9097::SetSampleMaskX1Y0;

pub use cl9097::SetSampleMaskX0Y1;

pub use cl9097::SetSampleMaskX1Y1;

pub use cl9097::SetSurfaceClipIdMemoryA;

pub use cl9097::SetSurfaceClipIdMemoryB;

pub use cl9097::SetBlendOptControl;

pub use cl9097::SetZtA;

pub use cl9097::SetZtB;

pub use cl9097::SetZtFormat;
pub use cl9097::SetZtFormatV;

pub use cl9097::SetZtBlockSize;
pub use cl9097::SetZtBlockSizeDepth;
pub use cl9097::SetZtBlockSizeHeight;
pub use cl9097::SetZtBlockSizeWidth;

pub use cl9097::SetZtArrayPitch;

pub use cl9097::SetSurfaceClipHorizontal;

pub use cl9097::SetSurfaceClipVertical;

pub use cl9097::SetL2CacheControlForVafRequests;
pub use cl9097::SetL2CacheControlForVafRequestsPolicy;

pub use cl9097::SetForceOneTextureUnit;

pub use cl9097::SetTessellationCutHeight;

pub use cl9097::SetMaxGsInstancesPerTask;

pub use cl9097::SetMaxGsOutputVerticesPerTask;

pub use cl9097::SetGsOutputCbStorageMultiplier;

pub use cl9097::SetBetaCbStorageConstraint;

pub use cl9097::SetTiOutputCbStorageMultiplier;

pub use cl9097::SetAlphaCbStorageConstraint;

pub use cl9097::SetSpareNoop00;

pub use cl9097::SetSpareNoop01;

pub use cl9097::SetSpareNoop02;

pub use cl9097::SetSpareNoop03;

pub use cl9097::SetSpareNoop04;

pub use cl9097::SetSpareNoop05;

pub use cl9097::SetSpareNoop06;

pub use cl9097::SetSpareNoop07;

pub use cl9097::SetSpareNoop08;

pub use cl9097::SetSpareNoop09;

pub use cl9097::SetSpareNoop10;

pub use cl9097::SetSpareNoop11;

pub use cl9097::SetSpareNoop12;

pub use cl9097::SetSpareNoop13;

pub use cl9097::SetSpareNoop14;

pub use cl9097::SetSpareNoop15;

pub use cl9097::SetReduceColorThresholdsUnorm8;

pub use cl9097::SetReduceColorThresholdsUnorm10;

pub use cl9097::SetReduceColorThresholdsUnorm16;

pub use cl9097::SetReduceColorThresholdsFp11;

pub use cl9097::SetReduceColorThresholdsFp16;

pub use cl9097::SetReduceColorThresholdsSrgb8;

pub use cl9097::UnbindAll;

pub use cl9097::SetClearSurfaceControl;

pub use cl9097::SetL2CacheControlForRopNoninterlockedReadRequests;
pub use cl9097::SetL2CacheControlForRopNoninterlockedReadRequestsPolicy;

pub use cl9097::NoOperationDataHi;

pub use cl9097::SetDepthBiasControl;

pub use cl9097::PmTriggerEnd;

pub use cl9097::SetVertexIdBase;

pub use cl9097::SetDaOutputAttributeSkipMaskA;

pub use cl9097::SetDaOutputAttributeSkipMaskB;

pub use cl9097::SetBlendPerFormatEnable;

pub use cl9097::FlushPendingWrites;

pub use cl9097::SetVabDataControl;
pub use cl9097::SetVabDataControlFormat;

pub use cl9097::SetVabData;

pub use cl9097::SetVertexAttributeA;
pub use cl9097::SetVertexAttributeAComponentBitWidths;
pub use cl9097::SetVertexAttributeANumericalType;
pub use cl9097::SetVertexAttributeASource;

pub use cl9097::SetVertexAttributeB;
pub use cl9097::SetVertexAttributeBComponentBitWidths;
pub use cl9097::SetVertexAttributeBNumericalType;
pub use cl9097::SetVertexAttributeBSource;

pub use cl9097::DrawVertexArrayBeginEndInstanceFirst;
pub use cl9097::DrawVertexArrayBeginEndInstanceFirstTopology;

pub use cl9097::DrawVertexArrayBeginEndInstanceSubsequent;
pub use cl9097::DrawVertexArrayBeginEndInstanceSubsequentTopology;

pub use cl9097::SetCtSelect;

pub use cl9097::SetCompressionThreshold;
pub use cl9097::SetCompressionThresholdSamples;

pub use cl9097::SetZtSizeA;

pub use cl9097::SetZtSizeB;

pub use cl9097::SetZtSizeC;
pub use cl9097::SetZtSizeCControl;

pub use cl9097::SetSamplerBinding;
pub use cl9097::SetSamplerBindingV;

pub use cl9097::DrawAuto;

pub use cl9097::SetCircularBufferSize;

pub use cl9097::SetVtgRegisterWatermarks;

pub use cl9097::InvalidateTextureDataCacheNoWfi;
pub use cl9097::InvalidateTextureDataCacheNoWfiLines;

pub use cl9097::SetL2CacheControlForRopInterlockedReadRequests;
pub use cl9097::SetL2CacheControlForRopInterlockedReadRequestsPolicy;

pub use cl9097::SetDaPrimitiveRestartIndexTopologyChange;

pub use cl9097::SetShaderScheduling;
pub use cl9097::SetShaderSchedulingMode;

pub use cl9097::ClearZcullRegion;

pub use cl9097::SetDepthTest;

pub use cl9097::SetFillMode;
pub use cl9097::SetFillModeV;

pub use cl9097::SetShadeMode;
pub use cl9097::SetShadeModeV;

pub use cl9097::SetL2CacheControlForRopNoninterlockedWriteRequests;
pub use cl9097::SetL2CacheControlForRopNoninterlockedWriteRequestsPolicy;

pub use cl9097::SetL2CacheControlForRopInterlockedWriteRequests;
pub use cl9097::SetL2CacheControlForRopInterlockedWriteRequestsPolicy;

pub use cl9097::SetAlphaToCoverageDitherControl;
pub use cl9097::SetAlphaToCoverageDitherControlDitherFootprint;

pub use cl9097::SetBlendStatePerTarget;

pub use cl9097::SetDepthWrite;

pub use cl9097::SetAlphaTest;

pub use cl9097::SetInlineIndex4X8Align;

pub use cl9097::DrawInlineIndex4X8;

pub use cl9097::D3DSetCullMode;
pub use cl9097::D3DSetCullModeV;

pub use cl9097::SetDepthFunc;
pub use cl9097::SetDepthFuncV;

pub use cl9097::SetAlphaRef;

pub use cl9097::SetAlphaFunc;
pub use cl9097::SetAlphaFuncV;

pub use cl9097::SetDrawAutoStride;

pub use cl9097::SetBlendConstRed;

pub use cl9097::SetBlendConstGreen;

pub use cl9097::SetBlendConstBlue;

pub use cl9097::SetBlendConstAlpha;

pub use cl9097::InvalidateSamplerCache;
pub use cl9097::InvalidateSamplerCacheLines;

pub use cl9097::InvalidateTextureHeaderCache;
pub use cl9097::InvalidateTextureHeaderCacheLines;

pub use cl9097::InvalidateTextureDataCache;
pub use cl9097::InvalidateTextureDataCacheLevels;
pub use cl9097::InvalidateTextureDataCacheLines;

pub use cl9097::SetBlendSeparateForAlpha;

pub use cl9097::SetBlendColorOp;
pub use cl9097::SetBlendColorOpV;

pub use cl9097::SetBlendColorSourceCoeff;
pub use cl9097::SetBlendColorSourceCoeffV;

pub use cl9097::SetBlendColorDestCoeff;
pub use cl9097::SetBlendColorDestCoeffV;

pub use cl9097::SetBlendAlphaOp;
pub use cl9097::SetBlendAlphaOpV;

pub use cl9097::SetBlendAlphaSourceCoeff;
pub use cl9097::SetBlendAlphaSourceCoeffV;

pub use cl9097::SetGlobalColorKey;

pub use cl9097::SetBlendAlphaDestCoeff;
pub use cl9097::SetBlendAlphaDestCoeffV;

pub use cl9097::SetSingleRopControl;

pub use cl9097::SetBlend;

pub use cl9097::SetStencilTest;

pub use cl9097::SetStencilOpFail;
pub use cl9097::SetStencilOpFailV;

pub use cl9097::SetStencilOpZfail;
pub use cl9097::SetStencilOpZfailV;

pub use cl9097::SetStencilOpZpass;
pub use cl9097::SetStencilOpZpassV;

pub use cl9097::SetStencilFunc;
pub use cl9097::SetStencilFuncV;

pub use cl9097::SetStencilFuncRef;

pub use cl9097::SetStencilFuncMask;

pub use cl9097::SetStencilMask;

pub use cl9097::SetDrawAutoStart;

pub use cl9097::SetPsSaturate;

pub use cl9097::SetWindowOrigin;
pub use cl9097::SetWindowOriginMode;

pub use cl9097::SetLineWidthFloat;

pub use cl9097::SetAliasedLineWidthFloat;

pub use cl9097::SetLineMultisampleOverride;

pub use cl9097::SetAlphaHysteresis;

pub use cl9097::InvalidateSamplerCacheNoWfi;
pub use cl9097::InvalidateSamplerCacheNoWfiLines;

pub use cl9097::InvalidateTextureHeaderCacheNoWfi;
pub use cl9097::InvalidateTextureHeaderCacheNoWfiLines;

pub use cl9097::InvalidateDaDmaCache;

pub use cl9097::XXXSetReduceDstColor;

pub use cl9097::SetGlobalBaseVertexIndex;

pub use cl9097::SetGlobalBaseInstanceIndex;

pub use cl9097::XXXSetClearControl;

pub use cl9097::SetPsWarpWatermarks;

pub use cl9097::SetPsRegisterWatermarks;

pub use cl9097::StoreZcull;

pub use cl9097::LoadZcull;

pub use cl9097::SetSurfaceClipIdHeight;

pub use cl9097::SetClipIdClearRectHorizontal;

pub use cl9097::SetClipIdClearRectVertical;

pub use cl9097::SetUserClipEnable;

pub use cl9097::SetZpassPixelCount;

pub use cl9097::SetPointSize;

pub use cl9097::SetZcullStats;

pub use cl9097::SetPointSprite;

pub use cl9097::SetShaderExceptions;

pub use cl9097::ClearReportValue;
pub use cl9097::ClearReportValueType;

pub use cl9097::SetAntiAliasEnable;

pub use cl9097::SetZtSelect;

pub use cl9097::SetAntiAliasAlphaControl;
pub use cl9097::SetAntiAliasAlphaControlAlphaToCoverage;
pub use cl9097::SetAntiAliasAlphaControlAlphaToOne;

pub use cl9097::SetRenderEnableA;

pub use cl9097::SetRenderEnableB;

pub use cl9097::SetRenderEnableC;
pub use cl9097::SetRenderEnableCMode;

pub use cl9097::SetTexSamplerPoolA;

pub use cl9097::SetTexSamplerPoolB;

pub use cl9097::SetTexSamplerPoolC;

pub use cl9097::SetSlopeScaleDepthBias;

pub use cl9097::SetAntiAliasedLine;

pub use cl9097::SetTexHeaderPoolA;

pub use cl9097::SetTexHeaderPoolB;

pub use cl9097::SetTexHeaderPoolC;

pub use cl9097::SetActiveZcullRegion;

pub use cl9097::SetTwoSidedStencilTest;

pub use cl9097::SetBackStencilOpFail;
pub use cl9097::SetBackStencilOpFailV;

pub use cl9097::SetBackStencilOpZfail;
pub use cl9097::SetBackStencilOpZfailV;

pub use cl9097::SetBackStencilOpZpass;
pub use cl9097::SetBackStencilOpZpassV;

pub use cl9097::SetBackStencilFunc;
pub use cl9097::SetBackStencilFuncV;

pub use cl9097::SetSrgbWrite;

pub use cl9097::SetDepthBias;

#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum SetZcullRegionFormatType {
    Z4x4 = 0x00000000,
    Zs4x4 = 0x00000001,
    Z4x2 = 0x00000002,
    Z2x4 = 0x00000003,
    Z16x8_4x4 = 0x00000004,
    Z8x8_4x2 = 0x00000005,
    Z8x8_2x4 = 0x00000006,
    Z16x16_4x8 = 0x00000007,
    Z4x8_2x2 = 0x00000008,
    Zs16x8_4x2 = 0x00000009,
    Zs16x8_2x4 = 0x0000000a,
    Zs8x8_2x2 = 0x0000000b,
    Z4x8_1x1 = 0x0000000c,
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetZcullRegionFormat {
    pub type_: SetZcullRegionFormatType,
}

impl Mthd for SetZcullRegionFormat {
    const ADDR: u16 = 0x15c8;
    const CLASS: u16 = 0x9297;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.type_ as u32;
        assert!(field_u32 < (1 << 4));
        val |= field_u32;

        val
    }
}

pub use cl9097::SetRtLayer;
pub use cl9097::SetRtLayerControl;

pub use cl9097::SetAntiAlias;
pub use cl9097::SetAntiAliasSamples;

pub use cl9097::SetEdgeFlag;

pub use cl9097::DrawInlineIndex;

pub use cl9097::SetInlineIndex2X16Align;

pub use cl9097::DrawInlineIndex2X16;

pub use cl9097::SetVertexGlobalBaseOffsetA;

pub use cl9097::SetVertexGlobalBaseOffsetB;

pub use cl9097::SetZcullRegionPixelOffsetA;

pub use cl9097::SetZcullRegionPixelOffsetB;

pub use cl9097::SetPointSpriteSelect;
pub use cl9097::SetPointSpriteSelectOrigin;
pub use cl9097::SetPointSpriteSelectRmode;
pub use cl9097::SetPointSpriteSelectTexture0;
pub use cl9097::SetPointSpriteSelectTexture1;
pub use cl9097::SetPointSpriteSelectTexture2;
pub use cl9097::SetPointSpriteSelectTexture3;
pub use cl9097::SetPointSpriteSelectTexture4;
pub use cl9097::SetPointSpriteSelectTexture5;
pub use cl9097::SetPointSpriteSelectTexture6;
pub use cl9097::SetPointSpriteSelectTexture7;
pub use cl9097::SetPointSpriteSelectTexture8;
pub use cl9097::SetPointSpriteSelectTexture9;

pub use cl9097::SetProgramRegionA;

pub use cl9097::SetProgramRegionB;

pub use cl9097::SetAttributeDefault;
pub use cl9097::SetAttributeDefaultColorFrontDiffuse;
pub use cl9097::SetAttributeDefaultColorFrontSpecular;
pub use cl9097::SetAttributeDefaultDx9Color0;
pub use cl9097::SetAttributeDefaultDx9Color1ToColor15;
pub use cl9097::SetAttributeDefaultFixedFncTexture;
pub use cl9097::SetAttributeDefaultGenericVector;

pub use cl9097::End;

pub use cl9097::Begin;
pub use cl9097::BeginInstanceId;
pub use cl9097::BeginOp;
pub use cl9097::BeginPrimitiveId;
pub use cl9097::BeginSplitMode;

pub use cl9097::SetVertexIdCopy;

pub use cl9097::AddToPrimitiveId;

pub use cl9097::LoadPrimitiveId;

pub use cl9097::SetShaderBasedCull;

pub use cl9097::SetShaderIsaVersion;

pub use cl9097::SetFermiClassVersion;

pub use cl9097::SetVabPage;
pub use cl9097::SetVabPageReadSelect;

pub use cl9097::DrawInlineVertex;

pub use cl9097::SetDaPrimitiveRestart;

pub use cl9097::SetDaPrimitiveRestartIndex;

pub use cl9097::SetDaOutput;

pub use cl9097::SetAntiAliasedPoint;

pub use cl9097::SetPointCenterMode;
pub use cl9097::SetPointCenterModeV;

pub use cl9097::SetCubemapInterFaceFiltering;
pub use cl9097::SetCubemapInterFaceFilteringMode;

pub use cl9097::SetLineSmoothParameters;
pub use cl9097::SetLineSmoothParametersFalloff;

pub use cl9097::SetLineStipple;

pub use cl9097::SetLineSmoothEdgeTable;

pub use cl9097::SetLineStippleParameters;

pub use cl9097::SetProvokingVertex;
pub use cl9097::SetProvokingVertexV;

pub use cl9097::SetTwoSidedLight;

pub use cl9097::SetPolygonStipple;

#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum SetShaderControlDefaultPartial {
    Zero = 0x00000000,
    Infinity = 0x00000001,
}
#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum SetShaderControlFp32NanBehavior {
    Legacy = 0x00000000,
    Fp64Compatible = 0x00000001,
}
#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum SetShaderControlFp32F2INanBehavior {
    PassZero = 0x00000000,
    PassIndefinite = 0x00000001,
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetShaderControl {
    pub default_partial: SetShaderControlDefaultPartial,
    pub zero_times_anything_is_zero: bool,
    pub fp32_nan_behavior: SetShaderControlFp32NanBehavior,
    pub fp32_f2i_nan_behavior: SetShaderControlFp32F2INanBehavior,
}

impl Mthd for SetShaderControl {
    const ADDR: u16 = 0x1690;
    const CLASS: u16 = 0x9297;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.default_partial as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32;

        let field_u32 = self.zero_times_anything_is_zero as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 16;

        let field_u32 = self.fp32_nan_behavior as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 1;

        let field_u32 = self.fp32_f2i_nan_behavior as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 2;

        val
    }
}

pub use cl9097::LaunchVertex;

pub use cl9097::CheckFermiClassVersion;

pub use cl9097::SetSphVersion;

pub use cl9097::CheckSphVersion;

pub use cl9097::SetAlphaToCoverageOverride;
pub use cl9097::SetAlphaToCoverageOverrideQualifyByAntiAliasEnable;
pub use cl9097::SetAlphaToCoverageOverrideQualifyByPsSampleMaskOutput;

pub use cl9097::SetPolygonStipplePattern;

pub use cl9097::SetAamVersion;

pub use cl9097::CheckAamVersion;

pub use cl9097::SetZtLayer;

pub use cl9097::SetVabMemoryAreaA;

pub use cl9097::SetVabMemoryAreaB;

pub use cl9097::SetVabMemoryAreaC;
pub use cl9097::SetVabMemoryAreaCSize;

pub use cl9097::SetIndexBufferA;

pub use cl9097::SetIndexBufferB;

pub use cl9097::SetIndexBufferC;

pub use cl9097::SetIndexBufferD;

pub use cl9097::SetIndexBufferE;
pub use cl9097::SetIndexBufferEIndexSize;

pub use cl9097::SetIndexBufferF;

pub use cl9097::DrawIndexBuffer;

pub use cl9097::DrawIndexBuffer32BeginEndInstanceFirst;
pub use cl9097::DrawIndexBuffer32BeginEndInstanceFirstTopology;

pub use cl9097::DrawIndexBuffer16BeginEndInstanceFirst;
pub use cl9097::DrawIndexBuffer16BeginEndInstanceFirstTopology;

pub use cl9097::DrawIndexBuffer8BeginEndInstanceFirst;
pub use cl9097::DrawIndexBuffer8BeginEndInstanceFirstTopology;

pub use cl9097::DrawIndexBuffer32BeginEndInstanceSubsequent;
pub use cl9097::DrawIndexBuffer32BeginEndInstanceSubsequentTopology;

pub use cl9097::DrawIndexBuffer16BeginEndInstanceSubsequent;
pub use cl9097::DrawIndexBuffer16BeginEndInstanceSubsequentTopology;

pub use cl9097::DrawIndexBuffer8BeginEndInstanceSubsequent;
pub use cl9097::DrawIndexBuffer8BeginEndInstanceSubsequentTopology;

pub use cl9097::SetDepthBiasClamp;

pub use cl9097::SetVertexStreamInstanceA;

pub use cl9097::SetVertexStreamInstanceB;

pub use cl9097::SetAttributePointSize;

pub use cl9097::OglSetCull;

pub use cl9097::OglSetFrontFace;
pub use cl9097::OglSetFrontFaceV;

pub use cl9097::OglSetCullFace;
pub use cl9097::OglSetCullFaceV;

pub use cl9097::SetViewportPixel;
pub use cl9097::SetViewportPixelCenter;

pub use cl9097::SetViewportScaleOffset;

pub use cl9097::InvalidateConstantBufferCache;

pub use cl9097::SetViewportClipControl;
pub use cl9097::SetViewportClipControlGeometryClip;
pub use cl9097::SetViewportClipControlGeometryGuardband;
pub use cl9097::SetViewportClipControlGeometryGuardbandZ;
pub use cl9097::SetViewportClipControlLinePointCullGuardband;
pub use cl9097::SetViewportClipControlPixelMaxZ;
pub use cl9097::SetViewportClipControlPixelMinZ;

pub use cl9097::SetUserClipOp;
pub use cl9097::SetUserClipOpPlane0;
pub use cl9097::SetUserClipOpPlane1;
pub use cl9097::SetUserClipOpPlane2;
pub use cl9097::SetUserClipOpPlane3;
pub use cl9097::SetUserClipOpPlane4;
pub use cl9097::SetUserClipOpPlane5;
pub use cl9097::SetUserClipOpPlane6;
pub use cl9097::SetUserClipOpPlane7;

pub use cl9097::SetRenderEnableOverride;
pub use cl9097::SetRenderEnableOverrideMode;

pub use cl9097::SetPrimitiveTopologyControl;
pub use cl9097::SetPrimitiveTopologyControlOverride;

pub use cl9097::SetWindowClipEnable;

pub use cl9097::SetWindowClipType;
pub use cl9097::SetWindowClipTypeV;

pub use cl9097::InvalidateZcull;
pub use cl9097::InvalidateZcullV;

pub use cl9097::SetZcull;

pub use cl9097::SetZcullBounds;

pub use cl9097::SetPrimitiveTopology;
pub use cl9097::SetPrimitiveTopologyV;

pub use cl9097::ZcullSync;

pub use cl9097::SetClipIdTest;

pub use cl9097::SetSurfaceClipIdWidth;

pub use cl9097::SetClipId;

pub use cl9097::SetDepthBoundsTest;

pub use cl9097::SetBlendFloatOption;

pub use cl9097::SetLogicOp;

pub use cl9097::SetLogicOpFunc;
pub use cl9097::SetLogicOpFuncV;

pub use cl9097::SetZCompression;

pub use cl9097::ClearSurface;

pub use cl9097::ClearClipIdSurface;

pub use cl9097::SetColorCompression;

pub use cl9097::SetCtWrite;

pub use cl9097::PipeNop;

pub use cl9097::SetSpare00;

pub use cl9097::SetSpare01;

pub use cl9097::SetSpare02;

pub use cl9097::SetSpare03;

pub use cl9097::SetReportSemaphoreA;

pub use cl9097::SetReportSemaphoreB;

pub use cl9097::SetReportSemaphoreC;

pub use cl9097::SetReportSemaphoreD;
pub use cl9097::SetReportSemaphoreDAcquire;
pub use cl9097::SetReportSemaphoreDComparison;
pub use cl9097::SetReportSemaphoreDOperation;
pub use cl9097::SetReportSemaphoreDPipelineLocation;
pub use cl9097::SetReportSemaphoreDRelease;
pub use cl9097::SetReportSemaphoreDReport;
pub use cl9097::SetReportSemaphoreDStructureSize;

pub use cl9097::SetVertexStreamAFormat;

pub use cl9097::SetVertexStreamALocationA;

pub use cl9097::SetVertexStreamALocationB;

pub use cl9097::SetVertexStreamAFrequency;

pub use cl9097::SetVertexStreamBFormat;

pub use cl9097::SetVertexStreamBLocationA;

pub use cl9097::SetVertexStreamBLocationB;

pub use cl9097::SetVertexStreamBFrequency;

pub use cl9097::SetBlendPerTargetSeparateForAlpha;

pub use cl9097::SetBlendPerTargetColorOp;
pub use cl9097::SetBlendPerTargetColorOpV;

pub use cl9097::SetBlendPerTargetColorSourceCoeff;
pub use cl9097::SetBlendPerTargetColorSourceCoeffV;

pub use cl9097::SetBlendPerTargetColorDestCoeff;
pub use cl9097::SetBlendPerTargetColorDestCoeffV;

pub use cl9097::SetBlendPerTargetAlphaOp;
pub use cl9097::SetBlendPerTargetAlphaOpV;

pub use cl9097::SetBlendPerTargetAlphaSourceCoeff;
pub use cl9097::SetBlendPerTargetAlphaSourceCoeffV;

pub use cl9097::SetBlendPerTargetAlphaDestCoeff;
pub use cl9097::SetBlendPerTargetAlphaDestCoeffV;

pub use cl9097::SetVertexStreamLimitAA;

pub use cl9097::SetVertexStreamLimitAB;

pub use cl9097::SetVertexStreamLimitBA;

pub use cl9097::SetVertexStreamLimitBB;

pub use cl9097::SetPipelineShader;
pub use cl9097::SetPipelineShaderType;

pub use cl9097::SetPipelineProgram;

pub use cl9097::SetPipelineReservedA;

pub use cl9097::SetPipelineRegisterCount;

pub use cl9097::SetPipelineBinding;

pub use cl9097::SetPipelineReservedB;

pub use cl9097::SetPipelineReservedC;

pub use cl9097::SetPipelineReservedD;

pub use cl9097::SetPipelineReservedE;

pub use cl9097::SetBindingControlTexture;
pub use cl9097::SetBindingControlTextureMaxActiveHeaders;
pub use cl9097::SetBindingControlTextureMaxActiveSamplers;

pub use cl9097::SetBindingControlReservedA;

pub use cl9097::SetBindingControlReservedB;

pub use cl9097::SetFalcon00;

pub use cl9097::SetFalcon01;

pub use cl9097::SetFalcon02;

pub use cl9097::SetFalcon03;

pub use cl9097::SetFalcon04;

pub use cl9097::SetFalcon05;

pub use cl9097::SetFalcon06;

pub use cl9097::SetFalcon07;

pub use cl9097::SetFalcon08;

pub use cl9097::SetFalcon09;

pub use cl9097::SetFalcon10;

pub use cl9097::SetFalcon11;

pub use cl9097::SetFalcon12;

pub use cl9097::SetFalcon13;

pub use cl9097::SetFalcon14;

pub use cl9097::SetFalcon15;

pub use cl9097::SetFalcon16;

pub use cl9097::SetFalcon17;

pub use cl9097::SetFalcon18;

pub use cl9097::SetFalcon19;

pub use cl9097::SetFalcon20;

pub use cl9097::SetFalcon21;

pub use cl9097::SetFalcon22;

pub use cl9097::SetFalcon23;

pub use cl9097::SetFalcon24;

pub use cl9097::SetFalcon25;

pub use cl9097::SetFalcon26;

pub use cl9097::SetFalcon27;

pub use cl9097::SetFalcon28;

pub use cl9097::SetFalcon29;

pub use cl9097::SetFalcon30;

pub use cl9097::SetFalcon31;

pub use cl9097::SetConstantBufferSelectorA;

pub use cl9097::SetConstantBufferSelectorB;

pub use cl9097::SetConstantBufferSelectorC;

pub use cl9097::LoadConstantBufferOffset;

pub use cl9097::LoadConstantBuffer;

pub use cl9097::BindGroupTextureSampler;

pub use cl9097::BindGroupTextureHeader;

pub use cl9097::BindGroupExtraTextureSampler;

pub use cl9097::BindGroupExtraTextureHeader;

pub use cl9097::BindGroupConstantBuffer;

pub use cl9097::ReservedGroupBReservedA;

pub use cl9097::ReservedGroupBReservedB;

pub use cl9097::ReservedGroupBReservedC;

pub use cl9097::ReservedGroupBReservedD;

pub use cl9097::ReservedGroupBReservedE;

pub use cl9097::SetColorClamp;

pub use cl9097::SetSuLdStTargetA;

pub use cl9097::SetSuLdStTargetB;

pub use cl9097::SetSuLdStTargetC;

pub use cl9097::SetSuLdStTargetD;
pub use cl9097::SetSuLdStTargetDLayoutInMemory;

#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum SetSuLdStTargetFormatType {
    Color = 0x00000000,
    Zeta = 0x00000001,
}
#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum SetSuLdStTargetFormatColor {
    Disabled = 0x00000000,
    Rf32Gf32Bf32Af32 = 0x000000c0,
    Rs32Gs32Bs32As32 = 0x000000c1,
    Ru32Gu32Bu32Au32 = 0x000000c2,
    Rf32Gf32Bf32X32 = 0x000000c3,
    Rs32Gs32Bs32X32 = 0x000000c4,
    Ru32Gu32Bu32X32 = 0x000000c5,
    R16G16B16A16 = 0x000000c6,
    Rn16Gn16Bn16An16 = 0x000000c7,
    Rs16Gs16Bs16As16 = 0x000000c8,
    Ru16Gu16Bu16Au16 = 0x000000c9,
    Rf16Gf16Bf16Af16 = 0x000000ca,
    Rf32Gf32 = 0x000000cb,
    Rs32Gs32 = 0x000000cc,
    Ru32Gu32 = 0x000000cd,
    Rf16Gf16Bf16X16 = 0x000000ce,
    A8R8G8B8 = 0x000000cf,
    A8Rl8Gl8Bl8 = 0x000000d0,
    A2B10G10R10 = 0x000000d1,
    Au2Bu10Gu10Ru10 = 0x000000d2,
    A8B8G8R8 = 0x000000d5,
    A8Bl8Gl8Rl8 = 0x000000d6,
    An8Bn8Gn8Rn8 = 0x000000d7,
    As8Bs8Gs8Rs8 = 0x000000d8,
    Au8Bu8Gu8Ru8 = 0x000000d9,
    R16G16 = 0x000000da,
    Rn16Gn16 = 0x000000db,
    Rs16Gs16 = 0x000000dc,
    Ru16Gu16 = 0x000000dd,
    Rf16Gf16 = 0x000000de,
    A2R10G10B10 = 0x000000df,
    Bf10Gf11Rf11 = 0x000000e0,
    Rs32 = 0x000000e3,
    Ru32 = 0x000000e4,
    Rf32 = 0x000000e5,
    X8R8G8B8 = 0x000000e6,
    X8Rl8Gl8Bl8 = 0x000000e7,
    R5G6B5 = 0x000000e8,
    A1R5G5B5 = 0x000000e9,
    G8R8 = 0x000000ea,
    Gn8Rn8 = 0x000000eb,
    Gs8Rs8 = 0x000000ec,
    Gu8Ru8 = 0x000000ed,
    R16 = 0x000000ee,
    Rn16 = 0x000000ef,
    Rs16 = 0x000000f0,
    Ru16 = 0x000000f1,
    Rf16 = 0x000000f2,
    R8 = 0x000000f3,
    Rn8 = 0x000000f4,
    Rs8 = 0x000000f5,
    Ru8 = 0x000000f6,
    A8 = 0x000000f7,
    X1R5G5B5 = 0x000000f8,
    X8B8G8R8 = 0x000000f9,
    X8Bl8Gl8Rl8 = 0x000000fa,
    Z1R5G5B5 = 0x000000fb,
    O1R5G5B5 = 0x000000fc,
    Z8R8G8B8 = 0x000000fd,
    O8R8G8B8 = 0x000000fe,
    R32 = 0x000000ff,
    A16 = 0x00000040,
    Af16 = 0x00000041,
    Af32 = 0x00000042,
    A8R8 = 0x00000043,
    R16A16 = 0x00000044,
    Rf16Af16 = 0x00000045,
    Rf32Af32 = 0x00000046,
    B8G8R8A8 = 0x00000047,
}
#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum SetSuLdStTargetFormatZeta {
    Z16 = 0x00000013,
    Z24S8 = 0x00000014,
    X8Z24 = 0x00000015,
    S8Z24 = 0x00000016,
    V8Z24 = 0x00000018,
    Zf32 = 0x0000000a,
    Zf32X24S8 = 0x00000019,
    X8Z24X16V8S8 = 0x0000001d,
    Zf32X16V8X8 = 0x0000001e,
    Zf32X16V8S8 = 0x0000001f,
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetSuLdStTargetFormat {
    pub type_: SetSuLdStTargetFormatType,
    pub color: SetSuLdStTargetFormatColor,
    pub zeta: SetSuLdStTargetFormatZeta,
}

impl ArrayMthd for SetSuLdStTargetFormat {
    const CLASS: u16 = 0x9297;

    fn addr(i: usize) -> u16 {
        (0x2710 + i * 32).try_into().unwrap()
    }

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.type_ as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32;

        let field_u32 = self.color as u32;
        assert!(field_u32 < (1 << 8));
        val |= field_u32 << 4;

        let field_u32 = self.zeta as u32;
        assert!(field_u32 < (1 << 5));
        val |= field_u32 << 12;

        val
    }
}

pub use cl9097::SetSuLdStTargetBlockSize;
pub use cl9097::SetSuLdStTargetBlockSizeHeight;
pub use cl9097::SetSuLdStTargetBlockSizeWidth;

pub use cl9097::SetShaderPerformanceCounterValue;

pub use cl9097::SetShaderPerformanceCounterEvent;

pub use cl9097::SetShaderPerformanceCounterControlA;

pub use cl9097::SetShaderPerformanceCounterControlB;

pub use cl9097::SetShaderPerformanceCounterTrapControl;

pub use cl9097::SetMmeShadowScratch;

pub use cl9097::CallMmeMacro;

pub use cl9097::CallMmeData;
