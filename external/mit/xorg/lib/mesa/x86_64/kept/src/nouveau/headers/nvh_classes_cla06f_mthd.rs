use crate::ArrayMthd;
use crate::Mthd;

use crate::classes::cl906f::mthd as cl906f;

// parsed class NVA06F

pub use cl906f::SetObject;
pub use cl906f::SetObjectEngine;

pub use cl906f::Illegal;

pub use cl906f::Nop;

pub use cl906f::Semaphorea;

pub use cl906f::Semaphoreb;

pub use cl906f::Semaphorec;

pub use cl906f::Semaphored;
pub use cl906f::SemaphoredAcquireSwitch;
pub use cl906f::SemaphoredOperation;
pub use cl906f::SemaphoredReleaseSize;
pub use cl906f::SemaphoredReleaseWfi;

pub use cl906f::NonStallInterrupt;

pub use cl906f::FbFlush;

pub use cl906f::MemOpA;
pub use cl906f::MemOpATlbInvalidateTarget;

pub use cl906f::MemOpB;
pub use cl906f::MemOpBMmuTlbInvalidateGpc;
pub use cl906f::MemOpBMmuTlbInvalidatePdb;
pub use cl906f::MemOpBOperation;

pub use cl906f::SetReference;

pub use cl906f::CrcCheck;

pub use cl906f::Yield;
pub use cl906f::YieldOp;
