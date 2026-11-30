#include <cassert>
#include <cstdint>
#include <cstdio>

#include "../../include/Gt911PollGate.h"

namespace {

using gt911_poll::Action;

int testsRun = 0;

void testIdleSkipsBeforeFallbackAndPollsAtInterval() {
  ++testsRun;
  assert(gt911_poll::decidePoll(/*irqAttached=*/true, /*irqLatched=*/false, /*levelActive=*/false,
                                /*activeContact=*/false, /*nowMs=*/1000, /*lastReadMs=*/1000) == Action::Skip);
  assert(gt911_poll::decidePoll(true, false, false, false, 1749, 1000) == Action::Skip);
  assert(gt911_poll::decidePoll(true, false, false, false, 1750, 1000) == Action::Fallback);
  assert(gt911_poll::decidePoll(true, false, false, false, 2500, 1000) == Action::Fallback);
}

void testIrqAndLevelModesWakeImmediately() {
  ++testsRun;
  assert(gt911_poll::decidePoll(true, true, false, false, 1010, 1000) == Action::Irq);
  assert(gt911_poll::decidePoll(true, false, true, false, 1010, 1000) == Action::Irq);

  // Level polarity helper: mode 2 = low-level, mode 3 = high-level, 0/1 = edge.
  assert(!gt911_poll::isLevelActive(0, true));
  assert(!gt911_poll::isLevelActive(0, false));
  assert(!gt911_poll::isLevelActive(1, true));
  assert(!gt911_poll::isLevelActive(1, false));
  assert(gt911_poll::isLevelActive(2, false));
  assert(!gt911_poll::isLevelActive(2, true));
  assert(gt911_poll::isLevelActive(3, true));
  assert(!gt911_poll::isLevelActive(3, false));
}

void testActiveContactAndUnattachedAlwaysPoll() {
  ++testsRun;
  assert(gt911_poll::decidePoll(true, false, false, true, 1010, 1000) == Action::Active);
  assert(gt911_poll::decidePoll(false, false, false, false, 1010, 1000) == Action::Active);
}

void testMillisWraparoundIsSafe() {
  ++testsRun;
  const uint32_t lastRead = 0xFFFFFF00u;
  const uint32_t beforeDue = static_cast<uint32_t>(lastRead + gt911_poll::IDLE_FALLBACK_MS - 1u);
  const uint32_t atDue = static_cast<uint32_t>(lastRead + gt911_poll::IDLE_FALLBACK_MS);
  assert(gt911_poll::decidePoll(true, false, false, false, beforeDue, lastRead) == Action::Skip);
  assert(gt911_poll::decidePoll(true, false, false, false, atDue, lastRead) == Action::Fallback);
}

void testFallbackMissLogsOnceOnTouchOrHomeKey() {
  ++testsRun;
  // Touch contact (0x81) or capacitive Home key (0x90) caught by fallback logs once.
  assert(gt911_poll::shouldLogFallbackMiss(Action::Fallback, false, 0x81));
  assert(gt911_poll::shouldLogFallbackMiss(Action::Fallback, false, 0x90));
  assert(!gt911_poll::shouldLogFallbackMiss(Action::Fallback, true, 0x81));

  // Empty buffer-ready (0x80) or not-ready (0x00) never logs.
  assert(!gt911_poll::shouldLogFallbackMiss(Action::Fallback, false, 0x80));
  assert(!gt911_poll::shouldLogFallbackMiss(Action::Fallback, false, 0x00));

  // Normal IRQ or active polls never log a fallback miss.
  assert(!gt911_poll::shouldLogFallbackMiss(Action::Irq, false, 0x81));
  assert(!gt911_poll::shouldLogFallbackMiss(Action::Active, false, 0x81));
  assert(!gt911_poll::shouldLogFallbackMiss(Action::Skip, false, 0x81));
}

}  // namespace

int main() {
  testIdleSkipsBeforeFallbackAndPollsAtInterval();
  testIrqAndLevelModesWakeImmediately();
  testActiveContactAndUnattachedAlwaysPoll();
  testMillisWraparoundIsSafe();
  testFallbackMissLogsOnceOnTouchOrHomeKey();
  std::printf("PASS: %d GT911 poll gate tests\n", testsRun);
  return 0;
}
