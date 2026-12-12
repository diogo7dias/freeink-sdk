#include <Imu.h>
#include <Wire.h>

#undef NDEBUG
#include <cassert>
#include <cstdio>

int main() {
  constexpr uint8_t CTRL2 = 0x03, CTRL7 = 0x08;
  Wire.regs[0x00] = 0x05;  // WHO_AM_I
  Wire.regs[0x36] = 0x40;  // accel X = 1 g
  Wire.regs[0x3C] = 0x40;  // gyro X = 256 dps
  Imu::Sample sample{};

  // Accel only: low-power 21 Hz, gyro off, and still off after a sleep.
  Imu accel;
  assert(accel.begin(false));
  assert(Wire.regs[CTRL2] == 0x0D && Wire.regs[CTRL7] == 0x01);
  assert(accel.read(sample) && sample.ax == 1.0f && sample.gx == 0.0f && Wire.gyroReads == 0);
  assert(accel.sleep() && Wire.regs[CTRL7] == 0x00);
  assert(accel.wake() && Wire.regs[CTRL2] == 0x0D && Wire.regs[CTRL7] == 0x01);

  // Default keeps both sensors at 28 Hz: the low-power ODRs are invalid with the gyro on.
  Imu both;
  assert(both.begin());
  assert(Wire.regs[CTRL2] == 0x08 && Wire.regs[CTRL7] == 0x03);
  assert(both.read(sample) && sample.gx == 256.0f);
  assert(both.sleep() && both.wake() && Wire.regs[CTRL7] == 0x03);

  std::puts("QMI8658 accel-only and accel + gyro modes passed");
}
