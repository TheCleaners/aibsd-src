use crate::ArrayMthd;
use crate::Mthd;

use crate::classes::cl9297::mthd as cl9297;

// parsed class NVA097

pub use cl9297::SetObject;

pub use cl9297::NoOperation;

pub use cl9297::SetNotifyA;

pub use cl9297::SetNotifyB;

pub use cl9297::Notify;
pub use cl9297::NotifyType;

pub use cl9297::WaitForIdle;

pub use cl9297::LoadMmeInstructionRamPointer;

pub use cl9297::LoadMmeInstructionRam;

pub use cl9297::LoadMmeStartAddressRamPointer;

pub use cl9297::LoadMmeStartAddressRam;

pub use cl9297::SetMmeShadowRamControl;
pub use cl9297::SetMmeShadowRamControlMode;

pub use cl9297::PeerSemaphoreReleaseOffsetUpper;

pub use cl9297::PeerSemaphoreReleaseOffset;

pub use cl9297::SetGlobalRenderEnableA;

pub use cl9297::SetGlobalRenderEnableB;

pub use cl9297::SetGlobalRenderEnableC;
pub use cl9297::SetGlobalRenderEnableCMode;

pub use cl9297::SendGoIdle;

pub use cl9297::PmTrigger;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct PmTriggerWfi {
    pub v: u32,
}

impl Mthd for PmTriggerWfi {
    const ADDR: u16 = 0x0144;
    const CLASS: u16 = 0xa097;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.v;

        val |= field_u32;

        val
    }
}

pub use cl9297::SetInstrumentationMethodHeader;

pub use cl9297::SetInstrumentationMethodData;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct LineLengthIn {
    pub value: u32,
}

impl Mthd for LineLengthIn {
    const ADDR: u16 = 0x0180;
    const CLASS: u16 = 0xa097;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.value;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct LineCount {
    pub value: u32,
}

impl Mthd for LineCount {
    const ADDR: u16 = 0x0184;
    const CLASS: u16 = 0xa097;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.value;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct OffsetOutUpper {
    pub value: u32,
}

impl Mthd for OffsetOutUpper {
    const ADDR: u16 = 0x0188;
    const CLASS: u16 = 0xa097;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.value;
        assert!(field_u32 < (1 << 8));
        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct OffsetOut {
    pub value: u32,
}

impl Mthd for OffsetOut {
    const ADDR: u16 = 0x018c;
    const CLASS: u16 = 0xa097;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.value;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct PitchOut {
    pub value: u32,
}

impl Mthd for PitchOut {
    const ADDR: u16 = 0x0190;
    const CLASS: u16 = 0xa097;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.value;

        val |= field_u32;

        val
    }
}

#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum SetDstBlockSizeWidth {
    OneGob = 0x00000000,
}
#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum SetDstBlockSizeHeight {
    OneGob = 0x00000000,
    TwoGobs = 0x00000001,
    FourGobs = 0x00000002,
    EightGobs = 0x00000003,
    SixteenGobs = 0x00000004,
    ThirtytwoGobs = 0x00000005,
}
#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum SetDstBlockSizeDepth {
    OneGob = 0x00000000,
    TwoGobs = 0x00000001,
    FourGobs = 0x00000002,
    EightGobs = 0x00000003,
    SixteenGobs = 0x00000004,
    ThirtytwoGobs = 0x00000005,
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetDstBlockSize {
    pub width: SetDstBlockSizeWidth,
    pub height: SetDstBlockSizeHeight,
    pub depth: SetDstBlockSizeDepth,
}

impl Mthd for SetDstBlockSize {
    const ADDR: u16 = 0x0194;
    const CLASS: u16 = 0xa097;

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
pub struct SetDstWidth {
    pub v: u32,
}

impl Mthd for SetDstWidth {
    const ADDR: u16 = 0x0198;
    const CLASS: u16 = 0xa097;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.v;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetDstHeight {
    pub v: u32,
}

impl Mthd for SetDstHeight {
    const ADDR: u16 = 0x019c;
    const CLASS: u16 = 0xa097;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.v;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetDstDepth {
    pub v: u32,
}

impl Mthd for SetDstDepth {
    const ADDR: u16 = 0x01a0;
    const CLASS: u16 = 0xa097;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.v;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetDstLayer {
    pub v: u32,
}

impl Mthd for SetDstLayer {
    const ADDR: u16 = 0x01a4;
    const CLASS: u16 = 0xa097;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.v;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetDstOriginBytesX {
    pub v: u32,
}

impl Mthd for SetDstOriginBytesX {
    const ADDR: u16 = 0x01a8;
    const CLASS: u16 = 0xa097;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.v;
        assert!(field_u32 < (1 << 20));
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
    const CLASS: u16 = 0xa097;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.v;
        assert!(field_u32 < (1 << 16));
        val |= field_u32;

        val
    }
}

#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum LaunchDmaDstMemoryLayout {
    Blocklinear = 0x00000000,
    Pitch = 0x00000001,
}
#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum LaunchDmaCompletionType {
    FlushDisable = 0x00000000,
    FlushOnly = 0x00000001,
    ReleaseSemaphore = 0x00000002,
}
#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum LaunchDmaInterruptType {
    None = 0x00000000,
    Interrupt = 0x00000001,
}
#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum LaunchDmaSemaphoreStructSize {
    FourWords = 0x00000000,
    OneWord = 0x00000001,
}
#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum LaunchDmaReductionOp {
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
pub enum LaunchDmaReductionFormat {
    Unsigned32 = 0x00000000,
    Signed32 = 0x00000001,
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct LaunchDma {
    pub dst_memory_layout: LaunchDmaDstMemoryLayout,
    pub completion_type: LaunchDmaCompletionType,
    pub interrupt_type: LaunchDmaInterruptType,
    pub semaphore_struct_size: LaunchDmaSemaphoreStructSize,
    pub reduction_enable: bool,
    pub reduction_op: LaunchDmaReductionOp,
    pub reduction_format: LaunchDmaReductionFormat,
    pub sysmembar_disable: bool,
}

impl Mthd for LaunchDma {
    const ADDR: u16 = 0x01b0;
    const CLASS: u16 = 0xa097;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.dst_memory_layout as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32;

        let field_u32 = self.completion_type as u32;
        assert!(field_u32 < (1 << 2));
        val |= field_u32 << 4;

        let field_u32 = self.interrupt_type as u32;
        assert!(field_u32 < (1 << 2));
        val |= field_u32 << 8;

        let field_u32 = self.semaphore_struct_size as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 12;

        let field_u32 = self.reduction_enable as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 1;

        let field_u32 = self.reduction_op as u32;
        assert!(field_u32 < (1 << 3));
        val |= field_u32 << 13;

        let field_u32 = self.reduction_format as u32;
        assert!(field_u32 < (1 << 2));
        val |= field_u32 << 2;

