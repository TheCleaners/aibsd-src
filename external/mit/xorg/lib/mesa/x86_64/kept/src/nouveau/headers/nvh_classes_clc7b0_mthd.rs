use crate::ArrayMthd;
use crate::Mthd;

use crate::classes::clc5b0::mthd as clc5b0;

// parsed class NVC7B0

pub use clc5b0::Nop;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct PmTrigger {
    pub v: u32,
}

impl Mthd for PmTrigger {
    const ADDR: u16 = 0x00000140;
    const CLASS: u16 = 0x0000c7b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.v;

        val |= field_u32;

        val
    }
}

#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum SetApplicationIdId {
    Mpeg12 = 0x00000001,
    Vc1 = 0x00000002,
    H264 = 0x00000003,
    Mpeg4 = 0x00000004,
    Vp8 = 0x00000005,
    Ctr64 = 0x00000006,
    Hevc = 0x00000007,
    NewH264 = 0x00000008,
    Vp9 = 0x00000009,
    Pass1 = 0x0000000a,
    HevcParser = 0x0000000c,
    UcodeTest = 0x0000000d,
    HwdrmPrDecryptaudio = 0x0000000e,
    HwdrmPrDecryptaudiomultiple = 0x0000000f,
    HwdrmPrPreprocessencrypteddata = 0x00000010,
    Vp9WithParser = 0x00000011,
    Avd = 0x00000012,
    HwDrmPr4Decryptcontentmultiple = 0x00000013,
    Dhke = 0x00000020,
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetApplicationId {
    pub id: SetApplicationIdId,
}

impl Mthd for SetApplicationId {
    const ADDR: u16 = 0x00000200;
    const CLASS: u16 = 0x0000c7b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.id as u32;

        val |= field_u32;

        val
    }
}

pub use clc5b0::SetWatchdogTimer;

pub use clc5b0::SemaphoreA;

pub use clc5b0::SemaphoreB;

pub use clc5b0::SemaphoreC;

pub use clc5b0::CtxSaveArea;

pub use clc5b0::CtxSwitch;
pub use clc5b0::CtxSwitchOp;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetSemaphorePayloadLower {
    pub payload_lower: u32,
}

impl Mthd for SetSemaphorePayloadLower {
    const ADDR: u16 = 0x00000254;
    const CLASS: u16 = 0x0000c7b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.payload_lower;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetSemaphorePayloadUpper {
    pub payload_upper: u32,
}

impl Mthd for SetSemaphorePayloadUpper {
    const ADDR: u16 = 0x00000258;
    const CLASS: u16 = 0x0000c7b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.payload_upper;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetMonitoredFenceSignalAddressBaseA {
    pub lower: u32,
}

impl Mthd for SetMonitoredFenceSignalAddressBaseA {
    const ADDR: u16 = 0x0000025C;
    const CLASS: u16 = 0x0000c7b0;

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
    const ADDR: u16 = 0x00000260;
    const CLASS: u16 = 0x0000c7b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.upper;

        val |= field_u32;

        val
    }
}

#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum ExecuteNotify {
    Disable = 0x00000000,
    Enable = 0x00000001,
}
#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum ExecuteNotifyOn {
    End = 0x00000000,
    Begin = 0x00000001,
}
#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum ExecutePredication {
    Disable = 0x00000000,
    Enable = 0x00000001,
}
#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum ExecutePredicationOp {
    EqualZero = 0x00000000,
    NotEqualZero = 0x00000001,
}
#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum ExecuteAwaken {
    Disable = 0x00000000,
    Enable = 0x00000001,
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct Execute {
    pub notify: ExecuteNotify,
    pub notify_on: ExecuteNotifyOn,
    pub predication: ExecutePredication,
    pub predication_op: ExecutePredicationOp,
    pub awaken: ExecuteAwaken,
}

impl Mthd for Execute {
    const ADDR: u16 = 0x00000300;
    const CLASS: u16 = 0x0000c7b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.notify as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32;

        let field_u32 = self.notify_on as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 1;

        let field_u32 = self.predication as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 2;

        let field_u32 = self.predication_op as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 3;

        let field_u32 = self.awaken as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 8;

        val
    }
}

