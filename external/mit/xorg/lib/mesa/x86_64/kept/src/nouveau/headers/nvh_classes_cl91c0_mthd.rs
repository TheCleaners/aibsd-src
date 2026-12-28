use crate::ArrayMthd;
use crate::Mthd;

use crate::classes::cl90c0::mthd as cl90c0;

// parsed class NV91C0

pub use cl90c0::SetObject;

pub use cl90c0::NoOperation;

pub use cl90c0::SetNotifyA;

pub use cl90c0::SetNotifyB;

pub use cl90c0::Notify;
pub use cl90c0::NotifyType;

pub use cl90c0::WaitForIdle;

pub use cl90c0::LoadMmeInstructionRamPointer;

pub use cl90c0::LoadMmeInstructionRam;

pub use cl90c0::LoadMmeStartAddressRamPointer;

pub use cl90c0::LoadMmeStartAddressRam;

pub use cl90c0::SetMmeShadowRamControl;
pub use cl90c0::SetMmeShadowRamControlMode;

pub use cl90c0::SetGlobalRenderEnableA;

pub use cl90c0::SetGlobalRenderEnableB;

pub use cl90c0::SetGlobalRenderEnableC;
pub use cl90c0::SetGlobalRenderEnableCMode;

pub use cl90c0::SendGoIdle;

pub use cl90c0::PmTrigger;

pub use cl90c0::SetInstrumentationMethodHeader;

pub use cl90c0::SetInstrumentationMethodData;

pub use cl90c0::SetShaderLocalMemoryLowSize;

pub use cl90c0::SetShaderLocalMemoryHighSize;

pub use cl90c0::SetShaderLocalMemoryCrsSize;

pub use cl90c0::SetBindingControlTexture;
pub use cl90c0::SetBindingControlTextureMaxActiveHeaders;
pub use cl90c0::SetBindingControlTextureMaxActiveSamplers;

pub use cl90c0::SetShaderSharedMemoryWindow;

pub use cl90c0::InvalidateShaderCaches;

pub use cl90c0::BindTextureSampler;

pub use cl90c0::BindTextureHeader;

pub use cl90c0::BindExtraTextureSampler;

pub use cl90c0::BindExtraTextureHeader;

pub use cl90c0::SetCtaRasterSizeA;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetCtaRasterSizeB {
    pub depth: u32,
    pub width_upper: u32,
}

impl Mthd for SetCtaRasterSizeB {
    const ADDR: u16 = 0x023c;
    const CLASS: u16 = 0x91c0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.depth;
        assert!(field_u32 < (1 << 16));
        val |= field_u32;

        let field_u32 = self.width_upper;
        assert!(field_u32 < (1 << 16));
        val |= field_u32 << 16;

        val
    }
}

pub use cl90c0::InvalidateTextureHeaderCacheNoWfi;
pub use cl90c0::InvalidateTextureHeaderCacheNoWfiLines;

pub use cl90c0::SetShaderSharedMemorySize;

pub use cl90c0::SetCtaThreadCount;

pub use cl90c0::SetCtaBarrierCount;

pub use cl90c0::TestForCompute;

pub use cl90c0::BeginGrid;

pub use cl90c0::SetWorkDistribution;

pub use cl90c0::SetCtaRegisterCount;

pub use cl90c0::SetGaToVaMappingMode;
pub use cl90c0::SetGaToVaMappingModeV;

pub use cl90c0::LoadGaToVaMappingEntry;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetTexHeaderExtendedDimensions {
    pub enable: bool,
}

impl Mthd for SetTexHeaderExtendedDimensions {
    const ADDR: u16 = 0x02e0;
    const CLASS: u16 = 0x91c0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.enable as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32;

        val
    }
}

#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum SetL1ConfigurationDirectlyAddressableMemory {
    Size16kb = 0x00000001,
    Size32kb = 0x00000002,
    Size48kb = 0x00000003,
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetL1Configuration {
    pub directly_addressable_memory: SetL1ConfigurationDirectlyAddressableMemory,
}

impl Mthd for SetL1Configuration {
    const ADDR: u16 = 0x0308;
    const CLASS: u16 = 0x91c0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.directly_addressable_memory as u32;
        assert!(field_u32 < (1 << 3));
        val |= field_u32;

