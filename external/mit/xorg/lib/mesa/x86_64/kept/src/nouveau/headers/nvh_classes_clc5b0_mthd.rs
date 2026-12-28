use crate::ArrayMthd;
use crate::Mthd;

// parsed class NVC5B0

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct Nop {
    pub parameter: u32,
}

impl Mthd for Nop {
    const ADDR: u16 = 0x00000100;
    const CLASS: u16 = 0x0000c5b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.parameter;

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
    Hevc = 0x00000007,
    Vp9 = 0x00000009,
    HevcParser = 0x0000000c,
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetApplicationId {
    pub id: SetApplicationIdId,
}

impl Mthd for SetApplicationId {
    const ADDR: u16 = 0x00000200;
    const CLASS: u16 = 0x0000c5b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.id as u32;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetWatchdogTimer {
    pub timer: u32,
}

impl Mthd for SetWatchdogTimer {
    const ADDR: u16 = 0x00000204;
    const CLASS: u16 = 0x0000c5b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.timer;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SemaphoreA {
    pub upper: u32,
}

impl Mthd for SemaphoreA {
    const ADDR: u16 = 0x00000240;
    const CLASS: u16 = 0x0000c5b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.upper;
        assert!(field_u32 < (1 << 8));
        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SemaphoreB {
    pub lower: u32,
}

impl Mthd for SemaphoreB {
    const ADDR: u16 = 0x00000244;
    const CLASS: u16 = 0x0000c5b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.lower;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SemaphoreC {
    pub payload: u32,
}

impl Mthd for SemaphoreC {
    const ADDR: u16 = 0x00000248;
    const CLASS: u16 = 0x0000c5b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.payload;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct CtxSaveArea {
    pub offset: u32,
}

impl Mthd for CtxSaveArea {
    const ADDR: u16 = 0x0000024C;
    const CLASS: u16 = 0x0000c5b0;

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
pub enum CtxSwitchOp {
    CtxUpdate = 0x00000000,
    CtxSave = 0x00000001,
    CtxRestore = 0x00000002,
    CtxForcerestore = 0x00000003,
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct CtxSwitch {
    pub op: CtxSwitchOp,
    pub ctxid_valid: bool,
    pub reserved0: u32,
    pub ctx_id: u32,
    pub reserved1: u32,
}

impl Mthd for CtxSwitch {
    const ADDR: u16 = 0x00000250;
    const CLASS: u16 = 0x0000c5b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.op as u32;
        assert!(field_u32 < (1 << 2));
        val |= field_u32;

        let field_u32 = self.ctxid_valid as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 2;

        let field_u32 = self.reserved0;
        assert!(field_u32 < (1 << 5));
        val |= field_u32 << 3;

        let field_u32 = self.ctx_id;
        assert!(field_u32 < (1 << 16));
        val |= field_u32 << 8;

        let field_u32 = self.reserved1;
        assert!(field_u32 < (1 << 8));
        val |= field_u32 << 24;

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
pub enum ExecuteAwaken {
    Disable = 0x00000000,
    Enable = 0x00000001,
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct Execute {
    pub notify: ExecuteNotify,
    pub notify_on: ExecuteNotifyOn,
    pub awaken: ExecuteAwaken,
}

impl Mthd for Execute {
    const ADDR: u16 = 0x00000300;
    const CLASS: u16 = 0x0000c5b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.notify as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32;

        let field_u32 = self.notify_on as u32;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 1;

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
}
#[repr(u16)]
#[derive(Copy, Clone, Debug, PartialEq)]
pub enum SemaphoreDOperation {
    Release = 0x00000000,
    Reserved0 = 0x00000001,
    Reserved1 = 0x00000002,
    Trap = 0x00000003,
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SemaphoreD {
    pub structure_size: SemaphoreDStructureSize,
    pub awaken_enable: bool,
    pub operation: SemaphoreDOperation,
    pub flush_disable: bool,
}

impl Mthd for SemaphoreD {
    const ADDR: u16 = 0x00000304;
    const CLASS: u16 = 0x0000c5b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.structure_size as u32;
        assert!(field_u32 < (1 << 1));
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
    pub all_intra_frame: u32,
    pub reserved: u32,
}

impl Mthd for SetControlParams {
    const ADDR: u16 = 0x00000400;
    const CLASS: u16 = 0x0000c5b0;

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