#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum SemaphoreDStructureSize {
    One = 0x00000000,
    Four = 0x00000001,
    Two = 0x00000002,
}
#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum SemaphoreDOperation {
    Release = 0x00000000,
    Reserved0 = 0x00000001,
    Reserved1 = 0x00000002,
    Trap = 0x00000003,
}
#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum SemaphoreDTrapType {
    Unconditional = 0x00000000,
    Conditional = 0x00000001,
    ConditionalExt = 0x00000002,
}
#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum SemaphoreDPayloadSize {
    _32bit = 0x00000000,
    _64bit = 0x00000001,
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SemaphoreD {
    pub structure_size: SemaphoreDStructureSize,
    pub awaken_enable: bool,
    pub operation: SemaphoreDOperation,
    pub flush_disable: bool,
    pub trap_type: SemaphoreDTrapType,
    pub payload_size: SemaphoreDPayloadSize,
}

impl Mthd for SemaphoreD {
    const ADDR: u16 = 0x00000304;
    const CLASS: u16 = 0x0000c7b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.structure_size as u32;
        assert!(field_u32 < (1 << 2));
        val |= field_u32;

        let field_u32 = self.awaken_enable as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 8;

        let field_u32 = self.operation as u32;
        assert!(field_u32 < (1 << 2));
        val |= field_u32 << 16;

        let field_u32 = self.flush_disable as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 21;

        let field_u32 = self.trap_type as u32;
        assert!(field_u32 < (1 << 2));
        val |= field_u32 << 22;

        let field_u32 = self.payload_size as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 24;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetPredicationOffsetUpper {
    pub offset: u32,
}

impl Mthd for SetPredicationOffsetUpper {
    const ADDR: u16 = 0x00000308;
    const CLASS: u16 = 0x0000c7b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;
        assert!(field_u32 < (1 << 8));
        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetPredicationOffsetLower {
    pub offset: u32,
}

impl Mthd for SetPredicationOffsetLower {
    const ADDR: u16 = 0x0000030C;
    const CLASS: u16 = 0x0000c7b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetAuxiliaryDataBuffer {
    pub offset: u32,
}

impl Mthd for SetAuxiliaryDataBuffer {
    const ADDR: u16 = 0x00000310;
    const CLASS: u16 = 0x0000c7b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;

        val |= field_u32;

        val
    }
}

#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum SetControlParamsCodecType {
    Mpeg1 = 0x00000000,
    Mpeg2 = 0x00000001,
    Vc1 = 0x00000002,
    H264 = 0x00000003,
    Mpeg4 = 0x00000004,
    Vp8 = 0x00000005,
    Hevc = 0x00000007,
    Vp9 = 0x00000009,
    Av1 = 0x0000000a,
}
#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum SetControlParamsTestrunEnv {
    Trace3DRun = 0x00000000,
    ProdRun = 0x00000001,
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetControlParams {
    pub codec_type: SetControlParamsCodecType,
    pub gptimer_on: u32,
    pub ret_error: u32,
    pub err_conceal_on: u32,
    pub error_frm_idx: u32,
    pub mbtimer_on: u32,
    pub ec_intra_frame_using_pslc: u32,
    pub ignore_some_fields_crc_check: u32,
    pub event_trace_logging_on: u32,
    pub all_intra_frame: u32,
    pub testrun_env: SetControlParamsTestrunEnv,
    pub reserved: u32,
    pub enable_encrypt: u32,
    pub encryptmode: u32,
}

impl Mthd for SetControlParams {
    const ADDR: u16 = 0x00000400;
    const CLASS: u16 = 0x0000c7b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.codec_type as u32;
        assert!(field_u32 < (1 << 4));
        val |= field_u32;

        let field_u32 = self.gptimer_on;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 4;

        let field_u32 = self.ret_error;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 5;

        let field_u32 = self.err_conceal_on;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 6;

        let field_u32 = self.error_frm_idx;
        assert!(field_u32 < (1 << 6));
        val |= field_u32 << 7;

        let field_u32 = self.mbtimer_on;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 13;

        let field_u32 = self.ec_intra_frame_using_pslc;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 14;

        let field_u32 = self.ignore_some_fields_crc_check;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 15;