        val
    }
}

pub use cl90c0::SetRenderEnableControl;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct WaitRefCount {
    pub ref_cnt: u32,
    pub flush_sys_mem: bool,
}

impl Mthd for WaitRefCount {
    const ADDR: u16 = 0x0360;
    const CLASS: u16 = 0x91c0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.ref_cnt;
        assert!(field_u32 < (1 << 4));
        val |= field_u32 << 8;

        let field_u32 = self.flush_sys_mem as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetLaunchId {
    pub ref_cnt: u32,
}

impl Mthd for SetLaunchId {
    const ADDR: u16 = 0x036c;
    const CLASS: u16 = 0x91c0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.ref_cnt;
        assert!(field_u32 < (1 << 4));
        val |= field_u32;

        val
    }
}

pub use cl90c0::SetCtaThreadDimensionA;

pub use cl90c0::SetCtaThreadDimensionB;

pub use cl90c0::SetCtaProgramStart;

pub use cl90c0::SetFalcon00;

pub use cl90c0::SetFalcon01;

pub use cl90c0::SetFalcon02;

pub use cl90c0::SetFalcon03;

pub use cl90c0::SetFalcon04;

pub use cl90c0::SetFalcon05;

pub use cl90c0::SetFalcon06;

pub use cl90c0::SetFalcon07;

pub use cl90c0::SetFalcon08;

pub use cl90c0::SetFalcon09;

pub use cl90c0::SetFalcon10;

pub use cl90c0::SetFalcon11;

pub use cl90c0::SetFalcon12;

pub use cl90c0::SetFalcon13;

pub use cl90c0::SetFalcon14;

pub use cl90c0::SetFalcon15;

pub use cl90c0::SetFalcon16;

pub use cl90c0::SetFalcon17;

pub use cl90c0::SetFalcon18;

pub use cl90c0::SetFalcon19;

pub use cl90c0::SetFalcon20;

pub use cl90c0::SetFalcon21;

pub use cl90c0::SetFalcon22;

pub use cl90c0::SetFalcon23;

pub use cl90c0::SetFalcon24;

pub use cl90c0::SetFalcon25;

pub use cl90c0::SetFalcon26;

pub use cl90c0::SetFalcon27;

pub use cl90c0::SetFalcon28;

pub use cl90c0::SetFalcon29;

pub use cl90c0::SetFalcon30;

pub use cl90c0::SetFalcon31;

pub use cl90c0::SetMaxSmCount;

pub use cl90c0::SetShaderLocalMemoryWindow;

pub use cl90c0::SetGridParam;

pub use cl90c0::SetShaderLocalMemoryA;

pub use cl90c0::SetShaderLocalMemoryB;

pub use cl90c0::SetShaderLocalMemoryC;

pub use cl90c0::SetShaderLocalMemoryD;

pub use cl90c0::SetShaderLocalMemoryE;

pub use cl90c0::EndGrid;

pub use cl90c0::SetLaunchSize;

pub use cl90c0::SetApiVisibleCallLimit;
pub use cl90c0::SetApiVisibleCallLimitCta;

pub use cl90c0::SetShaderCacheControl;

pub use cl90c0::SetSmTimeoutInterval;

pub use cl90c0::SetSpareNoop12;

pub use cl90c0::SetSpareNoop13;

pub use cl90c0::SetSpareNoop14;

pub use cl90c0::SetSpareNoop15;

pub use cl90c0::SetForceOneTextureUnit;

pub use cl90c0::SetSpareNoop00;

pub use cl90c0::SetSpareNoop01;

pub use cl90c0::SetSpareNoop02;

pub use cl90c0::SetSpareNoop03;

pub use cl90c0::SetSpareNoop04;

pub use cl90c0::SetSpareNoop05;

pub use cl90c0::SetSpareNoop06;

pub use cl90c0::SetSpareNoop07;

pub use cl90c0::SetSpareNoop08;

pub use cl90c0::SetSpareNoop09;

pub use cl90c0::SetSpareNoop10;

pub use cl90c0::SetSpareNoop11;

pub use cl90c0::UnbindAll;

pub use cl90c0::SetSamplerBinding;
pub use cl90c0::SetSamplerBindingV;

