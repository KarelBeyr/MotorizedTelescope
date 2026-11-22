#pragma once
#include "Arduino.h"

class TMC2209Stepper {
 public:
  TMC2209Stepper(HardwareSerial *, float, int) {}
  void begin() {}
  void pdn_disable(bool) {}
  void I_scale_analog(bool) {}
  void mstep_reg_select(bool) {}
  void microsteps(uint16_t) {}
  void rms_current(uint16_t, float) {}
  void en_spreadCycle(bool) {}
  void pwm_autoscale(bool) {}
  void toff(int) {}
  int version() const { return 0x21; }
  int test_connection() const { return 0; }
};
