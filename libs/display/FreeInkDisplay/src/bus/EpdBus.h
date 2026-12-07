#pragma once

// FreeInk SDK — shared e-paper SPI/GPIO bus helper.
//
// Every panel driver talks to its controller through one EpdBus, configured
// once with the controller's SPI clock and BUSY polarity. This factors out the
// command/data framing, reset timing, busy-wait variants, and the vertical
// plane-mirror streamer that the UC8253 (X3) differential paths reuse.

#include <Arduino.h>
#include <SPI.h>

namespace freeink {

// BUSY line conventions differ by controller family.
enum class BusyPolarity : uint8_t {
  ActiveHigh,      // SSD1677 (X4 / de-link): busy while HIGH
  ActiveLow,       // ED2208 (M5 PaperColor): busy while LOW
  X3TwoPhase,      // UC8253 (X3): wait for the LOW edge, then wait back to HIGH
  UcIdleHigh,      // UC8179/UC8279 X4 Pro: delay one tick, then wait until BUSY_N is HIGH
  ActiveLowReady,  // SSD2677: settle briefly, then wait for idle HIGH
};

struct EpdPins {
  int8_t sclk;
  int8_t mosi;
  int8_t cs;
  int8_t dc;
  int8_t rst;
  int8_t busy;
  // EPD power-rail enable (active-high). PIN_UNASSIGNED (-1) on boards whose panel
  // is always powered; driven HIGH in begin() on boards that gate it (e.g. Sticky's
  // EP_PWR_EN GPIO47). Default -1 keeps existing 6-field aggregate initializers valid.
  int8_t powerEnable = -1;
};

class EpdBus {
 public:
  // RAII CS-low SPI transaction wrapper forwarding to beginTxn()/endTxn() so
  // wire-time accounting stays automatic for all callers.
  class Transaction {
   public:
    Transaction() = default;
    explicit Transaction(EpdBus& bus) : _bus(&bus), _active(true) { _bus->beginTxn(); }
    ~Transaction() { end(); }

    Transaction(const Transaction&) = delete;
    Transaction& operator=(const Transaction&) = delete;
    Transaction(Transaction&& other) noexcept : _bus(other._bus), _active(other._active) {
      other._bus = nullptr;
      other._active = false;
    }
    Transaction& operator=(Transaction&& other) noexcept {
      if (this != &other) {
        end();
        _bus = other._bus;
        _active = other._active;
        other._bus = nullptr;
        other._active = false;
      }
      return *this;
    }

    void end() {
      if (_active && _bus != nullptr) {
        _bus->endTxn();
        _active = false;
      }
      _bus = nullptr;
    }
    void cmd(uint8_t c) {
      if (_active && _bus != nullptr) _bus->rawCmd(c);
    }
    void data(uint8_t d) {
      if (_active && _bus != nullptr) _bus->rawData(d);
    }
    void writeBytes(const uint8_t* d, uint16_t len) {
      if (_active && _bus != nullptr) _bus->rawWriteBytes(d, len);
    }

   private:
    EpdBus* _bus = nullptr;
    bool _active = false;
  };

  // coCs: a co-resident chip-select (e.g. the SD card sharing the SPI bus on
  // M5 PaperColor) that must be held de-asserted during panel transactions.
  void begin(const EpdPins& pins, uint32_t spiHz, BusyPolarity busy, int8_t spiMiso = -1, int8_t coCs = -1);

  // Hardware reset pulse; extraSettleMs adds a post-reset settle (X3 needs 50 ms).
  void reset(uint16_t extraSettleMs = 0);

  // Standalone command / data (each its own CS-framed transaction) — X4 style.
  void cmd(uint8_t c);
  void data(uint8_t d);
  void data(const uint8_t* d, uint16_t len);

  // Command followed by payload inside a single CS-low transaction — X3 style.
  void cmdData(uint8_t c, const uint8_t* d, uint16_t len);
  void cmdData2(uint8_t c, uint8_t d0, uint8_t d1);