pub use cl90c0::InvalidateTextureDataCacheNoWfi;
pub use cl90c0::InvalidateTextureDataCacheNoWfiLines;

pub use cl90c0::SetShaderScheduling;
pub use cl90c0::SetShaderSchedulingMode;

pub use cl90c0::InvalidateSamplerCache;
pub use cl90c0::InvalidateSamplerCacheLines;

pub use cl90c0::InvalidateTextureHeaderCache;
pub use cl90c0::InvalidateTextureHeaderCacheLines;

pub use cl90c0::InvalidateTextureDataCache;
pub use cl90c0::InvalidateTextureDataCacheLevels;
pub use cl90c0::InvalidateTextureDataCacheLines;

pub use cl90c0::SetGlobalColorKey;

pub use cl90c0::InvalidateSamplerCacheNoWfi;
pub use cl90c0::InvalidateSamplerCacheNoWfiLines;

pub use cl90c0::PerfmonTransfer;

pub use cl90c0::SetShaderExceptions;

pub use cl90c0::SetRenderEnableA;

pub use cl90c0::SetRenderEnableB;

pub use cl90c0::SetRenderEnableC;
pub use cl90c0::SetRenderEnableCMode;

pub use cl90c0::SetTexSamplerPoolA;

pub use cl90c0::SetTexSamplerPoolB;

pub use cl90c0::SetTexSamplerPoolC;

pub use cl90c0::SetTexHeaderPoolA;

pub use cl90c0::SetTexHeaderPoolB;

pub use cl90c0::SetTexHeaderPoolC;

pub use cl90c0::SetProgramRegionA;

pub use cl90c0::SetProgramRegionB;

pub use cl90c0::SetCubemapInterFaceFiltering;
pub use cl90c0::SetCubemapInterFaceFilteringMode;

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
    const CLASS: u16 = 0x91c0;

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

pub use cl90c0::BindConstantBuffer;

pub use cl90c0::InvalidateShaderCachesNoWfi;

pub use cl90c0::InvalidateConstantBufferCache;

pub use cl90c0::SetRenderEnableOverride;
pub use cl90c0::SetRenderEnableOverrideMode;

pub use cl90c0::PipeNop;

pub use cl90c0::SetSpare00;

pub use cl90c0::SetSpare01;

pub use cl90c0::SetSpare02;

pub use cl90c0::SetSpare03;

pub use cl90c0::SetReportSemaphoreA;

pub use cl90c0::SetReportSemaphoreB;

pub use cl90c0::SetReportSemaphoreC;

pub use cl90c0::SetReportSemaphoreD;
pub use cl90c0::SetReportSemaphoreDOperation;
pub use cl90c0::SetReportSemaphoreDStructureSize;

pub use cl90c0::SetConstantBufferSelectorA;

pub use cl90c0::SetConstantBufferSelectorB;

pub use cl90c0::SetConstantBufferSelectorC;

pub use cl90c0::LoadConstantBufferOffset;

pub use cl90c0::LoadConstantBuffer;

pub use cl90c0::SetSuLdStTargetA;

pub use cl90c0::SetSuLdStTargetB;

pub use cl90c0::SetSuLdStTargetC;

pub use cl90c0::SetSuLdStTargetD;
pub use cl90c0::SetSuLdStTargetDLayoutInMemory;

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
    pub suq_pixfmt: u32,
}

impl ArrayMthd for SetSuLdStTargetFormat {
    const CLASS: u16 = 0x91c0;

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

        let field_u32 = self.suq_pixfmt;
        assert!(field_u32 < (1 << 9));
        val |= field_u32 << 17;

        val
    }
}

pub use cl90c0::SetSuLdStTargetBlockSize;
pub use cl90c0::SetSuLdStTargetBlockSizeHeight;
pub use cl90c0::SetSuLdStTargetBlockSizeWidth;

pub use cl90c0::SetShaderPerformanceCounterValue;

pub use cl90c0::SetShaderPerformanceCounterEvent;

pub use cl90c0::SetShaderPerformanceCounterControlA;

pub use cl90c0::SetShaderPerformanceCounterControlB;

pub use cl90c0::SetShaderPerformanceCounterTrapControl;

pub use cl90c0::SetMmeShadowScratch;

pub use cl90c0::CallMmeMacro;

pub use cl90c0::CallMmeData;
