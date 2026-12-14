#pragma once

// Onyx Picco SE0400NQW47: 16 grays in one picture (Ssd2677Driver::displayGray16Image).
//
// From a cleaned white page each level is a path through three passes: a deep black, a short push
// toward black, a short pull back toward white. Doses, paths and the measured lightness are FreeInk
// SDK #223 (jpirnay's re-spread set, measured on this panel against a reference card). Upstream
// gives each pixel's net drive back when the picture leaves; here it is given before the picture,
// so a picture that stays through deep sleep owes nothing.

#include <stdint.h>
#include <string.h>

#include "Ssd2677Luts.h"

namespace freeink {

// Frames per level, 0 = white .. 15 = black.
inline constexpr uint8_t kGray16Deep[16] = {0, 0, 0, 0, 0, 0, 24, 0, 0, 24, 24, 0, 24, 0, 0, 24};
inline constexpr uint8_t kGray16Black[16] = {0, 5, 3, 4, 5, 3, 4, 4, 5, 0, 4, 3, 0, 4, 5, 0};
inline constexpr uint8_t kGray16White[16] = {0, 5, 3, 3, 3, 2, 5, 2, 2, 3, 3, 0, 2, 0, 0, 0};
// Measured L* x10: 706 649 614 572 544 491 426 383 336 258 238 187 160 134 116 79, spread over 0..255.
inline constexpr uint8_t kGray16Tones[16] = {255, 232, 218, 200, 189, 168, 141, 124, 105, 73, 65, 44, 33, 22, 15, 0};
// Enough to take any gray to black or white for the status box.
inline constexpr uint8_t kGray16OverlayFrames = 24;

constexpr int gray16NetDose(unsigned level) {
  return kGray16Deep[level] + kGray16Black[level] - kGray16White[level];
}

// Builds a 535-byte table (layout in Ssd2677Luts.h) that drives pixel code c for dose[c] frames
// (0..63), all codes toward black or all toward white.
inline void buildGray16Pass(uint8_t* out, const uint8_t dose[4], bool towardBlack) {
  constexpr unsigned GROUP_LEN = 11, TABLE_LEN = 8 * GROUP_LEN, HEADER_LEN = 7;
  static constexpr uint8_t phase[6] = {0, 1, 2, 4, 5, 6}, weight[6] = {32, 16, 8, 4, 2, 1};
  static constexpr uint8_t whiteBit[3] = {5, 3, 1}, blackBit[3] = {2, 0, 6};
  // Counts are 6-bit and active-low, value bits 0..5 on byte bits 4,7,6,1,0,3.
  const auto count = [](uint8_t n) {
    static constexpr uint8_t bits[6] = {4, 7, 6, 1, 0, 3};
    uint8_t v = 0xFF;
    for (unsigned i = 0; i < 6; ++i)
      if ((n >> i) & 1) v = static_cast<uint8_t>(v & ~(1u << bits[i]));
    return v;
  };
  // Header, VCOM levels and table 5 from a stock table; every other group stays empty.
  const unsigned char* stock = lut_picco_se0400_mode3;
  for (unsigned i = 0; i < 535; ++i) out[i] = pgm_read_byte(&stock[i]);
  memset(out + HEADER_LEN, 0xFF, 5 * TABLE_LEN);
  const uint8_t used = dose[0] | dose[1] | dose[2] | dose[3];
  uint8_t lens[8] = {};
  for (unsigned i = 0; i < 6; ++i) lens[phase[i]] = used & weight[i];
  lens[3] = lens[7] = 1;  // a half of a group only runs when its last phase is non-zero
  for (unsigned table = 0; table < 5; ++table) {
    uint8_t* group = out + HEADER_LEN + table * TABLE_LEN;
    group[0] = count(1);
    for (unsigned p = 0; p < 8; ++p) group[3 + p] = count(lens[p]);
    if (table == 0) {
      group[1] = pgm_read_byte(&stock[HEADER_LEN + 1]);
      group[2] = pgm_read_byte(&stock[HEADER_LEN + 2]);
      continue;
    }
    for (unsigned i = 0; i < 6; ++i) {
      if (!(dose[table - 1] & weight[i])) continue;
      const unsigned p = phase[i];
      group[1 + p / 4] &= static_cast<uint8_t>(~(1u << (towardBlack ? blackBit : whiteBit)[p % 4]));
    }
  }
}

}  // namespace freeink
