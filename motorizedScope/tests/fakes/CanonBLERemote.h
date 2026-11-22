#pragma once
#include "Arduino.h"

class CanonBLERemote {
 public:
  unsigned triggerCalls = 0;
  explicit CanonBLERemote(const char *) {}
  void init() {}
  bool isConnected() const { return true; }
  bool pair(unsigned) { return true; }
  bool trigger() { ++triggerCalls; return true; }
  String getPairedAddressString() const { return "11:22:33:44:55:66"; }
};