        let field_u32 = self.sysmembar_disable as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 6;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct LoadInlineData {
    pub v: u32,
}

impl Mthd for LoadInlineData {
    const ADDR: u16 = 0x01b4;
    const CLASS: u16 = 0xa097;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.v;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetI2MSemaphoreA {
    pub offset_upper: u32,
}

impl Mthd for SetI2MSemaphoreA {
    const ADDR: u16 = 0x01dc;
    const CLASS: u16 = 0xa097;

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
pub struct SetI2MSemaphoreB {
    pub offset_lower: u32,
}

impl Mthd for SetI2MSemaphoreB {
    const ADDR: u16 = 0x01e0;
    const CLASS: u16 = 0xa097;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset_lower;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetI2MSemaphoreC {
    pub payload: u32,
}

impl Mthd for SetI2MSemaphoreC {
    const ADDR: u16 = 0x01e4;
    const CLASS: u16 = 0xa097;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.payload;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetI2MSpareNoop00 {
    pub v: u32,
}

impl Mthd for SetI2MSpareNoop00 {
    const ADDR: u16 = 0x01f0;
    const CLASS: u16 = 0xa097;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.v;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetI2MSpareNoop01 {
    pub v: u32,
}

impl Mthd for SetI2MSpareNoop01 {
    const ADDR: u16 = 0x01f4;
    const CLASS: u16 = 0xa097;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.v;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetI2MSpareNoop02 {
    pub v: u32,
}

impl Mthd for SetI2MSpareNoop02 {
    const ADDR: u16 = 0x01f8;
    const CLASS: u16 = 0xa097;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.v;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetI2MSpareNoop03 {
    pub v: u32,
}

impl Mthd for SetI2MSpareNoop03 {
    const ADDR: u16 = 0x01fc;
    const CLASS: u16 = 0xa097;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.v;

        val |= field_u32;

        val
    }
}

pub use cl9297::RunDsNow;

pub use cl9297::SetOpportunisticEarlyZHysteresis;
pub use cl9297::SetOpportunisticEarlyZHysteresisAccumulatedPrimAreaThreshold;

pub use cl9297::SetRasterPipeSyncControl;

pub use cl9297::SetAliasedLineWidthEnable;

pub use cl9297::SetApiMandatedEarlyZ;

pub use cl9297::SetGsDmFifo;

pub use cl9297::SetL2CacheControlForRopPrefetchReadRequests;
pub use cl9297::SetL2CacheControlForRopPrefetchReadRequestsPolicy;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct InvalidateShaderCaches {
    pub instruction: bool,
    pub data: bool,
    pub constant: bool,
    pub locks: bool,
    pub flush_data: bool,
}

impl Mthd for InvalidateShaderCaches {
    const ADDR: u16 = 0x021c;
    const CLASS: u16 = 0xa097;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.instruction as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32;

        let field_u32 = self.data as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 4;

        let field_u32 = self.constant as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 12;

        let field_u32 = self.locks as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 1;

        let field_u32 = self.flush_data as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 2;

        val
    }
}

pub use cl9297::SetVabVertex3F;

pub use cl9297::SetVabVertex4F;

pub use cl9297::SetVabNormal3F;

pub use cl9297::SetVabColor3F;

pub use cl9297::SetVabColor4F;

pub use cl9297::SetVabColor4Ub;

pub use cl9297::SetVabTexCoord1F;

pub use cl9297::SetVabTexCoord2F;

pub use cl9297::SetVabTexCoord3F;

pub use cl9297::SetVabTexCoord4F;

pub use cl9297::SetTaskCircularBufferThrottle;

pub use cl9297::SetPrimCircularBufferThrottle;

pub use cl9297::FlushAndInvalidateRopMiniCache;

pub use cl9297::SetSurfaceClipIdBlockSize;
pub use cl9297::SetSurfaceClipIdBlockSizeDepth;
pub use cl9297::SetSurfaceClipIdBlockSizeHeight;
pub use cl9297::SetSurfaceClipIdBlockSizeWidth;

pub use cl9297::SetAlphaCircularBufferSize;

pub use cl9297::SetZcullRopBypass;

pub use cl9297::SetZcullSubregion;

pub use cl9297::SetRasterBoundingBox;
pub use cl9297::SetRasterBoundingBoxMode;

pub use cl9297::PeerSemaphoreRelease;

pub use cl9297::SetZcullSubregionAllocation;
pub use cl9297::SetZcullSubregionAllocationFormat;

pub use cl9297::AssignZcullSubregions;
pub use cl9297::AssignZcullSubregionsAlgorithm;

pub use cl9297::SetPsOutputSampleMaskUsage;
pub use cl9297::SetPsOutputSampleMaskUsageQualifyByAntiAliasEnable;

pub use cl9297::DrawZeroIndex;

pub use cl9297::SetL1Configuration;
pub use cl9297::SetL1ConfigurationDirectlyAddressableMemory;

pub use cl9297::SetRenderEnableControl;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetSpaVersion {
    pub minor: u32,
    pub major: u32,
}

impl Mthd for SetSpaVersion {
    const ADDR: u16 = 0x0310;
    const CLASS: u16 = 0xa097;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.minor;
        assert!(field_u32 < (1 << 8));
        val |= field_u32;

        let field_u32 = self.major;
        assert!(field_u32 < (1 << 8));
        val |= field_u32 << 8;