        let field_u32 = self.all_intra_frame;
        assert!(field_u32 < (1 << 1));
        val |= field_u32 << 17;

        let field_u32 = self.reserved;
        assert!(field_u32 < (1 << 14));
        val |= field_u32 << 18;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetDrvPicSetupOffset {
    pub offset: u32,
}

impl Mthd for SetDrvPicSetupOffset {
    const ADDR: u16 = 0x00000404;
    const CLASS: u16 = 0x0000c5b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetInBufBaseOffset {
    pub offset: u32,
}

impl Mthd for SetInBufBaseOffset {
    const ADDR: u16 = 0x00000408;
    const CLASS: u16 = 0x0000c5b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetPictureIndex {
    pub index: u32,
}

impl Mthd for SetPictureIndex {
    const ADDR: u16 = 0x0000040C;
    const CLASS: u16 = 0x0000c5b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.index;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetSliceOffsetsBufOffset {
    pub offset: u32,
}

impl Mthd for SetSliceOffsetsBufOffset {
    const ADDR: u16 = 0x00000410;
    const CLASS: u16 = 0x0000c5b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetColocDataOffset {
    pub offset: u32,
}

impl Mthd for SetColocDataOffset {
    const ADDR: u16 = 0x00000414;
    const CLASS: u16 = 0x0000c5b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetHistoryOffset {
    pub offset: u32,
}

impl Mthd for SetHistoryOffset {
    const ADDR: u16 = 0x00000418;
    const CLASS: u16 = 0x0000c5b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetDisplayBufSize {
    pub size: u32,
}

impl Mthd for SetDisplayBufSize {
    const ADDR: u16 = 0x0000041C;
    const CLASS: u16 = 0x0000c5b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.size;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetHistogramOffset {
    pub offset: u32,
}

impl Mthd for SetHistogramOffset {
    const ADDR: u16 = 0x00000420;
    const CLASS: u16 = 0x0000c5b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetNvdecStatusOffset {
    pub offset: u32,
}

impl Mthd for SetNvdecStatusOffset {
    const ADDR: u16 = 0x00000424;
    const CLASS: u16 = 0x0000c5b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetDisplayBufLumaOffset {
    pub offset: u32,
}

impl Mthd for SetDisplayBufLumaOffset {
    const ADDR: u16 = 0x00000428;
    const CLASS: u16 = 0x0000c5b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetDisplayBufChromaOffset {
    pub offset: u32,
}

impl Mthd for SetDisplayBufChromaOffset {
    const ADDR: u16 = 0x0000042C;
    const CLASS: u16 = 0x0000c5b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetPictureLumaOffset0 {
    pub offset: u32,
}

impl Mthd for SetPictureLumaOffset0 {
    const ADDR: u16 = 0x00000430;
    const CLASS: u16 = 0x0000c5b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetPictureLumaOffset1 {
    pub offset: u32,
}

impl Mthd for SetPictureLumaOffset1 {
    const ADDR: u16 = 0x00000434;
    const CLASS: u16 = 0x0000c5b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetPictureLumaOffset2 {
    pub offset: u32,
}

impl Mthd for SetPictureLumaOffset2 {
    const ADDR: u16 = 0x00000438;
    const CLASS: u16 = 0x0000c5b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetPictureLumaOffset3 {
    pub offset: u32,
}

impl Mthd for SetPictureLumaOffset3 {
    const ADDR: u16 = 0x0000043C;
    const CLASS: u16 = 0x0000c5b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetPictureLumaOffset4 {
    pub offset: u32,
}

impl Mthd for SetPictureLumaOffset4 {
    const ADDR: u16 = 0x00000440;
    const CLASS: u16 = 0x0000c5b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetPictureLumaOffset5 {
    pub offset: u32,
}

impl Mthd for SetPictureLumaOffset5 {
    const ADDR: u16 = 0x00000444;
    const CLASS: u16 = 0x0000c5b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetPictureLumaOffset6 {
    pub offset: u32,
}

impl Mthd for SetPictureLumaOffset6 {
    const ADDR: u16 = 0x00000448;
    const CLASS: u16 = 0x0000c5b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetPictureLumaOffset7 {
    pub offset: u32,
}

impl Mthd for SetPictureLumaOffset7 {
    const ADDR: u16 = 0x0000044C;
    const CLASS: u16 = 0x0000c5b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetPictureLumaOffset8 {
    pub offset: u32,
}

impl Mthd for SetPictureLumaOffset8 {
    const ADDR: u16 = 0x00000450;
    const CLASS: u16 = 0x0000c5b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetPictureLumaOffset9 {
    pub offset: u32,
}

impl Mthd for SetPictureLumaOffset9 {
    const ADDR: u16 = 0x00000454;
    const CLASS: u16 = 0x0000c5b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetPictureLumaOffset10 {
    pub offset: u32,
}

impl Mthd for SetPictureLumaOffset10 {
    const ADDR: u16 = 0x00000458;
    const CLASS: u16 = 0x0000c5b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetPictureLumaOffset11 {
    pub offset: u32,
}

impl Mthd for SetPictureLumaOffset11 {
    const ADDR: u16 = 0x0000045C;
    const CLASS: u16 = 0x0000c5b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetPictureLumaOffset12 {
    pub offset: u32,
}

impl Mthd for SetPictureLumaOffset12 {
    const ADDR: u16 = 0x00000460;
    const CLASS: u16 = 0x0000c5b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetPictureLumaOffset13 {
    pub offset: u32,
}

impl Mthd for SetPictureLumaOffset13 {
    const ADDR: u16 = 0x00000464;
    const CLASS: u16 = 0x0000c5b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetPictureLumaOffset14 {
    pub offset: u32,
}

impl Mthd for SetPictureLumaOffset14 {
    const ADDR: u16 = 0x00000468;
    const CLASS: u16 = 0x0000c5b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetPictureLumaOffset15 {
    pub offset: u32,
}

impl Mthd for SetPictureLumaOffset15 {
    const ADDR: u16 = 0x0000046C;
    const CLASS: u16 = 0x0000c5b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetPictureLumaOffset16 {
    pub offset: u32,
}

impl Mthd for SetPictureLumaOffset16 {
    const ADDR: u16 = 0x00000470;
    const CLASS: u16 = 0x0000c5b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetPictureChromaOffset0 {
    pub offset: u32,
}

impl Mthd for SetPictureChromaOffset0 {
    const ADDR: u16 = 0x00000474;
    const CLASS: u16 = 0x0000c5b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetPictureChromaOffset1 {
    pub offset: u32,
}

impl Mthd for SetPictureChromaOffset1 {
    const ADDR: u16 = 0x00000478;
    const CLASS: u16 = 0x0000c5b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetPictureChromaOffset2 {
    pub offset: u32,
}

impl Mthd for SetPictureChromaOffset2 {
    const ADDR: u16 = 0x0000047C;
    const CLASS: u16 = 0x0000c5b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetPictureChromaOffset3 {
    pub offset: u32,
}

impl Mthd for SetPictureChromaOffset3 {
    const ADDR: u16 = 0x00000480;
    const CLASS: u16 = 0x0000c5b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetPictureChromaOffset4 {
    pub offset: u32,
}

impl Mthd for SetPictureChromaOffset4 {
    const ADDR: u16 = 0x00000484;
    const CLASS: u16 = 0x0000c5b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetPictureChromaOffset5 {
    pub offset: u32,
}

impl Mthd for SetPictureChromaOffset5 {
    const ADDR: u16 = 0x00000488;
    const CLASS: u16 = 0x0000c5b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetPictureChromaOffset6 {
    pub offset: u32,
}

impl Mthd for SetPictureChromaOffset6 {
    const ADDR: u16 = 0x0000048C;
    const CLASS: u16 = 0x0000c5b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetPictureChromaOffset7 {
    pub offset: u32,
}

impl Mthd for SetPictureChromaOffset7 {
    const ADDR: u16 = 0x00000490;
    const CLASS: u16 = 0x0000c5b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetPictureChromaOffset8 {
    pub offset: u32,
}

impl Mthd for SetPictureChromaOffset8 {
    const ADDR: u16 = 0x00000494;
    const CLASS: u16 = 0x0000c5b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetPictureChromaOffset9 {
    pub offset: u32,
}

impl Mthd for SetPictureChromaOffset9 {
    const ADDR: u16 = 0x00000498;
    const CLASS: u16 = 0x0000c5b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetPictureChromaOffset10 {
    pub offset: u32,
}

impl Mthd for SetPictureChromaOffset10 {
    const ADDR: u16 = 0x0000049C;
    const CLASS: u16 = 0x0000c5b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetPictureChromaOffset11 {
    pub offset: u32,
}

impl Mthd for SetPictureChromaOffset11 {
    const ADDR: u16 = 0x000004A0;
    const CLASS: u16 = 0x0000c5b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetPictureChromaOffset12 {
    pub offset: u32,
}

impl Mthd for SetPictureChromaOffset12 {
    const ADDR: u16 = 0x000004A4;
    const CLASS: u16 = 0x0000c5b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetPictureChromaOffset13 {
    pub offset: u32,
}

impl Mthd for SetPictureChromaOffset13 {
    const ADDR: u16 = 0x000004A8;
    const CLASS: u16 = 0x0000c5b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetPictureChromaOffset14 {
    pub offset: u32,
}

impl Mthd for SetPictureChromaOffset14 {
    const ADDR: u16 = 0x000004AC;
    const CLASS: u16 = 0x0000c5b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetPictureChromaOffset15 {
    pub offset: u32,
}

impl Mthd for SetPictureChromaOffset15 {
    const ADDR: u16 = 0x000004B0;
    const CLASS: u16 = 0x0000c5b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetPictureChromaOffset16 {
    pub offset: u32,
}

impl Mthd for SetPictureChromaOffset16 {
    const ADDR: u16 = 0x000004B4;
    const CLASS: u16 = 0x0000c5b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetPicScratchBufOffset {
    pub offset: u32,
}

impl Mthd for SetPicScratchBufOffset {
    const ADDR: u16 = 0x000004B8;
    const CLASS: u16 = 0x0000c5b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetExternalMvbufferOffset {
    pub offset: u32,
}

impl Mthd for SetExternalMvbufferOffset {
    const ADDR: u16 = 0x000004BC;
    const CLASS: u16 = 0x0000c5b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct H264SetMbhistBufOffset {
    pub offset: u32,
}

impl Mthd for H264SetMbhistBufOffset {
    const ADDR: u16 = 0x00000500;
    const CLASS: u16 = 0x0000c5b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct Vp8SetProbDataOffset {
    pub offset: u32,
}

impl Mthd for Vp8SetProbDataOffset {
    const ADDR: u16 = 0x00000540;
    const CLASS: u16 = 0x0000c5b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct Vp8SetHeaderPartitionBufBaseOffset {
    pub offset: u32,
}

impl Mthd for Vp8SetHeaderPartitionBufBaseOffset {
    const ADDR: u16 = 0x00000544;
    const CLASS: u16 = 0x0000c5b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct HevcSetScalingListOffset {
    pub offset: u32,
}

impl Mthd for HevcSetScalingListOffset {
    const ADDR: u16 = 0x00000580;
    const CLASS: u16 = 0x0000c5b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct HevcSetTileSizesOffset {
    pub offset: u32,
}

impl Mthd for HevcSetTileSizesOffset {
    const ADDR: u16 = 0x00000584;
    const CLASS: u16 = 0x0000c5b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct HevcSetFilterBufferOffset {
    pub offset: u32,
}

impl Mthd for HevcSetFilterBufferOffset {
    const ADDR: u16 = 0x00000588;
    const CLASS: u16 = 0x0000c5b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct HevcSetSaoBufferOffset {
    pub offset: u32,
}

impl Mthd for HevcSetSaoBufferOffset {
    const ADDR: u16 = 0x0000058C;
    const CLASS: u16 = 0x0000c5b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct HevcSetSliceInfoBufferOffset {
    pub offset: u32,
}

impl Mthd for HevcSetSliceInfoBufferOffset {
    const ADDR: u16 = 0x00000590;
    const CLASS: u16 = 0x0000c5b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct HevcSetSliceGroupIndex {
    pub offset: u32,
}

impl Mthd for HevcSetSliceGroupIndex {
    const ADDR: u16 = 0x00000594;
    const CLASS: u16 = 0x0000c5b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct Vp9SetProbTabBufOffset {
    pub offset: u32,
}

impl Mthd for Vp9SetProbTabBufOffset {
    const ADDR: u16 = 0x000005C0;
    const CLASS: u16 = 0x0000c5b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct Vp9SetCtxCounterBufOffset {
    pub offset: u32,
}

impl Mthd for Vp9SetCtxCounterBufOffset {
    const ADDR: u16 = 0x000005C4;
    const CLASS: u16 = 0x0000c5b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct Vp9SetSegmentReadBufOffset {
    pub offset: u32,
}

impl Mthd for Vp9SetSegmentReadBufOffset {
    const ADDR: u16 = 0x000005C8;
    const CLASS: u16 = 0x0000c5b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct Vp9SetSegmentWriteBufOffset {
    pub offset: u32,
}

impl Mthd for Vp9SetSegmentWriteBufOffset {
    const ADDR: u16 = 0x000005CC;
    const CLASS: u16 = 0x0000c5b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct Vp9SetTileSizeBufOffset {
    pub offset: u32,
}

impl Mthd for Vp9SetTileSizeBufOffset {
    const ADDR: u16 = 0x000005D0;
    const CLASS: u16 = 0x0000c5b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct Vp9SetColMvwriteBufOffset {
    pub offset: u32,
}

impl Mthd for Vp9SetColMvwriteBufOffset {
    const ADDR: u16 = 0x000005D4;
    const CLASS: u16 = 0x0000c5b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct Vp9SetColMvreadBufOffset {
    pub offset: u32,
}

impl Mthd for Vp9SetColMvreadBufOffset {
    const ADDR: u16 = 0x000005D8;
    const CLASS: u16 = 0x0000c5b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct Vp9SetFilterBufferOffset {
    pub offset: u32,
}

impl Mthd for Vp9SetFilterBufferOffset {
    const ADDR: u16 = 0x000005DC;
    const CLASS: u16 = 0x0000c5b0;

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetPictureChromaOffset {
    pub offset: u32,
}

impl ArrayMthd for SetPictureChromaOffset {
    const CLASS: u16 = 0x0000c5b0;

    fn addr(i: usize) -> u16 {
        (0x00000474 + i * 4).try_into().unwrap()
    }

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;

        val |= field_u32;

        val
    }
}

#[derive(Copy, Clone, Debug, PartialEq)]
pub struct SetPictureLumaOffset {
    pub offset: u32,
}

impl ArrayMthd for SetPictureLumaOffset {
    const CLASS: u16 = 0x0000c5b0;

    fn addr(i: usize) -> u16 {
        (0x00000430 + i * 4).try_into().unwrap()
    }

    #[inline]
    fn to_bits(self) -> u32 {
        let mut val = 0;

        let field_u32 = self.offset;

        val |= field_u32;

        val
    }
}
