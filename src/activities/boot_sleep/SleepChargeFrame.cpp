#include "SleepChargeFrame.h"

#if FREEINK_DEVICE_X4PRO

#include <HalDisplay.h>
#include <HalStorage.h>
#include <Logging.h>
#include <Memory.h>
#include <esp_heap_caps.h>

#include <bit>
#include <cstdio>
#include <cstring>

#include "CrossPointSettings.h"
#include "fontIds.h"

namespace sleepcharge {
namespace {
constexpr char FRAME_FILE[] = "/.crosspoint/sleep_charge.bin";
constexpr char FRAME_TMP_FILE[] = "/.crosspoint/sleep_charge.tmp";
constexpr uint32_t FRAME_MAGIC = 0x31464353;  // "SCF1"
constexpr uint8_t LSB_RECORDED = 1;
constexpr uint8_t MSB_RECORDED = 2;
constexpr uint8_t ALL_PLANES = LSB_RECORDED | MSB_RECORDED;

struct Header {
  uint32_t magic = FRAME_MAGIC;
  uint32_t planeBytes = 0;
  uint8_t planes = 0;  // LSB_RECORDED | MSB_RECORDED
  uint8_t absolute = 0;
  uint8_t inverted = 0;
  uint8_t orientation = 0;
};

Header header;
uint8_t* frames = nullptr;  // base, LSB, MSB
bool hasBase = false;

bool allocate(const GfxRenderer& renderer) {
  header = Header{};
  header.planeBytes = renderer.getBufferSize();
  hasBase = false;
  if (!frames) frames = static_cast<uint8_t*>(heap_caps_malloc(header.planeBytes * 3, MALLOC_CAP_SPIRAM));
  if (!frames) LOG_ERR("SLP", "OOM: charging sleep frame");
  return frames != nullptr;
}

bool isGray() { return header.planes == ALL_PLANES; }
size_t storedBytes() { return header.planeBytes * (isGray() ? 3 : 1); }

HalDisplay::GrayscaleMode absoluteMode(const GfxRenderer& renderer) {
  return renderer.grayscaleCapabilities(HalDisplay::GrayscaleMode::Direct).supported()
             ? HalDisplay::GrayscaleMode::Direct
             : HalDisplay::GrayscaleMode::Absolute;
}

constexpr int BADGE_FONT = NOTOSANS_18_FONT_ID;
constexpr int ICON_WIDTH = 46;
constexpr int ICON_HEIGHT = 26;
constexpr int ICON_TIP = 4;
constexpr int ICON_GAP = 12;
constexpr int BADGE_MARGIN = 24;

struct Badge {
  char text[8];
  int x, y, width, height;
  bool black;
};

Badge layoutBadge(const GfxRenderer& renderer, const int percent) {
  Badge badge{};
  snprintf(badge.text, sizeof(badge.text), "%d%%", percent);
  int top, right, bottom, left;
  renderer.getOrientedViewableTRBL(&top, &right, &bottom, &left);
  badge.width = ICON_WIDTH + ICON_GAP + renderer.getTextWidth(BADGE_FONT, badge.text, EpdFontFamily::BOLD);
  badge.height = ICON_HEIGHT;
  badge.x = (renderer.getScreenWidth() - badge.width) / 2;
  badge.y = renderer.getScreenHeight() - bottom - BADGE_MARGIN - badge.height;
  return badge;
}

// Black on a light image, white on a dark one.
bool needsBlackInk(const GfxRenderer& renderer, const Badge& badge) {
  // In absolute gray images the MSB plane alone separates light tones from dark ones.
  const int plane = isGray() && header.absolute ? 2 : 0;
  memcpy(renderer.getFrameBuffer(), frames + plane * header.planeBytes, header.planeBytes);
  const size_t bytes = renderer.getRegionByteSize(badge.x, badge.y, badge.width, badge.height);
  auto region = makeUniqueNoThrow<uint8_t[]>(bytes);
  if (!region ||
      !renderer.copyRegionToBuffer(badge.x, badge.y, badge.width, badge.height, region.get(), bytes)) {
    return false;
  }
  size_t lightPixels = 0;
  for (size_t i = 0; i < bytes; ++i) lightPixels += std::popcount(region[i]);
  return lightPixels * 2 > bytes * 8;
}

// maskOnly clears the badge's pixels in an overlay gray plane: a zero bit keeps the B/W base.
void drawBadge(const GfxRenderer& renderer, const Badge& badge, const bool maskOnly) {
  const bool ink = maskOnly || badge.black;
  const bool cutout = maskOnly || !badge.black;
  const int x = badge.x;
  const int y = badge.y;
  constexpr int BODY_WIDTH = ICON_WIDTH - ICON_TIP - 2;
  renderer.fillRoundedRect(x, y, BODY_WIDTH, ICON_HEIGHT, 6, ink ? Color::Black : Color::White);
  renderer.fillRect(x + BODY_WIDTH + 2, y + 8, ICON_TIP, ICON_HEIGHT - 16, ink);
  const int boltX[] = {x + 23, x + 11, x + 19, x + 17, x + 29, x + 21};
  const int boltY[] = {y + 3, y + 15, y + 15, y + 23, y + 11, y + 11};
  renderer.fillPolygon(boltX, boltY, 6, cutout);

  int textY = y;
  const auto font = renderer.getFontMap().find(BADGE_FONT);
  if (font != renderer.getFontMap().end()) {
    // Center the digits themselves on the icon, not the taller text line.
    if (const auto glyph = font->second.getGlyph('0', EpdFontFamily::BOLD)) {
      const int inkTop = renderer.getFontAscenderSize(BADGE_FONT) - static_cast<int>(glyph->top);
      textY = y + (ICON_HEIGHT - static_cast<int>(glyph->height)) / 2 - inkTop;
    }
  }
  renderer.drawText(BADGE_FONT, x + ICON_WIDTH + ICON_GAP, textY, badge.text, ink, EpdFontFamily::BOLD);
}

void prepareFrame(const GfxRenderer& renderer, const int index, const Badge* badge) {
  memcpy(renderer.getFrameBuffer(), frames + index * header.planeBytes, header.planeBytes);
  if (badge) drawBadge(renderer, *badge, index > 0 && !header.absolute);
}
}  // namespace

void begin(const GfxRenderer& renderer) {
  hasBase = false;
  if (SETTINGS.sleepScreenBattery) allocate(renderer);
}

void recordBase(const GfxRenderer& renderer) {
  if (!frames) return;
  memcpy(frames, renderer.getFrameBuffer(), header.planeBytes);
  header.planes = 0;
  header.inverted = display.isInverted();
  header.orientation = static_cast<uint8_t>(renderer.getOrientation());
  hasBase = true;
}

void recordPlane(const GfxRenderer& renderer, const GrayPlane plane) {
  if (!frames) return;
  const bool lsb = plane == GrayPlane::Lsb;
  memcpy(frames + header.planeBytes * (lsb ? 1 : 2), renderer.getFrameBuffer(), header.planeBytes);
  header.planes |= lsb ? LSB_RECORDED : MSB_RECORDED;
  header.absolute = renderer.grayPlanesAreAbsolute();
}

bool ready() { return frames && hasBase; }

void save() {
  if (saved()) Storage.remove(FRAME_FILE);
  if (!ready()) return;
  HalFile file;
  bool ok = Storage.openFileForWrite("SLP", FRAME_TMP_FILE, file) &&
            file.write(&header, sizeof(header)) == sizeof(header) && file.write(frames, storedBytes()) == storedBytes();
  if (file.isOpen()) ok = file.close() && ok;
  ok = ok && Storage.rename(FRAME_TMP_FILE, FRAME_FILE);
  if (!ok) {
    LOG_ERR("SLP", "Could not save the charging sleep frame");
    Storage.remove(FRAME_TMP_FILE);
  }
}

bool saved() { return Storage.exists(FRAME_FILE); }

bool load(GfxRenderer& renderer) {
  if (!allocate(renderer)) return false;
  const uint32_t planeBytes = header.planeBytes;
  HalFile file;
  if (!Storage.openFileForRead("SLP", FRAME_FILE, file)) return false;
  hasBase = file.read(&header, sizeof(header)) == static_cast<int>(sizeof(header)) && header.magic == FRAME_MAGIC &&
            header.planeBytes == planeBytes && header.orientation <= GfxRenderer::LandscapeCounterClockwise &&
            file.read(frames, storedBytes()) == static_cast<int>(storedBytes());
  file.close();
  if (!hasBase) {
    LOG_ERR("SLP", "Damaged charging sleep frame");
    Storage.remove(FRAME_FILE);
    return false;
  }
  display.setInverted(header.inverted);
  renderer.setOrientation(static_cast<GfxRenderer::Orientation>(header.orientation));
  return true;
}

void paint(GfxRenderer& renderer, const int percent) {
  if (!ready()) return;
  renderer.setOrientation(static_cast<GfxRenderer::Orientation>(header.orientation));
  Badge layout;
  const Badge* badge = nullptr;
  if (percent >= 0) {
    layout = layoutBadge(renderer, percent);
    layout.black = needsBlackInk(renderer, layout);
    badge = &layout;
  }
  prepareFrame(renderer, 0, badge);

  const auto mode = absoluteMode(renderer);
  if (!isGray() || (header.absolute && !renderer.grayscaleCapabilities(mode).supported())) {
    renderer.displayBuffer(HalDisplay::HALF_REFRESH);
    return;
  }
  if (!header.absolute) {
    renderer.displayGrayscaleBase(HalDisplay::HALF_REFRESH);
  } else if (!renderer.displayGrayscaleBase(mode)) {
    return;
  }
  prepareFrame(renderer, 1, badge);
  renderer.copyGrayscaleLsbBuffers();
  prepareFrame(renderer, 2, badge);
  renderer.copyGrayscaleMsbBuffers();
  renderer.displayGrayBuffer();
  if (!header.absolute) {
    prepareFrame(renderer, 0, badge);
    renderer.cleanupGrayscaleWithFrameBuffer();
  }
}
}  // namespace sleepcharge

#endif
