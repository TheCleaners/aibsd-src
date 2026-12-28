use crate::ArrayMthd;
use crate::Mthd;

use crate::classes::clc7b0::mthd as clc7b0;

// parsed class NVC9B0

pub use clc7b0::Nop;

pub use clc7b0::PmTrigger;

pub use clc7b0::SetApplicationId;
pub use clc7b0::SetApplicationIdId;

pub use clc7b0::SetWatchdogTimer;

pub use clc7b0::SemaphoreA;

pub use clc7b0::SemaphoreB;

pub use clc7b0::SemaphoreC;

pub use clc7b0::CtxSaveArea;

pub use clc7b0::CtxSwitch;
pub use clc7b0::CtxSwitchOp;

pub use clc7b0::SetSemaphorePayloadLower;

pub use clc7b0::SetSemaphorePayloadUpper;

pub use clc7b0::SetMonitoredFenceSignalAddressBaseA;

pub use clc7b0::SetMonitoredFenceSignalAddressBaseB;

pub use clc7b0::Execute;
pub use clc7b0::ExecuteAwaken;
pub use clc7b0::ExecuteNotify;
pub use clc7b0::ExecuteNotifyOn;
pub use clc7b0::ExecutePredication;
pub use clc7b0::ExecutePredicationOp;

pub use clc7b0::SemaphoreD;
pub use clc7b0::SemaphoreDOperation;
pub use clc7b0::SemaphoreDPayloadSize;
pub use clc7b0::SemaphoreDStructureSize;
pub use clc7b0::SemaphoreDTrapType;

pub use clc7b0::SetPredicationOffsetUpper;

pub use clc7b0::SetPredicationOffsetLower;

pub use clc7b0::SetAuxiliaryDataBuffer;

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
    pub hint_dump_en: u32,
    pub reserved: u32,
    pub nvdecsim_skip_scp: u32,
    pub enable_encrypt: u32,
    pub encryptmode: u32,
}

impl Mthd for SetControlParams {
    const ADDR: u16 = 0x00000400;
    const CLASS: u16 = 0x0000c9b0;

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

        let field_u32 = self.hint_dump_en;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 20;

        let field_u32 = self.reserved;
        assert!(field_u32 < (1 << 5));
        val |= field_u32 << 21;

        let field_u32 = self.nvdecsim_skip_scp;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 26;

        let field_u32 = self.enable_encrypt;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 27;

        let field_u32 = self.encryptmode;
        assert!(field_u32 < (1 << 4));
        val |= field_u32 << 28;

        val
    }
}

pub use clc7b0::SetDrvPicSetupOffset;

pub use clc7b0::SetInBufBaseOffset;

pub use clc7b0::SetPictureIndex;

pub use clc7b0::SetSliceOffsetsBufOffset;

pub use clc7b0::SetColocDataOffset;

pub use clc7b0::SetHistoryOffset;

pub use clc7b0::SetDisplayBufSize;

pub use clc7b0::SetHistogramOffset;

pub use clc7b0::SetNvdecStatusOffset;

pub use clc7b0::SetDisplayBufLumaOffset;

pub use clc7b0::SetDisplayBufChromaOffset;

pub use clc7b0::SetPictureLumaOffset0;

pub use clc7b0::SetPictureLumaOffset1;

pub use clc7b0::SetPictureLumaOffset2;

pub use clc7b0::SetPictureLumaOffset3;

pub use clc7b0::SetPictureLumaOffset4;

pub use clc7b0::SetPictureLumaOffset5;

pub use clc7b0::SetPictureLumaOffset6;

pub use clc7b0::SetPictureLumaOffset7;

pub use clc7b0::SetPictureLumaOffset8;

pub use clc7b0::SetPictureLumaOffset9;

pub use clc7b0::SetPictureLumaOffset10;

pub use clc7b0::SetPictureLumaOffset11;

pub use clc7b0::SetPictureLumaOffset12;

pub use clc7b0::SetPictureLumaOffset13;

pub use clc7b0::SetPictureLumaOffset14;

pub use clc7b0::SetPictureLumaOffset15;

pub use clc7b0::SetPictureLumaOffset16;

pub use clc7b0::SetPictureChromaOffset0;

pub use clc7b0::SetPictureChromaOffset1;

pub use clc7b0::SetPictureChromaOffset2;

pub use clc7b0::SetPictureChromaOffset3;

pub use clc7b0::SetPictureChromaOffset4;

pub use clc7b0::SetPictureChromaOffset5;

pub use clc7b0::SetPictureChromaOffset6;

pub use clc7b0::SetPictureChromaOffset7;

pub use clc7b0::SetPictureChromaOffset8;

pub use clc7b0::SetPictureChromaOffset9;

pub use clc7b0::SetPictureChromaOffset10;

pub use clc7b0::SetPictureChromaOffset11;

pub use clc7b0::SetPictureChromaOffset12;

pub use clc7b0::SetPictureChromaOffset13;

pub use clc7b0::SetPictureChromaOffset14;

pub use clc7b0::SetPictureChromaOffset15;

pub use clc7b0::SetPictureChromaOffset16;