        val
    }
}

pub use cl9297::SetIeeeCleanUpdate;

pub use cl9297::SetSnapGridLine;
pub use cl9297::SetSnapGridLineLocationsPerPixel;
pub use cl9297::SetSnapGridLineRoundingMode;

pub use cl9297::SetSnapGridNonLine;
pub use cl9297::SetSnapGridNonLineLocationsPerPixel;
pub use cl9297::SetSnapGridNonLineRoundingMode;

pub use cl9297::SetTessellationParameters;
pub use cl9297::SetTessellationParametersDomainType;
pub use cl9297::SetTessellationParametersOutputPrimitives;
pub use cl9297::SetTessellationParametersSpacing;

pub use cl9297::SetTessellationLodU0OrDensity;

pub use cl9297::SetTessellationLodV0OrDetail;

pub use cl9297::SetTessellationLodU1OrW0;

pub use cl9297::SetTessellationLodV1;

pub use cl9297::SetTgLodInteriorU;

pub use cl9297::SetTgLodInteriorV;

pub use cl9297::ReservedTg07;

pub use cl9297::ReservedTg08;

pub use cl9297::ReservedTg09;

pub use cl9297::ReservedTg10;

pub use cl9297::ReservedTg11;

pub use cl9297::ReservedTg12;

pub use cl9297::ReservedTg13;

pub use cl9297::ReservedTg14;

pub use cl9297::ReservedTg15;

pub use cl9297::SetSubtilingPerfKnobA;

pub use cl9297::SetSubtilingPerfKnobB;

pub use cl9297::SetSubtilingPerfKnobC;

pub use cl9297::SetZcullSubregionToReport;

pub use cl9297::SetZcullSubregionReportType;
pub use cl9297::SetZcullSubregionReportTypeType;

pub use cl9297::SetBalancedPrimitiveWorkload;

pub use cl9297::SetMaxPatchesPerBatch;

pub use cl9297::SetRasterEnable;

pub use cl9297::SetStreamOutBufferEnable;

pub use cl9297::SetStreamOutBufferAddressA;

pub use cl9297::SetStreamOutBufferAddressB;

pub use cl9297::SetStreamOutBufferSize;

pub use cl9297::SetStreamOutBufferLoadWritePointer;

pub use cl9297::SetVabDataTypeless;

pub use cl9297::SetStreamOutControlStream;

pub use cl9297::SetStreamOutControlComponentCount;

pub use cl9297::SetStreamOutControlStride;

pub use cl9297::SetRasterInput;

pub use cl9297::SetStreamOutput;

pub use cl9297::SetDaPrimitiveRestartTopologyChange;

pub use cl9297::SetAlphaFraction;

pub use cl9297::SetHybridAntiAliasControl;
pub use cl9297::SetHybridAntiAliasControlCentroid;

pub use cl9297::SetMaxTiWarpsPerBatch;

pub use cl9297::SetShaderLocalMemoryWindow;

pub use cl9297::SetShaderLocalMemoryA;

pub use cl9297::SetShaderLocalMemoryB;

pub use cl9297::SetShaderLocalMemoryC;

pub use cl9297::SetShaderLocalMemoryD;

pub use cl9297::SetShaderLocalMemoryE;

pub use cl9297::SetColorZeroBandwidthClear;

pub use cl9297::SetZZeroBandwidthClear;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetIsbeSaveRestoreProgram {
    pub offset: u32,
}

impl Mthd for SetIsbeSaveRestoreProgram {
    const ADDR: u16 = 0x07ac;
    const CLASS: u16 = 0xa097;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;

        val |= field_u32;

        val
    }
}

pub use cl9297::SetVabVertex2F;

pub use cl9297::SetZcullRegionSizeA;

pub use cl9297::SetZcullRegionSizeB;

pub use cl9297::SetZcullRegionSizeC;

pub use cl9297::SetZcullRegionPixelOffsetC;

pub use cl9297::SetCullBeforeFetch;

pub use cl9297::SetZcullRegionLocation;

pub use cl9297::SetZcullRegionAliquots;

pub use cl9297::SetZcullStorageA;

pub use cl9297::SetZcullStorageB;

pub use cl9297::SetZcullStorageC;

pub use cl9297::SetZcullStorageD;

pub use cl9297::SetZtReadOnly;

#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum SetTextureInstructionOperandOrdering {
    FermiOrder = 0x00000000,
    KeplerOrder = 0x00000001,
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetTextureInstructionOperand {
    pub ordering: SetTextureInstructionOperandOrdering,
}

impl Mthd for SetTextureInstructionOperand {
    const ADDR: u16 = 0x07fc;
    const CLASS: u16 = 0xa097;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.ordering as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32;

        val
    }
}

pub use cl9297::SetColorTargetA;

pub use cl9297::SetColorTargetB;

pub use cl9297::SetColorTargetWidth;

pub use cl9297::SetColorTargetHeight;

pub use cl9297::SetColorTargetFormat;
pub use cl9297::SetColorTargetFormatV;

pub use cl9297::SetColorTargetMemory;
pub use cl9297::SetColorTargetMemoryBlockDepth;
pub use cl9297::SetColorTargetMemoryBlockHeight;
pub use cl9297::SetColorTargetMemoryBlockWidth;
pub use cl9297::SetColorTargetMemoryLayout;
pub use cl9297::SetColorTargetMemoryThirdDimensionControl;

pub use cl9297::SetColorTargetThirdDimension;

pub use cl9297::SetColorTargetArrayPitch;

pub use cl9297::SetColorTargetLayer;

pub use cl9297::SetColorTargetMark;

pub use cl9297::SetViewportScaleX;

pub use cl9297::SetViewportScaleY;

pub use cl9297::SetViewportScaleZ;

pub use cl9297::SetViewportOffsetX;

pub use cl9297::SetViewportOffsetY;

pub use cl9297::SetViewportOffsetZ;

pub use cl9297::SetViewportClipHorizontal;

pub use cl9297::SetViewportClipVertical;

pub use cl9297::SetViewportClipMinZ;

pub use cl9297::SetViewportClipMaxZ;

pub use cl9297::SetWindowClipHorizontal;

pub use cl9297::SetWindowClipVertical;

pub use cl9297::SetClipIdExtentX;

pub use cl9297::SetClipIdExtentY;

pub use cl9297::SetMaxStreamOutputGsInstancesPerTask;

pub use cl9297::SetApiVisibleCallLimit;
pub use cl9297::SetApiVisibleCallLimitV;

pub use cl9297::SetStatisticsCounter;

pub use cl9297::SetClearRectHorizontal;

pub use cl9297::SetClearRectVertical;

pub use cl9297::SetVertexArrayStart;

pub use cl9297::DrawVertexArray;

pub use cl9297::SetViewportZClip;
pub use cl9297::SetViewportZClipRange;

pub use cl9297::SetColorClearValue;

pub use cl9297::SetZClearValue;

pub use cl9297::SetShaderCacheControl;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct ForceTransitionToBeta {
    pub v: u32,
}

impl Mthd for ForceTransitionToBeta {
    const ADDR: u16 = 0x0d98;
    const CLASS: u16 = 0xa097;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.v;
        assert!(field_u32 < (1 << 1));
        val |= field_u32;

        val
    }
}

pub use cl9297::SetReduceColorThresholdsEnable;

pub use cl9297::SetStencilClearValue;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct InvalidateShaderCachesNoWfi {
    pub instruction: bool,
    pub global_data: bool,
    pub constant: bool,
}

impl Mthd for InvalidateShaderCachesNoWfi {
    const ADDR: u16 = 0x0da4;
    const CLASS: u16 = 0xa097;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.instruction as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32;

        let field_u32 = self.global_data as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 4;

        let field_u32 = self.constant as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 12;