  // Grouped transaction primitives (used by multi-step sequences, e.g. M5).
  void beginTxn();
  void endTxn();
  void rawCmd(uint8_t c);                            // assumes a transaction is open
  void rawData(uint8_t d);                           // assumes a transaction is open
  void rawWriteBytes(const uint8_t* d, uint16_t len);  // bulk data, transaction open

  // Wait for a refresh/operation to finish using the configured (or given) polarity.
  void waitBusy(const char* tag = nullptr);
  void waitBusy(BusyPolarity p, const char* tag = nullptr);

  // Like waitBusy(), but sleeps the calling task on a BUSY-edge interrupt and
  // wakes exactly on the completion edge instead of polling every 1 ms. For the
  // refresh-completion wait: it confirms the waveform is running (short bounded
  // poll) before arming, so it is safe to call right after firing the refresh.
  void waitRefreshComplete(const char* tag = nullptr);

  // Wait until an active-low BUSY (UC8253 / UC8279 X3) has stayed HIGH for stableMs.
  // The waits above return on the first LOW->HIGH edge, but these panels raise BUSY
  // between the phases of a waveform and while they digest a plane write, so one edge
  // does not mean idle. Gives up after timeoutMs so a stuck line cannot wedge the
  // caller. Returns the milliseconds spent waiting.
  uint16_t waitIdleStable(unsigned long stableMs, unsigned long timeoutMs);

  // Instantaneous BUSY-pin read for non-blocking refresh polling. The UC/X3
  // active-low conventions both terminate HIGH, so LOW reports busy.
  bool isBusy() const {
    const int level = digitalRead(_pins.busy);
    return _busy == BusyPolarity::ActiveHigh ? level == HIGH : level == LOW;
  }

  // Optional hooks fired around long BUSY waits. A refresh takes ~0.3-2 s during
  // which the CPU only polls the BUSY pin; these let host firmware save power in
  // that window (e.g. reduce the CPU clock) without the SDK knowing the policy.
  // The begin hook fires once a wait exceeds BUSY_WAIT_HOOK_THRESHOLD_MS (so
  // short command waits never pay for it); the matching end hook fires when the
  // wait completes. Plain function pointers; both default to disabled.
  void setBusyWaitHooks(void (*beginHook)(), void (*endHook)()) {
    _busyWaitBeginHook = beginHook;
    _busyWaitEndHook = endHook;
  }

  // Optional slice hook replacing the poll delay once a wait has proven long
  // (i.e. after the begin hook fired). Receives the BUSY pin and the level that
  // means "still busy"; returns true if it already waited (e.g. host light-slept
  // until the pin left that level or a timer slice elapsed), false to fall back
  // to the plain delay. Lets host firmware sleep through the 0.3-2 s refresh
  // instead of polling, without the SDK knowing the wake mechanics.
  void setBusyWaitSliceHook(bool (*sliceHook)(int8_t busyPin, uint8_t busyLevel)) { _busyWaitSliceHook = sliceHook; }

  // Send `ramCmd` then `plane` Y-flipped (gate order, bottom row first) as ONE
  // CS-low data burst — required by UC8253 DTM writes which must not toggle CS
  // mid-stream. (cmd uses its own CS pulse, matching the OEM sequence.)
  void sendPlaneFlipped(uint8_t ramCmd, const uint8_t* plane, uint16_t height, uint16_t widthBytes);

  // sendPlaneFlipped() with every byte complemented on the way out (chunked, no
  // host-side inverted copy). Presents an "old" plane as the target's opposite
  // so a differential waveform re-drives every pixel toward its target.
  void sendPlaneFlippedInverted(uint8_t ramCmd, const uint8_t* plane, uint16_t height, uint16_t widthBytes);

  // Send `ramCmd` then fill an entire RAM plane with `fillByte` (height rows of
  // widthBytes), as one CS-low burst. No framebuffer touched.
  void fillPlane(uint8_t ramCmd, uint8_t fillByte, uint16_t height, uint16_t widthBytes);

