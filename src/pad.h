// Xbox 360 pad <-> GPC I/O conversion. Portable so it can be tested off-console.
#pragma once
#include "gpc.h"

namespace gpc {

struct Pad {
    unsigned short buttons;     // XINPUT wButtons
    unsigned char lt, rt;       // 0..255
    short lx, ly, rx, ry;       // -32768..32767, up = positive
};

// GPC index -> XINPUT button bit (0 = not a digital button)
static const unsigned short kButtonBit[21] = {
    0x0400, 0x0020, 0x0010, 0x0200, 0, 0x0080, 0x0100, 0, 0x0040, 0, 0, 0, 0,
    0x0001, 0x0002, 0x0004, 0x0008, 0x8000, 0x2000, 0x1000, 0x4000
};

inline int AxisToGpc(int v) { int r = v * 100 / 32767; return r < -100 ? -100 : r; }
inline short GpcToAxis(int v) { int r = v * 32767 / 100; return (short)(r > 32767 ? 32767 : r < -32768 ? -32768 : r); }

inline void PadToIo(const Pad& p, int* io) {
    for (int i = 0; i < IO_COUNT; i++) io[i] = 0;
    for (int b = 0; b < 21; b++) if (kButtonBit[b] && (p.buttons & kButtonBit[b])) io[b] = 100;
    io[4] = p.rt * 100 / 255;
    io[7] = p.lt * 100 / 255;
    io[9] = AxisToGpc(p.rx);
    io[10] = -AxisToGpc(p.ry);   // GPC: up is negative
    io[11] = AxisToGpc(p.lx);
    io[12] = -AxisToGpc(p.ly);
}

// Writes script output back onto the pad. Anything the script left equal to its
// input keeps the raw value, so untouched sticks/triggers lose no precision.
inline void IoToPad(const int* scriptIn, const int* scriptOut, Pad& p) {
    for (int b = 0; b < 21; b++) {
        if (!kButtonBit[b] || scriptOut[b] == scriptIn[b]) continue;
        if (scriptOut[b] != 0) p.buttons |= kButtonBit[b]; else p.buttons &= (unsigned short)~kButtonBit[b];
    }
    if (scriptOut[4] != scriptIn[4]) { int v = scriptOut[4] < 0 ? 0 : scriptOut[4]; p.rt = (unsigned char)(v * 255 / 100); }
    if (scriptOut[7] != scriptIn[7]) { int v = scriptOut[7] < 0 ? 0 : scriptOut[7]; p.lt = (unsigned char)(v * 255 / 100); }
    if (scriptOut[9] != scriptIn[9]) p.rx = GpcToAxis(scriptOut[9]);
    if (scriptOut[10] != scriptIn[10]) p.ry = GpcToAxis(-scriptOut[10]);
    if (scriptOut[11] != scriptIn[11]) p.lx = GpcToAxis(scriptOut[11]);
    if (scriptOut[12] != scriptIn[12]) p.ly = GpcToAxis(-scriptOut[12]);
}

} // namespace gpc