        val
    }
}

pub use cl9297::SetFrontPolygonMode;
pub use cl9297::SetFrontPolygonModeV;

pub use cl9297::SetBackPolygonMode;
pub use cl9297::SetBackPolygonModeV;

pub use cl9297::SetPolySmooth;

pub use cl9297::SetZtMark;

pub use cl9297::SetZcullDirFormat;
pub use cl9297::SetZcullDirFormatZdir;
pub use cl9297::SetZcullDirFormatZformat;

pub use cl9297::SetPolyOffsetPoint;

pub use cl9297::SetPolyOffsetLine;

pub use cl9297::SetPolyOffsetFill;

pub use cl9297::SetPatch;

pub use cl9297::SetZcullCriterion;
pub use cl9297::SetZcullCriterionSfunc;

pub use cl9297::SetSmTimeoutInterval;

pub use cl9297::SetDaPrimitiveRestartVertexArray;

pub use cl9297::SetDrawInlineVertexVabUpdate;

pub use cl9297::SetWindowOffsetX;

pub use cl9297::SetWindowOffsetY;

pub use cl9297::SetScissorEnable;

pub use cl9297::SetScissorHorizontal;

pub use cl9297::SetScissorVertical;

pub use cl9297::SetVabNormal3S;

pub use cl9297::SetBackStencilFuncRef;

pub use cl9297::SetBackStencilMask;

pub use cl9297::SetBackStencilFuncMask;

pub use cl9297::SetVertexStreamSubstituteA;

pub use cl9297::SetVertexStreamSubstituteB;

pub use cl9297::SetLineModePolygonClip;
pub use cl9297::SetLineModePolygonClipGeneratedEdge;

pub use cl9297::SetSingleCtWriteControl;

pub use cl9297::SetVtgWarpWatermarks;

pub use cl9297::SetDepthBoundsMin;

pub use cl9297::SetDepthBoundsMax;

pub use cl9297::SetCtMrtEnable;

pub use cl9297::SetNonmultisampledZ;
pub use cl9297::SetNonmultisampledZV;

pub use cl9297::SetSampleMaskX0Y0;

pub use cl9297::SetSampleMaskX1Y0;

pub use cl9297::SetSampleMaskX0Y1;

pub use cl9297::SetSampleMaskX1Y1;

pub use cl9297::SetSurfaceClipIdMemoryA;

pub use cl9297::SetSurfaceClipIdMemoryB;

pub use cl9297::SetBlendOptControl;

pub use cl9297::SetZtA;

pub use cl9297::SetZtB;

pub use cl9297::SetZtFormat;
pub use cl9297::SetZtFormatV;

pub use cl9297::SetZtBlockSize;
pub use cl9297::SetZtBlockSizeDepth;
pub use cl9297::SetZtBlockSizeHeight;
pub use cl9297::SetZtBlockSizeWidth;

pub use cl9297::SetZtArrayPitch;

pub use cl9297::SetSurfaceClipHorizontal;

pub use cl9297::SetSurfaceClipVertical;

pub use cl9297::SetL2CacheControlForVafRequests;
pub use cl9297::SetL2CacheControlForVafRequestsPolicy;

pub use cl9297::SetTessellationCutHeight;

pub use cl9297::SetMaxGsInstancesPerTask;

pub use cl9297::SetMaxGsOutputVerticesPerTask;

pub use cl9297::SetGsOutputCbStorageMultiplier;

pub use cl9297::SetBetaCbStorageConstraint;

pub use cl9297::SetTiOutputCbStorageMultiplier;

pub use cl9297::SetAlphaCbStorageConstraint;

pub use cl9297::SetSpareNoop00;

pub use cl9297::SetSpareNoop01;

pub use cl9297::SetSpareNoop02;

pub use cl9297::SetSpareNoop03;

pub use cl9297::SetSpareNoop04;

pub use cl9297::SetSpareNoop05;

pub use cl9297::SetSpareNoop06;

pub use cl9297::SetSpareNoop07;

pub use cl9297::SetSpareNoop08;

pub use cl9297::SetSpareNoop09;

pub use cl9297::SetSpareNoop10;

pub use cl9297::SetSpareNoop11;

pub use cl9297::SetSpareNoop12;

pub use cl9297::SetSpareNoop13;

pub use cl9297::SetSpareNoop14;

pub use cl9297::SetSpareNoop15;

pub use cl9297::SetReduceColorThresholdsUnorm8;

pub use cl9297::SetReduceColorThresholdsUnorm10;

pub use cl9297::SetReduceColorThresholdsUnorm16;

pub use cl9297::SetReduceColorThresholdsFp11;

pub use cl9297::SetReduceColorThresholdsFp16;

pub use cl9297::SetReduceColorThresholdsSrgb8;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct UnbindAll {
    pub constant_buffers: bool,
}

impl Mthd for UnbindAll {
    const ADDR: u16 = 0x10f4;
    const CLASS: u16 = 0xa097;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.constant_buffers as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 8;

