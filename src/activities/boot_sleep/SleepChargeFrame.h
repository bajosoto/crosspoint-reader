#pragma once
#include <BoardConfig.h>
#include <GfxRenderer.h>

#include <cstdint>

// A clean copy of the sleep image, so a battery badge can be added while the
// reader charges and removed when the charger is unplugged. The copy is also
// kept on the SD card, because deep sleep loses it.
namespace sleepcharge {
enum class GrayPlane : uint8_t { Lsb, Msb };

#if FREEINK_DEVICE_X4PRO
// Allocates the copy (three frames of PSRAM) when the setting is on.
void begin(const GfxRenderer& renderer);
// Copies the framebuffer. A new base discards planes recorded earlier.
void recordBase(const GfxRenderer& renderer);
void recordPlane(const GfxRenderer& renderer, GrayPlane plane);

// Stores the copy on the card, or removes an old one when there is none.
void save();
// True when a saved image exists, so waking for the charger can show something.
bool saved();
// Reads the saved image. A damaged file is removed.
bool load(GfxRenderer& renderer);
bool ready();

// Repaints the whole sleep image, with a badge unless percent is negative.
void paint(GfxRenderer& renderer, int percent);
#else
inline void begin(const GfxRenderer&) {}
inline void recordBase(const GfxRenderer&) {}
inline void recordPlane(const GfxRenderer&, GrayPlane) {}
#endif
}  // namespace sleepcharge