  const EpdPins& pins() const { return _pins; }
  uint32_t spiHz() const { return _spiHz; }
  BusyPolarity busyPolarity() const { return _busy; }

  // Per-refresh accounting, for a host firmware's timing readout.
  //
  // A refresh is wire time (streaming a framebuffer into controller RAM), plus waveform
  // time (waiting on BUSY while the panel drives), plus whatever host work surrounds them.
  // Those three have nothing in common as problems: the first is answered by the SPI
  // clock or by writing fewer bytes, the second only by a different waveform, the third by
  // doing less per frame. A single elapsed total cannot tell them apart, and guessing
  // wrong means tuning a waveform to fix a bus problem.
  //
  // Static because exactly one panel bus is live at a time and the caller wants the totals
  // for one display() call, not for a bus object the firmware never holds. Costs two
  // micros() reads per transaction.
  static void resetAccounting() {
    _transferUs = 0;
    _busyUs = 0;
  }
  // Microseconds inside SPI transactions since the last resetAccounting().
  static uint32_t transferMicros() { return _transferUs; }
  // Microseconds spent waiting on the BUSY line since the last resetAccounting().
  static uint32_t busyMicros() { return _busyUs; }
  // How many times waitRefreshComplete() gave up on a BUSY assertion that never came.
  // Should be zero: anything else is a refresh handed back while the panel was still
  // driving it, which the next pass then writes RAM and triggers on top of. Free-running
  // rather than per-refresh, so a single number covers a whole session.
  static uint32_t missedBusyAssertions() { return _missedBusyAsserts; }

 private:
  // See resetAccounting(). Plain uint32_t: only ever written by the task driving the
  // panel, and a wrap after ~71 minutes of transactions cannot happen inside one refresh.
  static uint32_t _transferUs;
  static uint32_t _busyUs;
  static uint32_t _missedBusyAsserts;
  // Open beginTxn()'s clock, closed by the matching endTxn().
  uint32_t _txnStartUs = 0;

  // Adds its lifetime to one of the counters above. Scope-based so an early return inside
  // a transfer cannot silently drop the time it took.
  class Accumulate {
   public:
    explicit Accumulate(uint32_t& sink) : _sink(sink), _start(micros()) {}
    ~Accumulate() { _sink += micros() - _start; }
    Accumulate(const Accumulate&) = delete;
    Accumulate& operator=(const Accumulate&) = delete;

   private:
    uint32_t& _sink;
    uint32_t _start;
  };

  // Busy-wait hooks (see setBusyWaitHooks / setBusyWaitSliceHook)
  static constexpr unsigned long BUSY_WAIT_HOOK_THRESHOLD_MS = 20;
  // Ceiling for the UcIdleHigh wait. A UC controller that stops raising BUSY_N
  // would otherwise spin here forever and take the whole firmware with it.
  static constexpr unsigned long UC_IDLE_TIMEOUT_MS = 8000;
  void (*_busyWaitBeginHook)() = nullptr;
  void (*_busyWaitEndHook)() = nullptr;
  bool (*_busyWaitSliceHook)(int8_t busyPin, uint8_t busyLevel) = nullptr;

  // One idle step of a long BUSY wait: defer to the slice hook once the wait
  // has proven long, otherwise (or if the hook declines) plain-delay.
  void busyIdle(bool longWait, uint8_t busyLevel, uint8_t fallbackDelayMs) {
    if (longWait && _busyWaitSliceHook != nullptr && _busyWaitSliceHook(_pins.busy, busyLevel)) {
      return;
    }
    delay(fallbackDelayMs);
  }

  EpdPins _pins{-1, -1, -1, -1, -1, -1};
  SPISettings _spi;
  BusyPolarity _busy = BusyPolarity::ActiveHigh;
  uint32_t _spiHz = 40000000;
  int8_t _coCs = -1;
};

}  // namespace freeink