        let field_u32 = self.event_trace_logging_on;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 16;

        let field_u32 = self.all_intra_frame;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 17;

        let field_u32 = self.testrun_env as u32;
        assert!(field_u32 < (1 << 2));
        val |= field_u32 << 18;

        let field_u32 = self.reserved;
        assert!(field_u32 < (1 << 7));
        val |= field_u32 << 20;

        let field_u32 = self.enable_encrypt;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 27;

        let field_u32 = self.encryptmode;
        assert!(field_u32 < (1 << 4));
        val |= field_u32 << 28;

        val
    }
}

pub use clc5b0::SetDrvPicSetupOffset;

pub use clc5b0::SetInBufBaseOffset;

pub use clc5b0::SetPictureIndex;

pub use clc5b0::SetSliceOffsetsBufOffset;

pub use clc5b0::SetColocDataOffset;

pub use clc5b0::SetHistoryOffset;

pub use clc5b0::SetDisplayBufSize;

pub use clc5b0::SetHistogramOffset;

pub use clc5b0::SetNvdecStatusOffset;

pub use clc5b0::SetDisplayBufLumaOffset;

pub use clc5b0::SetDisplayBufChromaOffset;

pub use clc5b0::SetPictureLumaOffset0;

pub use clc5b0::SetPictureLumaOffset1;

pub use clc5b0::SetPictureLumaOffset2;

pub use clc5b0::SetPictureLumaOffset3;

pub use clc5b0::SetPictureLumaOffset4;

pub use clc5b0::SetPictureLumaOffset5;

pub use clc5b0::SetPictureLumaOffset6;

pub use clc5b0::SetPictureLumaOffset7;

pub use clc5b0::SetPictureLumaOffset8;

pub use clc5b0::SetPictureLumaOffset9;

pub use clc5b0::SetPictureLumaOffset10;

pub use clc5b0::SetPictureLumaOffset11;

pub use clc5b0::SetPictureLumaOffset12;

pub use clc5b0::SetPictureLumaOffset13;

pub use clc5b0::SetPictureLumaOffset14;

pub use clc5b0::SetPictureLumaOffset15;

pub use clc5b0::SetPictureLumaOffset16;

pub use clc5b0::SetPictureChromaOffset0;

pub use clc5b0::SetPictureChromaOffset1;

pub use clc5b0::SetPictureChromaOffset2;

pub use clc5b0::SetPictureChromaOffset3;

pub use clc5b0::SetPictureChromaOffset4;

pub use clc5b0::SetPictureChromaOffset5;

pub use clc5b0::SetPictureChromaOffset6;

pub use clc5b0::SetPictureChromaOffset7;

pub use clc5b0::SetPictureChromaOffset8;

pub use clc5b0::SetPictureChromaOffset9;

pub use clc5b0::SetPictureChromaOffset10;

pub use clc5b0::SetPictureChromaOffset11;

pub use clc5b0::SetPictureChromaOffset12;

pub use clc5b0::SetPictureChromaOffset13;

pub use clc5b0::SetPictureChromaOffset14;

pub use clc5b0::SetPictureChromaOffset15;

pub use clc5b0::SetPictureChromaOffset16;

pub use clc5b0::SetPicScratchBufOffset;

pub use clc5b0::SetExternalMvbufferOffset;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetSubSampleMapOffset {
    pub offset: u32,
}

impl Mthd for SetSubSampleMapOffset {
    const ADDR: u16 = 0x000004C0;
    const CLASS: u16 = 0x0000c7b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetSubSampleMapIvOffset {
    pub offset: u32,
}

impl Mthd for SetSubSampleMapIvOffset {
    const ADDR: u16 = 0x000004C4;
    const CLASS: u16 = 0x0000c7b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetIntraTopBufOffset {
    pub offset: u32,
}

impl Mthd for SetIntraTopBufOffset {
    const ADDR: u16 = 0x000004C8;
    const CLASS: u16 = 0x0000c7b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetTileSizeBufOffset {
    pub offset: u32,
}

impl Mthd for SetTileSizeBufOffset {
    const ADDR: u16 = 0x000004CC;
    const CLASS: u16 = 0x0000c7b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetFilterBufferOffset {
    pub offset: u32,
}

impl Mthd for SetFilterBufferOffset {
    const ADDR: u16 = 0x000004D0;
    const CLASS: u16 = 0x0000c7b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetCrcStructOffset {
    pub offset: u32,
}

impl Mthd for SetCrcStructOffset {
    const ADDR: u16 = 0x000004D4;
    const CLASS: u16 = 0x0000c7b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetPrSsmContentInfoBufOffset {
    pub offset: u32,
}

impl Mthd for SetPrSsmContentInfoBufOffset {
    const ADDR: u16 = 0x000004D8;
    const CLASS: u16 = 0x0000c7b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;