pub use clc7b0::SetPicScratchBufOffset;

pub use clc7b0::SetExternalMvbufferOffset;

pub use clc7b0::SetSubSampleMapOffset;

pub use clc7b0::SetSubSampleMapIvOffset;

pub use clc7b0::SetIntraTopBufOffset;

pub use clc7b0::SetTileSizeBufOffset;

pub use clc7b0::SetFilterBufferOffset;

pub use clc7b0::SetCrcStructOffset;

pub use clc7b0::SetPrSsmContentInfoBufOffset;

pub use clc7b0::H264SetMbhistBufOffset;

pub use clc7b0::Vp8SetProbDataOffset;

pub use clc7b0::Vp8SetHeaderPartitionBufBaseOffset;

pub use clc7b0::HevcSetScalingListOffset;

pub use clc7b0::HevcSetTileSizesOffset;

pub use clc7b0::HevcSetFilterBufferOffset;

pub use clc7b0::HevcSetSaoBufferOffset;

pub use clc7b0::HevcSetSliceInfoBufferOffset;

pub use clc7b0::HevcSetSliceGroupIndex;

pub use clc7b0::Vp9SetProbTabBufOffset;

pub use clc7b0::Vp9SetCtxCounterBufOffset;

pub use clc7b0::Vp9SetSegmentReadBufOffset;

pub use clc7b0::Vp9SetSegmentWriteBufOffset;

pub use clc7b0::Vp9SetTileSizeBufOffset;

pub use clc7b0::Vp9SetColMvwriteBufOffset;

pub use clc7b0::Vp9SetColMvreadBufOffset;

pub use clc7b0::Vp9SetFilterBufferOffset;

pub use clc7b0::Vp9ParserSetPicSetupOffset;

pub use clc7b0::Vp9ParserSetPrevPicSetupOffset;

pub use clc7b0::Vp9ParserSetProbTabBufOffset;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct Vp9SetHintDumpBufOffset {
    pub offset: u32,
}

impl Mthd for Vp9SetHintDumpBufOffset {
    const ADDR: u16 = 0x000005EC;
    const CLASS: u16 = 0x0000c9b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;

        val |= field_u32;

        val
    }
}

pub use clc7b0::Pass1SetClearHeaderOffset;

pub use clc7b0::Pass1SetReEncryptOffset;

pub use clc7b0::Pass1SetVp8TokenOffset;

pub use clc7b0::Pass1SetInputDataOffset;

pub use clc7b0::Pass1SetOutputDataSizeOffset;

pub use clc7b0::Av1SetProbTabReadBufOffset;

pub use clc7b0::Av1SetProbTabWriteBufOffset;

pub use clc7b0::Av1SetSegmentReadBufOffset;

pub use clc7b0::Av1SetSegmentWriteBufOffset;

pub use clc7b0::Av1SetColMv0ReadBufOffset;

pub use clc7b0::Av1SetColMv1ReadBufOffset;

pub use clc7b0::Av1SetColMv2ReadBufOffset;

pub use clc7b0::Av1SetColMvwriteBufOffset;

pub use clc7b0::Av1SetGlobalModelBufOffset;

pub use clc7b0::Av1SetFilmGrainBufOffset;

pub use clc7b0::Av1SetTileStreamInfoBufOffset;

pub use clc7b0::Av1SetSubStreamEntryBufOffset;

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct Av1SetHintDumpBufOffset {
    pub offset: u32,
}

impl Mthd for Av1SetHintDumpBufOffset {
    const ADDR: u16 = 0x00000670;
    const CLASS: u16 = 0x0000c9b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;

        val |= field_u32;

        val
    }
}

pub use clc7b0::H264SetScalingListOffset;

pub use clc7b0::H264SetVldhistBufOffset;

pub use clc7b0::H264SetEdoboffset0;

pub use clc7b0::H264SetEdoboffset1;

pub use clc7b0::H264SetEdoboffset2;

pub use clc7b0::H264SetEdoboffset3;

pub use clc7b0::SetCtlCount;

pub use clc7b0::SetUpperSrc;

pub use clc7b0::SetLowerSrc;

pub use clc7b0::SetUpperDst;

pub use clc7b0::SetLowerDst;

pub use clc7b0::SetBlockCount;

pub use clc7b0::PrSetRequestBufOffset;

pub use clc7b0::PrSetRequestBufSize;

pub use clc7b0::PrSetResponseBufOffset;

pub use clc7b0::PrSetResponseBufSize;

pub use clc7b0::PrSetRequestMessageBufOffset;

pub use clc7b0::PrSetResponseMessageBufOffset;

pub use clc7b0::PrSetLocalDecryptBufOffset;

pub use clc7b0::PrSetLocalDecryptBufSize;

pub use clc7b0::PrSetContentDecryptInfoBufOffset;

pub use clc7b0::PrSetReencryptedBitstreamBufOffset;

pub use clc7b0::DhKeSetChallengeBufOffset;

pub use clc7b0::DhKeSetResponseBufOffset;

pub use clc7b0::PmTriggerEnd;

pub use clc7b0::SetPictureChromaOffset;

pub use clc7b0::SetPictureLumaOffset;
