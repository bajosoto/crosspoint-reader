"""Check when the sleep screen's battery badge appears, updates and ends.

Compiles the production holdWhileCharging() against a simulated clock, charger,
battery and power button.

Run: python3 test/test_sleep_charge_hold.py (requires a C++20 compiler).
"""
from pathlib import Path
import os
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
source = (ROOT / "lib/hal/HalPowerManager.cpp").read_text()
start = source.index("bool HalPowerManager::holdWhileCharging(")
hold = source[start : source.index("\n}\n", start) + 3]

program = """
#include <cassert>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <vector>

unsigned long now = 0;
int cpuMhz = 240;
std::function<bool(unsigned long)> charging, button;
std::function<int(unsigned long)> level;  // negative: the gauge cannot be read
unsigned long millis() { return now; }
void delay(unsigned long ms) { now += ms; assert(now < 100000000UL && "the hold never ended"); }
void setCpuFrequencyMhz(int mhz) { cpuMhz = mhz; }

struct HalGPIO {
  bool isUsbConnected() const { return charging(now); }
  bool isPowerButtonPhysicallyPressed() const { return button(now); }
};
struct HalPowerManager {
  static constexpr int LOW_POWER_FREQ = 80;
  int normalFreq = 240;
  bool readBatteryPercentage(uint16_t& percent) const {
    const int value = level(now);
    if (value < 0) return false;
    percent = static_cast<uint16_t>(value);
    return true;
  }
  bool holdWhileCharging(const HalGPIO& gpio, unsigned long minPressMs, void (*onPercent)(uint16_t percent)) const;
};
""" + hold + """
std::vector<int> shown;
bool run(unsigned long minPressMs = 400) {
  now = 1000;
  shown.clear();
  const bool pressed = HalPowerManager{}.holdWhileCharging(HalGPIO{}, minPressMs, [](uint16_t percent) {
    assert(cpuMhz == 240);
    shown.push_back(percent);
    now += 3000;  // a full repaint
  });
  assert(cpuMhz == 240);
  return pressed;
}

int main() {
  const auto never = [](unsigned long) { return false; };
  const auto until = [](unsigned long end) { return [end](unsigned long t) { return t < end; }; };
  level = [](unsigned long) { return 50; };
  button = never;

  // Not charging: returns at once and shows nothing.
  charging = never;
  assert(!run() && shown.empty() && now == 1000);
  // A brief contact while plugging in shows nothing.
  charging = until(2000);
  assert(!run() && shown.empty());
  // Shown once while the level stays the same, and ends soon after unplugging.
  charging = until(600000);
  assert(!run() && shown == std::vector<int>({50}) && now < 603000);
  // A one-second dropout does not end the hold.
  charging = [](unsigned long t) { return t < 600000 && !(t > 100000 && t < 101000); };
  assert(!run() && shown.size() == 1 && now > 600000);
  // Follows every percent up, and ignores a reading that wavers back.
  level = [](unsigned long t) { return std::min(100, 93 + static_cast<int>(t / 60000)); };
  charging = until(1200000);
  assert(!run() && shown == std::vector<int>({93, 94, 95, 96, 97, 98, 99, 100}));
  level = [](unsigned long t) { return t < 60000 || (t / 30000) % 2 ? 93 : 94; };
  assert(!run() && shown == std::vector<int>({93, 94}));
  // An unreadable gauge is retried, never shown as 0.
  level = [](unsigned long t) { return t < 30000 ? -1 : 40; };
  assert(!run() && shown == std::vector<int>({40}));

  charging = [](unsigned long) { return true; };
  // A short press is ignored unless a click wakes the reader; a held one ends the hold.
  button = [](unsigned long t) { return (t >= 50000 && t < 50200) || t >= 90000; };
  assert(run() && now >= 90400 && now < 91000);
  assert(run(20) && now < 50200);
  // The press that locked the reader does not unlock it.
  button = [](unsigned long t) { return t < 5000 || t >= 90000; };
  assert(run() && now >= 90400);
}
"""
program = program.replace("#include <cassert>", "#include <algorithm>\n#include <cassert>", 1)

with tempfile.TemporaryDirectory() as directory:
    cpp = Path(directory) / "test.cpp"
    binary = Path(directory) / "test"
    cpp.write_text(program)
    subprocess.run([os.environ.get("CXX", "c++"), "-std=c++20", "-Wall", "-Werror", str(cpp), "-o", str(binary)], check=True)
    subprocess.run([str(binary)], check=True)
print("Sleep charge hold checks passed")
