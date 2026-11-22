#pragma once
#include <stdint.h>
#include <string>

#define HIGH 1
#define LOW 0
#define OUTPUT 1
#define SERIAL_8N1 0
using String = std::string;

static uint32_t fakeNow = 0;
static int fakePins[64] = {};
inline uint32_t millis() { return fakeNow; }
inline void delay(uint32_t ms) { fakeNow += ms; }
inline void digitalWrite(int pin, int value) { fakePins[pin] = value; }
inline void pinMode(int, int) {}

class HardwareSerial {
 public:
  explicit HardwareSerial(int) {}
  void begin(uint32_t, int, int, int) {}
};

class FakeConsole {
 public:
  std::string output;
  std::string input;
  void begin(uint32_t) {}
  void print(const char *text) { output += text; }
  int available() const { return static_cast<int>(input.size()); }
  int read() {
    if (input.empty()) return -1;
    const unsigned char byte = static_cast<unsigned char>(input[0]);
    input.erase(0, 1);
    return byte;
  }
};
static FakeConsole Serial;
