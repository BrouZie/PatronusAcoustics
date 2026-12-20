#ifndef PACKET_H
#define PACKET_H

// TODO: Move the packet header/restructure elsewhere etc. This is
// just a temporary solution - I think atleast.

#include "types.h"

#include <stdint.h>

#define PACKED __attribute__((packed))

#define MAGIC 0xDEADBEA7

typedef struct PACKED
{
    uint32_t  magic;
    uint32_t  seq;
#define X86_DEBUG // TODO: Change macro name - potentially tie it to "x86 as orchestrator builds"
#ifdef X86_DEBUG
    AudioFrame frame;
#endif
    float32_t mel[MEL_BAND_COUNT];
    float32_t azimuth;
    float32_t elevation;
} Full_Packet;

// NOTE: The packet size should not exceed 13 421 bytes (at a baudrate of 4194304)
// Baudrate / frame rate = max transfer per frame
_Static_assert(sizeof(Full_Packet) <= 13421, "Size of Full_Packet might be too large for baudrate (4194304)");

#endif // PACKET_H