        val
    }
}

pub use cl9297::SetClearSurfaceControl;

pub use cl9297::SetL2CacheControlForRopNoninterlockedReadRequests;
pub use cl9297::SetL2CacheControlForRopNoninterlockedReadRequestsPolicy;

pub use cl9297::NoOperationDataHi;

pub use cl9297::SetDepthBiasControl;

pub use cl9297::PmTriggerEnd;

pub use cl9297::SetVertexIdBase;

pub use cl9297::SetDaOutputAttributeSkipMaskA;

pub use cl9297::SetDaOutputAttributeSkipMaskB;

pub use cl9297::SetBlendPerFormatEnable;

pub use cl9297::FlushPendingWrites;

pub use cl9297::SetVabDataControl;
pub use cl9297::SetVabDataControlFormat;

pub use cl9297::SetVabData;

pub use cl9297::SetVertexAttributeA;
pub use cl9297::SetVertexAttributeAComponentBitWidths;
pub use cl9297::SetVertexAttributeANumericalType;
pub use cl9297::SetVertexAttributeASource;

pub use cl9297::SetVertexAttributeB;
pub use cl9297::SetVertexAttributeBComponentBitWidths;
pub use cl9297::SetVertexAttributeBNumericalType;
pub use cl9297::SetVertexAttributeBSource;

pub use cl9297::DrawVertexArrayBeginEndInstanceFirst;
pub use cl9297::DrawVertexArrayBeginEndInstanceFirstTopology;

pub use cl9297::DrawVertexArrayBeginEndInstanceSubsequent;
pub use cl9297::DrawVertexArrayBeginEndInstanceSubsequentTopology;

pub use cl9297::SetCtSelect;

pub use cl9297::SetCompressionThreshold;
pub use cl9297::SetCompressionThresholdSamples;

pub use cl9297::SetZtSizeA;

pub use cl9297::SetZtSizeB;

pub use cl9297::SetZtSizeC;
pub use cl9297::SetZtSizeCControl;

pub use cl9297::SetSamplerBinding;
pub use cl9297::SetSamplerBindingV;

pub use cl9297::DrawAuto;

pub use cl9297::SetCircularBufferSize;

pub use cl9297::SetVtgRegisterWatermarks;

pub use cl9297::InvalidateTextureDataCacheNoWfi;
pub use cl9297::InvalidateTextureDataCacheNoWfiLines;

pub use cl9297::SetL2CacheControlForRopInterlockedReadRequests;
pub use cl9297::SetL2CacheControlForRopInterlockedReadRequestsPolicy;

pub use cl9297::SetDaPrimitiveRestartIndexTopologyChange;

pub use cl9297::SetShaderScheduling;
pub use cl9297::SetShaderSchedulingMode;

pub use cl9297::ClearZcullRegion;

pub use cl9297::SetDepthTest;

pub use cl9297::SetFillMode;
pub use cl9297::SetFillModeV;

pub use cl9297::SetShadeMode;
pub use cl9297::SetShadeModeV;

pub use cl9297::SetL2CacheControlForRopNoninterlockedWriteRequests;
pub use cl9297::SetL2CacheControlForRopNoninterlockedWriteRequestsPolicy;

pub use cl9297::SetL2CacheControlForRopInterlockedWriteRequests;
pub use cl9297::SetL2CacheControlForRopInterlockedWriteRequestsPolicy;

pub use cl9297::SetAlphaToCoverageDitherControl;
pub use cl9297::SetAlphaToCoverageDitherControlDitherFootprint;

pub use cl9297::SetBlendStatePerTarget;

pub use cl9297::SetDepthWrite;

pub use cl9297::SetAlphaTest;

pub use cl9297::SetInlineIndex4X8Align;

pub use cl9297::DrawInlineIndex4X8;

pub use cl9297::D3DSetCullMode;
pub use cl9297::D3DSetCullModeV;

pub use cl9297::SetDepthFunc;
pub use cl9297::SetDepthFuncV;

pub use cl9297::SetAlphaRef;

pub use cl9297::SetAlphaFunc;
pub use cl9297::SetAlphaFuncV;

pub use cl9297::SetDrawAutoStride;

pub use cl9297::SetBlendConstRed;

pub use cl9297::SetBlendConstGreen;

pub use cl9297::SetBlendConstBlue;

pub use cl9297::SetBlendConstAlpha;

pub use cl9297::InvalidateSamplerCache;
pub use cl9297::InvalidateSamplerCacheLines;

pub use cl9297::InvalidateTextureHeaderCache;
pub use cl9297::InvalidateTextureHeaderCacheLines;

#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum InvalidateTextureDataCacheLines {
    All = 0x00000000,
    One = 0x00000001,
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct InvalidateTextureDataCache {
    pub lines: InvalidateTextureDataCacheLines,
    pub tag: u32,
}

impl Mthd for InvalidateTextureDataCache {
    const ADDR: u16 = 0x1338;
    const CLASS: u16 = 0xa097;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.lines as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32;

        let field_u32 = self.tag;
        assert!(field_u32 < (1 << 22));
        val |= field_u32 << 4;

        val
    }
}

pub use cl9297::SetBlendSeparateForAlpha;

pub use cl9297::SetBlendColorOp;
pub use cl9297::SetBlendColorOpV;

pub use cl9297::SetBlendColorSourceCoeff;
pub use cl9297::SetBlendColorSourceCoeffV;

pub use cl9297::SetBlendColorDestCoeff;
pub use cl9297::SetBlendColorDestCoeffV;

pub use cl9297::SetBlendAlphaOp;
pub use cl9297::SetBlendAlphaOpV;

pub use cl9297::SetBlendAlphaSourceCoeff;
pub use cl9297::SetBlendAlphaSourceCoeffV;

pub use cl9297::SetGlobalColorKey;

pub use cl9297::SetBlendAlphaDestCoeff;
pub use cl9297::SetBlendAlphaDestCoeffV;

pub use cl9297::SetSingleRopControl;

pub use cl9297::SetBlend;

pub use cl9297::SetStencilTest;

pub use cl9297::SetStencilOpFail;
pub use cl9297::SetStencilOpFailV;

pub use cl9297::SetStencilOpZfail;
pub use cl9297::SetStencilOpZfailV;

pub use cl9297::SetStencilOpZpass;
pub use cl9297::SetStencilOpZpassV;

pub use cl9297::SetStencilFunc;
pub use cl9297::SetStencilFuncV;

pub use cl9297::SetStencilFuncRef;

pub use cl9297::SetStencilFuncMask;

pub use cl9297::SetStencilMask;

pub use cl9297::SetDrawAutoStart;

pub use cl9297::SetPsSaturate;

pub use cl9297::SetWindowOrigin;
pub use cl9297::SetWindowOriginMode;

pub use cl9297::SetLineWidthFloat;

pub use cl9297::SetAliasedLineWidthFloat;

pub use cl9297::SetLineMultisampleOverride;

pub use cl9297::SetAlphaHysteresis;

pub use cl9297::InvalidateSamplerCacheNoWfi;
pub use cl9297::InvalidateSamplerCacheNoWfiLines;

pub use cl9297::InvalidateTextureHeaderCacheNoWfi;
pub use cl9297::InvalidateTextureHeaderCacheNoWfiLines;

pub use cl9297::InvalidateDaDmaCache;

pub use cl9297::SetGlobalBaseVertexIndex;

pub use cl9297::SetGlobalBaseInstanceIndex;

pub use cl9297::SetPsWarpWatermarks;

pub use cl9297::SetPsRegisterWatermarks;

pub use cl9297::StoreZcull;

pub use cl9297::LoadZcull;

pub use cl9297::SetSurfaceClipIdHeight;

pub use cl9297::SetClipIdClearRectHorizontal;

pub use cl9297::SetClipIdClearRectVertical;

pub use cl9297::SetUserClipEnable;

pub use cl9297::SetZpassPixelCount;

pub use cl9297::SetPointSize;

pub use cl9297::SetZcullStats;

pub use cl9297::SetPointSprite;

pub use cl9297::SetShaderExceptions;

pub use cl9297::ClearReportValue;
pub use cl9297::ClearReportValueType;

pub use cl9297::SetAntiAliasEnable;

pub use cl9297::SetZtSelect;

pub use cl9297::SetAntiAliasAlphaControl;
pub use cl9297::SetAntiAliasAlphaControlAlphaToCoverage;
pub use cl9297::SetAntiAliasAlphaControlAlphaToOne;

pub use cl9297::SetRenderEnableA;

pub use cl9297::SetRenderEnableB;

pub use cl9297::SetRenderEnableC;
pub use cl9297::SetRenderEnableCMode;

pub use cl9297::SetTexSamplerPoolA;

pub use cl9297::SetTexSamplerPoolB;

pub use cl9297::SetTexSamplerPoolC;

pub use cl9297::SetSlopeScaleDepthBias;

pub use cl9297::SetAntiAliasedLine;

pub use cl9297::SetTexHeaderPoolA;

pub use cl9297::SetTexHeaderPoolB;

pub use cl9297::SetTexHeaderPoolC;

pub use cl9297::SetActiveZcullRegion;

pub use cl9297::SetTwoSidedStencilTest;

pub use cl9297::SetBackStencilOpFail;
pub use cl9297::SetBackStencilOpFailV;

pub use cl9297::SetBackStencilOpZfail;
pub use cl9297::SetBackStencilOpZfailV;

pub use cl9297::SetBackStencilOpZpass;
pub use cl9297::SetBackStencilOpZpassV;

pub use cl9297::SetBackStencilFunc;
pub use cl9297::SetBackStencilFuncV;

pub use cl9297::SetSrgbWrite;

pub use cl9297::SetDepthBias;

pub use cl9297::SetZcullRegionFormat;
pub use cl9297::SetZcullRegionFormatType;

pub use cl9297::SetRtLayer;
pub use cl9297::SetRtLayerControl;

pub use cl9297::SetAntiAlias;
pub use cl9297::SetAntiAliasSamples;

pub use cl9297::SetEdgeFlag;

pub use cl9297::DrawInlineIndex;

pub use cl9297::SetInlineIndex2X16Align;

pub use cl9297::DrawInlineIndex2X16;

pub use cl9297::SetVertexGlobalBaseOffsetA;

pub use cl9297::SetVertexGlobalBaseOffsetB;

pub use cl9297::SetZcullRegionPixelOffsetA;

pub use cl9297::SetZcullRegionPixelOffsetB;

pub use cl9297::SetPointSpriteSelect;
pub use cl9297::SetPointSpriteSelectOrigin;
pub use cl9297::SetPointSpriteSelectRmode;
pub use cl9297::SetPointSpriteSelectTexture0;
pub use cl9297::SetPointSpriteSelectTexture1;
pub use cl9297::SetPointSpriteSelectTexture2;
pub use cl9297::SetPointSpriteSelectTexture3;
pub use cl9297::SetPointSpriteSelectTexture4;
pub use cl9297::SetPointSpriteSelectTexture5;
pub use cl9297::SetPointSpriteSelectTexture6;
pub use cl9297::SetPointSpriteSelectTexture7;
pub use cl9297::SetPointSpriteSelectTexture8;
pub use cl9297::SetPointSpriteSelectTexture9;

pub use cl9297::SetProgramRegionA;

pub use cl9297::SetProgramRegionB;

pub use cl9297::SetAttributeDefault;
pub use cl9297::SetAttributeDefaultColorFrontDiffuse;
pub use cl9297::SetAttributeDefaultColorFrontSpecular;
pub use cl9297::SetAttributeDefaultDx9Color0;
pub use cl9297::SetAttributeDefaultDx9Color1ToColor15;
pub use cl9297::SetAttributeDefaultFixedFncTexture;
pub use cl9297::SetAttributeDefaultGenericVector;

pub use cl9297::End;

pub use cl9297::Begin;
pub use cl9297::BeginInstanceId;
pub use cl9297::BeginOp;
pub use cl9297::BeginPrimitiveId;
pub use cl9297::BeginSplitMode;

pub use cl9297::SetVertexIdCopy;

pub use cl9297::AddToPrimitiveId;

pub use cl9297::LoadPrimitiveId;

pub use cl9297::SetShaderBasedCull;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetClassVersion {
    pub current: u32,
    pub oldest_supported: u32,
}

impl Mthd for SetClassVersion {
    const ADDR: u16 = 0x1638;
    const CLASS: u16 = 0xa097;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.current;
        assert!(field_u32 < (1 << 16));
        val |= field_u32;

