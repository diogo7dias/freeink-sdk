#pragma once
#include <Arduino.h>

#include <array>
#include <vector>
// Register file behind one QMI8658 address, with auto-increment reads.
struct TwoWire {
  std::array<uint8_t, 256> regs{};
  std::vector<uint8_t> tx;
  uint8_t address = 0, pointer = 0;
  unsigned gyroReads = 0;
  void begin(int, int, uint32_t) {}
  void beginTransmission(uint8_t addr) {
    address = addr;
    tx.clear();
  }
  void write(uint8_t value) { tx.push_back(value); }
  int endTransmission(bool = true) {
    if (address != 0x6A) return 2;
    pointer = tx[0];
    if (tx.size() > 1) regs[pointer] = tx[1];
    return 0;
  }
  uint8_t requestFrom(uint8_t, uint8_t n, uint8_t) {
    if (pointer == 0x3B) ++gyroReads;
    return n;
  }
  uint8_t read() { return regs[pointer++]; }
};
inline TwoWire Wire, Wire1;
