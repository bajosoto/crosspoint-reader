#include "SleepChargeFrame.h"

#if FREEINK_DEVICE_X4PRO

#include <HalDisplay.h>
#include <HalStorage.h>
#include <Logging.h>
#include <esp_heap_caps.h>

#include <algorithm>
#include <cstdio>
#include <cstring>

#include "CrossPointSettings.h"
#include "components/UITheme.h"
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

// maskOnly clears the badge area of an overlay gray plane: a zero bit keeps the B/W base.
void drawBadge(const GfxRenderer& renderer, const int percent, const bool maskOnly) {
  constexpr int PADDING_X = 12;
  constexpr int PADDING_Y = 6;
  constexpr int MARGIN = 12;
  const auto& metrics = UITheme::getInstance().getMetrics();
  char text[8];
  snprintf(text, sizeof(text), "%d%%", percent);
  int top, right, bottom, left;
  renderer.getOrientedViewableTRBL(&top, &right, &bottom, &left);
  const int contentWidth =
      metrics.batteryWidth + BaseTheme::batteryPercentSpacing + renderer.getTextWidth(SMALL_FONT_ID, text);
  const int width = contentWidth + PADDING_X * 2;
  const int height = renderer.getLineHeight(SMALL_FONT_ID) + PADDING_Y * 2;
  const int x = (renderer.getScreenWidth() - width) / 2;
  const int y = renderer.getScreenHeight() - bottom - MARGIN - height;
  renderer.fillRect(x, y, width, height, maskOnly);
  if (maskOnly) return;
  renderer.drawRect(x, y, width, height, true);
  // Drawn from percent alone: a new battery reading between gray planes would mix two badges.
  const int iconX = x + PADDING_X;
  const int iconY = y + (height - metrics.batteryHeight) / 2;
  BaseTheme::drawBatteryOutline(renderer, iconX, iconY, metrics.batteryWidth, metrics.batteryHeight);
  renderer.fillRect(iconX + 2, iconY + 2, metrics.batteryWidth - 5, metrics.batteryHeight - 4);
  BaseTheme::drawBatteryLightningBolt(renderer, iconX + 4, iconY + 2);
  renderer.drawText(SMALL_FONT_ID, iconX + metrics.batteryWidth + BaseTheme::batteryPercentSpacing, y + PADDING_Y,
                    text);
}

void prepareFrame(const GfxRenderer& renderer, const int index, const int percent) {
  memcpy(renderer.getFrameBuffer(), frames + index * header.planeBytes, header.planeBytes);
  if (percent >= 0) drawBadge(renderer, percent, index > 0 && !header.absolute);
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
  prepareFrame(renderer, 0, percent);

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
  prepareFrame(renderer, 1, percent);
  renderer.copyGrayscaleLsbBuffers();
  prepareFrame(renderer, 2, percent);
  renderer.copyGrayscaleMsbBuffers();
  renderer.displayGrayBuffer();
  if (!header.absolute) {
    prepareFrame(renderer, 0, percent);
    renderer.cleanupGrayscaleWithFrameBuffer();
  }
}
}  // namespace sleepcharge

#endif