        let field_u32 = self.oldest_supported;
        assert!(field_u32 < (1 << 16));
        val |= field_u32 << 16;

        val
    }
}

pub use cl9297::SetVabPage;
pub use cl9297::SetVabPageReadSelect;

pub use cl9297::DrawInlineVertex;

pub use cl9297::SetDaPrimitiveRestart;

pub use cl9297::SetDaPrimitiveRestartIndex;

pub use cl9297::SetDaOutput;

pub use cl9297::SetAntiAliasedPoint;

pub use cl9297::SetPointCenterMode;
pub use cl9297::SetPointCenterModeV;

pub use cl9297::SetLineSmoothParameters;
pub use cl9297::SetLineSmoothParametersFalloff;

pub use cl9297::SetLineStipple;

pub use cl9297::SetLineSmoothEdgeTable;

pub use cl9297::SetLineStippleParameters;

pub use cl9297::SetProvokingVertex;
pub use cl9297::SetProvokingVertexV;

pub use cl9297::SetTwoSidedLight;

pub use cl9297::SetPolygonStipple;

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
    pub fp32_nan_behavior: SetShaderControlFp32NanBehavior,
    pub fp32_f2i_nan_behavior: SetShaderControlFp32F2INanBehavior,
}

impl Mthd for SetShaderControl {
    const ADDR: u16 = 0x1690;
    const CLASS: u16 = 0xa097;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.default_partial as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32;

        let field_u32 = self.fp32_nan_behavior as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 1;

        let field_u32 = self.fp32_f2i_nan_behavior as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 2;

        val
    }
}

pub use cl9297::LaunchVertex;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct CheckClassVersion {
    pub current: u32,
    pub oldest_supported: u32,
}

impl Mthd for CheckClassVersion {
    const ADDR: u16 = 0x16a0;
    const CLASS: u16 = 0xa097;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.current;
        assert!(field_u32 < (1 << 16));
        val |= field_u32;

        let field_u32 = self.oldest_supported;
        assert!(field_u32 < (1 << 16));
        val |= field_u32 << 16;

        val
    }
}

pub use cl9297::SetSphVersion;

pub use cl9297::CheckSphVersion;

pub use cl9297::SetAlphaToCoverageOverride;
pub use cl9297::SetAlphaToCoverageOverrideQualifyByAntiAliasEnable;
pub use cl9297::SetAlphaToCoverageOverrideQualifyByPsSampleMaskOutput;

pub use cl9297::SetPolygonStipplePattern;

pub use cl9297::SetAamVersion;

pub use cl9297::CheckAamVersion;

pub use cl9297::SetZtLayer;

pub use cl9297::SetVabMemoryAreaA;

pub use cl9297::SetVabMemoryAreaB;

pub use cl9297::SetVabMemoryAreaC;
pub use cl9297::SetVabMemoryAreaCSize;

pub use cl9297::SetIndexBufferA;

pub use cl9297::SetIndexBufferB;

pub use cl9297::SetIndexBufferC;

pub use cl9297::SetIndexBufferD;

pub use cl9297::SetIndexBufferE;
pub use cl9297::SetIndexBufferEIndexSize;

pub use cl9297::SetIndexBufferF;

pub use cl9297::DrawIndexBuffer;

pub use cl9297::DrawIndexBuffer32BeginEndInstanceFirst;
pub use cl9297::DrawIndexBuffer32BeginEndInstanceFirstTopology;

