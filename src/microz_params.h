// microz_params.h - Microz parameter list. SPDX-License-Identifier: MIT
//
// Order: output level, the ten sliders of the face in panel order, Engage (the footswitch), our own controls, then the
// eight BENT controls. PARAMETER ORDER IS FROZEN once released: only ever append.
#pragma once

namespace mcr {

enum P
{
    kLevel,                                                              // parameter 0: harmless output volume
    kTrigger, kSub, kGuitar, kOctave, kSquare, kAttack, kReso, kStart, kStop, kRate,   // the face, left to right
    kEngage,                                                             // the footswitch
    kVoicing, kGain, kTracking, kRetrig, kDry, kWidth, kCurve,          // ours (Gain is the trimmer inside)
    kBStarve, kBDivide, kBLeak, kBFinger, kBBleed, kBCold, kBDiode, kBend,   // BENT, all inert while Bend is Off
    kNumParams
};

}  // namespace mcr
