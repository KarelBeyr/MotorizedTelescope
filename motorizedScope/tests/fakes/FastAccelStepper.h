#pragma once
#include "Arduino.h"

constexpr int MOVE_OK = 0;
class FastAccelStepper {
 public:
  bool running = false;
  bool enableSucceeds = true;
  bool disableSucceeds = true;
  unsigned enableCalls = 0, disableCalls = 0, moveCalls = 0, stopCalls = 0;
  int32_t position = 0;
  uint32_t lastSpeed = 0;
  int enablePin = 0;

  bool isRunning() const { return running; }
  int32_t getCurrentPosition() const { return position; }
  void setCurrentPosition(int32_t value) { position = value; }
  void setDirectionPin(int, bool) {}
  void setEnablePin(int pin, bool) { enablePin = pin; digitalWrite(pin, HIGH); }
  void setAutoEnable(bool) {}
  void setSpeedInHz(uint32_t speed) { lastSpeed = speed; }
  void setAcceleration(uint32_t) {}
  bool enableOutputs() {
    ++enableCalls;
    if (enableSucceeds) digitalWrite(enablePin, LOW);
    return enableSucceeds;
  }
  bool disableOutputs() {
    ++disableCalls;
    if (disableSucceeds) digitalWrite(enablePin, HIGH);
    return disableSucceeds;
  }
  int move(int32_t steps) {
    ++moveCalls;
    position += steps;
    running = true;
    return MOVE_OK;
  }
  int moveTo(int32_t target) { return move(target - position); }
  // Deceleration is asynchronous: tests explicitly finish the movement.
  void stopMove() { ++stopCalls; }
};

class FastAccelStepperEngine {
 public:
  FastAccelStepper motors[2];
  unsigned next = 0;
  void init() { next = 0; }
  FastAccelStepper *stepperConnectToPin(int) {
    return next < 2 ? &motors[next++] : nullptr;
  }
};