pub use cl9297::DrawIndexBuffer16BeginEndInstanceFirst;
pub use cl9297::DrawIndexBuffer16BeginEndInstanceFirstTopology;

pub use cl9297::DrawIndexBuffer8BeginEndInstanceFirst;
pub use cl9297::DrawIndexBuffer8BeginEndInstanceFirstTopology;

pub use cl9297::DrawIndexBuffer32BeginEndInstanceSubsequent;
pub use cl9297::DrawIndexBuffer32BeginEndInstanceSubsequentTopology;

pub use cl9297::DrawIndexBuffer16BeginEndInstanceSubsequent;
pub use cl9297::DrawIndexBuffer16BeginEndInstanceSubsequentTopology;

pub use cl9297::DrawIndexBuffer8BeginEndInstanceSubsequent;
pub use cl9297::DrawIndexBuffer8BeginEndInstanceSubsequentTopology;

pub use cl9297::SetDepthBiasClamp;

pub use cl9297::SetVertexStreamInstanceA;

pub use cl9297::SetVertexStreamInstanceB;

pub use cl9297::SetAttributePointSize;

pub use cl9297::OglSetCull;

pub use cl9297::OglSetFrontFace;
pub use cl9297::OglSetFrontFaceV;

pub use cl9297::OglSetCullFace;
pub use cl9297::OglSetCullFaceV;

pub use cl9297::SetViewportPixel;
pub use cl9297::SetViewportPixelCenter;

pub use cl9297::SetViewportScaleOffset;

pub use cl9297::InvalidateConstantBufferCache;

pub use cl9297::SetViewportClipControl;
pub use cl9297::SetViewportClipControlGeometryClip;
pub use cl9297::SetViewportClipControlGeometryGuardband;
pub use cl9297::SetViewportClipControlGeometryGuardbandZ;
pub use cl9297::SetViewportClipControlLinePointCullGuardband;
pub use cl9297::SetViewportClipControlPixelMaxZ;
pub use cl9297::SetViewportClipControlPixelMinZ;

pub use cl9297::SetUserClipOp;
pub use cl9297::SetUserClipOpPlane0;
pub use cl9297::SetUserClipOpPlane1;
pub use cl9297::SetUserClipOpPlane2;
pub use cl9297::SetUserClipOpPlane3;
pub use cl9297::SetUserClipOpPlane4;
pub use cl9297::SetUserClipOpPlane5;
pub use cl9297::SetUserClipOpPlane6;
pub use cl9297::SetUserClipOpPlane7;

pub use cl9297::SetRenderEnableOverride;
pub use cl9297::SetRenderEnableOverrideMode;

pub use cl9297::SetPrimitiveTopologyControl;
pub use cl9297::SetPrimitiveTopologyControlOverride;

pub use cl9297::SetWindowClipEnable;

pub use cl9297::SetWindowClipType;
pub use cl9297::SetWindowClipTypeV;

pub use cl9297::InvalidateZcull;
pub use cl9297::InvalidateZcullV;

pub use cl9297::SetZcull;

pub use cl9297::SetZcullBounds;

pub use cl9297::SetPrimitiveTopology;
pub use cl9297::SetPrimitiveTopologyV;

pub use cl9297::ZcullSync;

pub use cl9297::SetClipIdTest;

pub use cl9297::SetSurfaceClipIdWidth;

pub use cl9297::SetClipId;

pub use cl9297::SetDepthBoundsTest;

pub use cl9297::SetBlendFloatOption;

pub use cl9297::SetLogicOp;

pub use cl9297::SetLogicOpFunc;
pub use cl9297::SetLogicOpFuncV;

pub use cl9297::SetZCompression;

pub use cl9297::ClearSurface;

pub use cl9297::ClearClipIdSurface;

pub use cl9297::SetColorCompression;

pub use cl9297::SetCtWrite;

pub use cl9297::PipeNop;

pub use cl9297::SetSpare00;

pub use cl9297::SetSpare01;

pub use cl9297::SetSpare02;

pub use cl9297::SetSpare03;

pub use cl9297::SetReportSemaphoreA;

pub use cl9297::SetReportSemaphoreB;

pub use cl9297::SetReportSemaphoreC;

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
    const CLASS: u16 = 0xa097;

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

pub use cl9297::SetVertexStreamAFormat;

pub use cl9297::SetVertexStreamALocationA;

pub use cl9297::SetVertexStreamALocationB;

pub use cl9297::SetVertexStreamAFrequency;

pub use cl9297::SetVertexStreamBFormat;

pub use cl9297::SetVertexStreamBLocationA;

pub use cl9297::SetVertexStreamBLocationB;

pub use cl9297::SetVertexStreamBFrequency;

pub use cl9297::SetBlendPerTargetSeparateForAlpha;

pub use cl9297::SetBlendPerTargetColorOp;
pub use cl9297::SetBlendPerTargetColorOpV;

pub use cl9297::SetBlendPerTargetColorSourceCoeff;
pub use cl9297::SetBlendPerTargetColorSourceCoeffV;

pub use cl9297::SetBlendPerTargetColorDestCoeff;
pub use cl9297::SetBlendPerTargetColorDestCoeffV;

pub use cl9297::SetBlendPerTargetAlphaOp;
pub use cl9297::SetBlendPerTargetAlphaOpV;

pub use cl9297::SetBlendPerTargetAlphaSourceCoeff;
pub use cl9297::SetBlendPerTargetAlphaSourceCoeffV;

pub use cl9297::SetBlendPerTargetAlphaDestCoeff;
pub use cl9297::SetBlendPerTargetAlphaDestCoeffV;

pub use cl9297::SetVertexStreamLimitAA;

pub use cl9297::SetVertexStreamLimitAB;

pub use cl9297::SetVertexStreamLimitBA;

pub use cl9297::SetVertexStreamLimitBB;

pub use cl9297::SetPipelineShader;
pub use cl9297::SetPipelineShaderType;

pub use cl9297::SetPipelineProgram;

pub use cl9297::SetPipelineReservedA;

pub use cl9297::SetPipelineRegisterCount;

pub use cl9297::SetPipelineBinding;

pub use cl9297::SetPipelineReservedB;

pub use cl9297::SetPipelineReservedC;

pub use cl9297::SetPipelineReservedD;

pub use cl9297::SetPipelineReservedE;

pub use cl9297::SetFalcon00;

pub use cl9297::SetFalcon01;

pub use cl9297::SetFalcon02;

pub use cl9297::SetFalcon03;

pub use cl9297::SetFalcon04;

pub use cl9297::SetFalcon05;

pub use cl9297::SetFalcon06;

pub use cl9297::SetFalcon07;

pub use cl9297::SetFalcon08;

pub use cl9297::SetFalcon09;

pub use cl9297::SetFalcon10;

