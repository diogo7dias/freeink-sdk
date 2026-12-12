#pragma once
#include <Arduino.h>
using gpio_num_t=int;
inline int gpio_set_level(gpio_num_t, unsigned int) { return 0; }
inline void gpio_hold_dis(int) {}
inline void gpio_hold_en(int) {}
constexpr int GPIO_INTR_DISABLE = 0;
inline void gpio_intr_disable(gpio_num_t pin) {
  if (pin == 2) powerInterruptEnabled = false;
}
inline void gpio_wakeup_disable(gpio_num_t pin) {
  if (pin == 2) powerWakeEnabled = false;
}
inline void gpio_set_intr_type(gpio_num_t pin, int type) {
  if (pin == 2) powerLevelTrigger = type != GPIO_INTR_DISABLE;
}
