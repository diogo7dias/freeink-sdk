#pragma once

#include <cstdint>

namespace gt911_poll {

// Idle fallback read period (ms) when the GT911 INT ISR is attached.
// 750 ms (~1.33 Hz) cuts idle 0x814E polling by ~93% vs 20 Hz while keeping
// touch and the capacitive Home key responsive even if INT fails on a board.
inline constexpr uint32_t IDLE_FALLBACK_MS = 750;

enum class Action : uint8_t {
  Skip,      // Idle, no INT pending, fallback period not elapsed
  Active,    // Contact or Home key is held, or IRQ is not attached
  Irq,       // INT edge latched or level-active pin asserted
  Fallback,  // Periodic idle safety read without an INT signal
};

inline constexpr bool isLevelActive(const uint8_t intMode, const bool pinHigh) {
  return (intMode == 2 && !pinHigh) || (intMode == 3 && pinHigh);
}

inline constexpr Action decidePoll(const bool irqAttached, const bool irqLatched, const bool levelActive,
                                   const bool activeContact, const uint32_t nowMs, const uint32_t lastReadMs,
                                   const uint32_t fallbackMs = IDLE_FALLBACK_MS) {
  if (!irqAttached || activeContact) {
    return Action::Active;
  }
  if (irqLatched || levelActive) {
    return Action::Irq;
  }
  if (static_cast<uint32_t>(nowMs - lastReadMs) >= fallbackMs) {
    return Action::Fallback;
  }
  return Action::Skip;
}

// True when a fallback read discovered a ready touch or Home-key frame that
// INT failed to announce, and the once-per-boot warning has not been logged.
inline constexpr bool shouldLogFallbackMiss(const Action action, const bool alreadyLogged, const uint8_t statusByte) {
  if (action != Action::Fallback || alreadyLogged) {
    return false;
  }
  const bool ready = (statusByte & 0x80) != 0;
  const bool hasActivity = (statusByte & 0x0F) > 0 || (statusByte & 0x10) != 0;
  return ready && hasActivity;
}

}  // namespace gt911_poll