pub use cl9297::SetFalcon11;

pub use cl9297::SetFalcon12;

pub use cl9297::SetFalcon13;

pub use cl9297::SetFalcon14;

pub use cl9297::SetFalcon15;

pub use cl9297::SetFalcon16;

pub use cl9297::SetFalcon17;

pub use cl9297::SetFalcon18;

pub use cl9297::SetFalcon19;

pub use cl9297::SetFalcon20;

pub use cl9297::SetFalcon21;

pub use cl9297::SetFalcon22;

pub use cl9297::SetFalcon23;

pub use cl9297::SetFalcon24;

pub use cl9297::SetFalcon25;

pub use cl9297::SetFalcon26;

pub use cl9297::SetFalcon27;

pub use cl9297::SetFalcon28;

pub use cl9297::SetFalcon29;

pub use cl9297::SetFalcon30;

pub use cl9297::SetFalcon31;

pub use cl9297::SetConstantBufferSelectorA;

pub use cl9297::SetConstantBufferSelectorB;

pub use cl9297::SetConstantBufferSelectorC;

pub use cl9297::LoadConstantBufferOffset;

pub use cl9297::LoadConstantBuffer;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct BindGroupReservedA {
    pub v: u32,
}

impl ArrayMthd for BindGroupReservedA {
    const CLASS: u16 = 0xa097;

    fn addr(i: usize) -> u16 {
        (0x2400 + i * 32).try_into().unwrap()
    }

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.v;
        assert!(field_u32 < (1 << 1));
        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct BindGroupReservedB {
    pub v: u32,
}

impl ArrayMthd for BindGroupReservedB {
    const CLASS: u16 = 0xa097;

    fn addr(i: usize) -> u16 {
        (0x2404 + i * 32).try_into().unwrap()
    }

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.v;
        assert!(field_u32 < (1 << 1));
        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct BindGroupReservedC {
    pub v: u32,
}

impl ArrayMthd for BindGroupReservedC {
    const CLASS: u16 = 0xa097;

    fn addr(i: usize) -> u16 {
        (0x2408 + i * 32).try_into().unwrap()
    }

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.v;
        assert!(field_u32 < (1 << 1));
        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct BindGroupReservedD {
    pub v: u32,
}

impl ArrayMthd for BindGroupReservedD {
    const CLASS: u16 = 0xa097;

    fn addr(i: usize) -> u16 {
        (0x240c + i * 32).try_into().unwrap()
    }

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.v;
        assert!(field_u32 < (1 << 1));
        val |= field_u32;

        val
    }
}

pub use cl9297::BindGroupConstantBuffer;

pub use cl9297::SetColorClamp;

#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum NoopXXXSetValveHigherPriority {
    Compute = 0x00000000,
    Graphics = 0x00000001,
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct NoopXXXSetValve {
    pub higher_priority: NoopXXXSetValveHigherPriority,
}

impl Mthd for NoopXXXSetValve {
    const ADDR: u16 = 0x2604;
    const CLASS: u16 = 0xa097;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.higher_priority as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetBindlessTexture {
    pub constant_buffer_slot_select: u32,
}

impl Mthd for SetBindlessTexture {
    const ADDR: u16 = 0x2608;
    const CLASS: u16 = 0xa097;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.constant_buffer_slot_select;
        assert!(field_u32 < (1 << 5));
        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetTrapHandler {
    pub offset: u32,
}

impl Mthd for SetTrapHandler {
    const ADDR: u16 = 0x260c;
    const CLASS: u16 = 0xa097;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;

        val |= field_u32;

        val
    }
}

pub use cl9297::SetShaderPerformanceCounterValue;

pub use cl9297::SetShaderPerformanceCounterEvent;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetShaderPerformanceCounterControlA {
    pub event0: u32,
    pub bit_select0: u32,
    pub event1: u32,
    pub bit_select1: u32,
    pub event2: u32,
    pub bit_select2: u32,
    pub event3: u32,
    pub bit_select3: u32,
    pub event4: u32,
    pub bit_select4: u32,
    pub event5: u32,
    pub bit_select5: u32,
    pub spare: u32,
}

impl ArrayMthd for SetShaderPerformanceCounterControlA {
    const CLASS: u16 = 0xa097;

    fn addr(i: usize) -> u16 {
        (0x339c + i * 4).try_into().unwrap()
    }

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.event0;
        assert!(field_u32 < (1 << 2));
        val |= field_u32;

        let field_u32 = self.bit_select0;
        assert!(field_u32 < (1 << 3));
        val |= field_u32 << 2;

        let field_u32 = self.event1;
        assert!(field_u32 < (1 << 2));
        val |= field_u32 << 5;

        let field_u32 = self.bit_select1;
        assert!(field_u32 < (1 << 3));
        val |= field_u32 << 7;

        let field_u32 = self.event2;
        assert!(field_u32 < (1 << 2));
        val |= field_u32 << 10;

        let field_u32 = self.bit_select2;
        assert!(field_u32 < (1 << 3));
        val |= field_u32 << 12;

        let field_u32 = self.event3;
        assert!(field_u32 < (1 << 2));
        val |= field_u32 << 15;

        let field_u32 = self.bit_select3;
        assert!(field_u32 < (1 << 3));
        val |= field_u32 << 17;

        let field_u32 = self.event4;
        assert!(field_u32 < (1 << 2));
        val |= field_u32 << 20;

        let field_u32 = self.bit_select4;
        assert!(field_u32 < (1 << 3));
        val |= field_u32 << 22;

        let field_u32 = self.event5;
        assert!(field_u32 < (1 << 2));
        val |= field_u32 << 25;

        let field_u32 = self.bit_select5;
        assert!(field_u32 < (1 << 3));
        val |= field_u32 << 27;

        let field_u32 = self.spare;
        assert!(field_u32 < (1 << 2));
        val |= field_u32 << 30;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetShaderPerformanceCounterControlB {
    pub edge: u32,
    pub mode: u32,
    pub windowed: u32,
    pub func: u32,
}

impl ArrayMthd for SetShaderPerformanceCounterControlB {
    const CLASS: u16 = 0xa097;

    fn addr(i: usize) -> u16 {
        (0x33bc + i * 4).try_into().unwrap()
    }

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.edge;
        assert!(field_u32 < (1 << 1));
        val |= field_u32;

        let field_u32 = self.mode;
        assert!(field_u32 < (1 << 2));
        val |= field_u32 << 1;

        let field_u32 = self.windowed;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 3;

        let field_u32 = self.func;
        assert!(field_u32 < (1 << 16));
        val |= field_u32 << 4;

        val
    }
}

pub use cl9297::SetShaderPerformanceCounterTrapControl;

pub use cl9297::SetMmeShadowScratch;

pub use cl9297::CallMmeMacro;

pub use cl9297::CallMmeData;