        val |= field_u32;

        val
    }
}

pub use clc5b0::H264SetMbhistBufOffset;

pub use clc5b0::Vp8SetProbDataOffset;

pub use clc5b0::Vp8SetHeaderPartitionBufBaseOffset;

pub use clc5b0::HevcSetScalingListOffset;

pub use clc5b0::HevcSetTileSizesOffset;

pub use clc5b0::HevcSetFilterBufferOffset;

pub use clc5b0::HevcSetSaoBufferOffset;

pub use clc5b0::HevcSetSliceInfoBufferOffset;

pub use clc5b0::HevcSetSliceGroupIndex;

pub use clc5b0::Vp9SetProbTabBufOffset;

pub use clc5b0::Vp9SetCtxCounterBufOffset;

pub use clc5b0::Vp9SetSegmentReadBufOffset;

pub use clc5b0::Vp9SetSegmentWriteBufOffset;

pub use clc5b0::Vp9SetTileSizeBufOffset;

pub use clc5b0::Vp9SetColMvwriteBufOffset;

pub use clc5b0::Vp9SetColMvreadBufOffset;

pub use clc5b0::Vp9SetFilterBufferOffset;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct Vp9ParserSetPicSetupOffset {
    pub offset: u32,
}

impl Mthd for Vp9ParserSetPicSetupOffset {
    const ADDR: u16 = 0x000005E0;
    const CLASS: u16 = 0x0000c7b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct Vp9ParserSetPrevPicSetupOffset {
    pub offset: u32,
}

impl Mthd for Vp9ParserSetPrevPicSetupOffset {
    const ADDR: u16 = 0x000005E4;
    const CLASS: u16 = 0x0000c7b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct Vp9ParserSetProbTabBufOffset {
    pub offset: u32,
}

impl Mthd for Vp9ParserSetProbTabBufOffset {
    const ADDR: u16 = 0x000005E8;
    const CLASS: u16 = 0x0000c7b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct Pass1SetClearHeaderOffset {
    pub offset: u32,
}

impl Mthd for Pass1SetClearHeaderOffset {
    const ADDR: u16 = 0x00000600;
    const CLASS: u16 = 0x0000c7b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct Pass1SetReEncryptOffset {
    pub offset: u32,
}

impl Mthd for Pass1SetReEncryptOffset {
    const ADDR: u16 = 0x00000604;
    const CLASS: u16 = 0x0000c7b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct Pass1SetVp8TokenOffset {
    pub offset: u32,
}

impl Mthd for Pass1SetVp8TokenOffset {
    const ADDR: u16 = 0x00000608;
    const CLASS: u16 = 0x0000c7b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct Pass1SetInputDataOffset {
    pub offset: u32,
}

impl Mthd for Pass1SetInputDataOffset {
    const ADDR: u16 = 0x0000060C;
    const CLASS: u16 = 0x0000c7b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct Pass1SetOutputDataSizeOffset {
    pub offset: u32,
}

impl Mthd for Pass1SetOutputDataSizeOffset {
    const ADDR: u16 = 0x00000610;
    const CLASS: u16 = 0x0000c7b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct Av1SetProbTabReadBufOffset {
    pub offset: u32,
}

impl Mthd for Av1SetProbTabReadBufOffset {
    const ADDR: u16 = 0x00000640;
    const CLASS: u16 = 0x0000c7b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct Av1SetProbTabWriteBufOffset {
    pub offset: u32,
}

impl Mthd for Av1SetProbTabWriteBufOffset {
    const ADDR: u16 = 0x00000644;
    const CLASS: u16 = 0x0000c7b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct Av1SetSegmentReadBufOffset {
    pub offset: u32,
}

impl Mthd for Av1SetSegmentReadBufOffset {
    const ADDR: u16 = 0x00000648;
    const CLASS: u16 = 0x0000c7b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct Av1SetSegmentWriteBufOffset {
    pub offset: u32,
}

impl Mthd for Av1SetSegmentWriteBufOffset {
    const ADDR: u16 = 0x0000064C;
    const CLASS: u16 = 0x0000c7b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct Av1SetColMv0ReadBufOffset {
    pub offset: u32,
}

impl Mthd for Av1SetColMv0ReadBufOffset {
    const ADDR: u16 = 0x00000650;
    const CLASS: u16 = 0x0000c7b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct Av1SetColMv1ReadBufOffset {
    pub offset: u32,
}

impl Mthd for Av1SetColMv1ReadBufOffset {
    const ADDR: u16 = 0x00000654;
    const CLASS: u16 = 0x0000c7b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct Av1SetColMv2ReadBufOffset {
    pub offset: u32,
}

impl Mthd for Av1SetColMv2ReadBufOffset {
    const ADDR: u16 = 0x00000658;
    const CLASS: u16 = 0x0000c7b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct Av1SetColMvwriteBufOffset {
    pub offset: u32,
}

impl Mthd for Av1SetColMvwriteBufOffset {
    const ADDR: u16 = 0x0000065C;
    const CLASS: u16 = 0x0000c7b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct Av1SetGlobalModelBufOffset {
    pub offset: u32,
}

impl Mthd for Av1SetGlobalModelBufOffset {
    const ADDR: u16 = 0x00000660;
    const CLASS: u16 = 0x0000c7b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct Av1SetFilmGrainBufOffset {
    pub offset: u32,
}

impl Mthd for Av1SetFilmGrainBufOffset {
    const ADDR: u16 = 0x00000664;
    const CLASS: u16 = 0x0000c7b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct Av1SetTileStreamInfoBufOffset {
    pub offset: u32,
}

impl Mthd for Av1SetTileStreamInfoBufOffset {
    const ADDR: u16 = 0x00000668;
    const CLASS: u16 = 0x0000c7b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct Av1SetSubStreamEntryBufOffset {
    pub offset: u32,
}

impl Mthd for Av1SetSubStreamEntryBufOffset {
    const ADDR: u16 = 0x0000066C;
    const CLASS: u16 = 0x0000c7b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct H264SetScalingListOffset {
    pub offset: u32,
}

impl Mthd for H264SetScalingListOffset {
    const ADDR: u16 = 0x00000680;
    const CLASS: u16 = 0x0000c7b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct H264SetVldhistBufOffset {
    pub offset: u32,
}

impl Mthd for H264SetVldhistBufOffset {
    const ADDR: u16 = 0x00000684;
    const CLASS: u16 = 0x0000c7b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct H264SetEdoboffset0 {
    pub offset: u32,
}

impl Mthd for H264SetEdoboffset0 {
    const ADDR: u16 = 0x00000688;
    const CLASS: u16 = 0x0000c7b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct H264SetEdoboffset1 {
    pub offset: u32,
}

impl Mthd for H264SetEdoboffset1 {
    const ADDR: u16 = 0x0000068C;
    const CLASS: u16 = 0x0000c7b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct H264SetEdoboffset2 {
    pub offset: u32,
}

impl Mthd for H264SetEdoboffset2 {
    const ADDR: u16 = 0x00000690;
    const CLASS: u16 = 0x0000c7b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct H264SetEdoboffset3 {
    pub offset: u32,
}

impl Mthd for H264SetEdoboffset3 {
    const ADDR: u16 = 0x00000694;
    const CLASS: u16 = 0x0000c7b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetCtlCount {
    pub value: u32,
}

impl Mthd for SetCtlCount {
    const ADDR: u16 = 0x00000C10;
    const CLASS: u16 = 0x0000c7b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.value;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetUpperSrc {
    pub offset: u32,
}

impl Mthd for SetUpperSrc {
    const ADDR: u16 = 0x00000C14;
    const CLASS: u16 = 0x0000c7b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;
        assert!(field_u32 < (1 << 8));
        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetLowerSrc {
    pub offset: u32,
}

impl Mthd for SetLowerSrc {
    const ADDR: u16 = 0x00000C18;
    const CLASS: u16 = 0x0000c7b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetUpperDst {
    pub offset: u32,
}

impl Mthd for SetUpperDst {
    const ADDR: u16 = 0x00000C1C;
    const CLASS: u16 = 0x0000c7b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;
        assert!(field_u32 < (1 << 8));
        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetLowerDst {
    pub offset: u32,
}

impl Mthd for SetLowerDst {
    const ADDR: u16 = 0x00000C20;
    const CLASS: u16 = 0x0000c7b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetBlockCount {
    pub value: u32,
}

impl Mthd for SetBlockCount {
    const ADDR: u16 = 0x00000C24;
    const CLASS: u16 = 0x0000c7b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.value;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct PrSetRequestBufOffset {
    pub offset: u32,
}

impl Mthd for PrSetRequestBufOffset {
    const ADDR: u16 = 0x00000D00;
    const CLASS: u16 = 0x0000c7b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct PrSetRequestBufSize {
    pub size: u32,
}

impl Mthd for PrSetRequestBufSize {
    const ADDR: u16 = 0x00000D04;
    const CLASS: u16 = 0x0000c7b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.size;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct PrSetResponseBufOffset {
    pub offset: u32,
}

impl Mthd for PrSetResponseBufOffset {
    const ADDR: u16 = 0x00000D08;
    const CLASS: u16 = 0x0000c7b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct PrSetResponseBufSize {
    pub size: u32,
}

impl Mthd for PrSetResponseBufSize {
    const ADDR: u16 = 0x00000D0C;
    const CLASS: u16 = 0x0000c7b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.size;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct PrSetRequestMessageBufOffset {
    pub offset: u32,
}

impl Mthd for PrSetRequestMessageBufOffset {
    const ADDR: u16 = 0x00000D10;
    const CLASS: u16 = 0x0000c7b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct PrSetResponseMessageBufOffset {
    pub offset: u32,
}

impl Mthd for PrSetResponseMessageBufOffset {
    const ADDR: u16 = 0x00000D14;
    const CLASS: u16 = 0x0000c7b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct PrSetLocalDecryptBufOffset {
    pub offset: u32,
}

impl Mthd for PrSetLocalDecryptBufOffset {
    const ADDR: u16 = 0x00000D18;
    const CLASS: u16 = 0x0000c7b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct PrSetLocalDecryptBufSize {
    pub size: u32,
}

impl Mthd for PrSetLocalDecryptBufSize {
    const ADDR: u16 = 0x00000D1C;
    const CLASS: u16 = 0x0000c7b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.size;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct PrSetContentDecryptInfoBufOffset {
    pub offset: u32,
}

impl Mthd for PrSetContentDecryptInfoBufOffset {
    const ADDR: u16 = 0x00000D20;
    const CLASS: u16 = 0x0000c7b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct PrSetReencryptedBitstreamBufOffset {
    pub offset: u32,
}

impl Mthd for PrSetReencryptedBitstreamBufOffset {
    const ADDR: u16 = 0x00000D24;
    const CLASS: u16 = 0x0000c7b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct DhKeSetChallengeBufOffset {
    pub offset: u32,
}

impl Mthd for DhKeSetChallengeBufOffset {
    const ADDR: u16 = 0x00000E00;
    const CLASS: u16 = 0x0000c7b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct DhKeSetResponseBufOffset {
    pub offset: u32,
}

impl Mthd for DhKeSetResponseBufOffset {
    const ADDR: u16 = 0x00000E04;
    const CLASS: u16 = 0x0000c7b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct PmTriggerEnd {
    pub v: u32,
}

impl Mthd for PmTriggerEnd {
    const ADDR: u16 = 0x00001114;
    const CLASS: u16 = 0x0000c7b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.v;

        val |= field_u32;

        val
    }
}

pub use clc5b0::SetPictureChromaOffset;

pub use clc5b0::SetPictureLumaOffset;
