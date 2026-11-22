#pragma once

#include <stdint.h>

// Incremental, allocation-free decoder for normal/application cursor keys and
// PuTTY xterm-style Shift/Ctrl arrows. Unknown sequences never become commands.
class SerialKeyParser {
 public:
  enum Key { None = -1, Up = 256, Down, Right, Left };
  enum Modifier { Unmodified = 0, Shift = 512, Ctrl = 1024 };

  int feed(uint8_t byte, uint32_t now) {
    // Stop must remain accessible even after an incomplete escape sequence.
    if (byte == 's') {
      reset();
      return 's';
    }
    if (byte == 0x1b) {
      state_ = State::Escape;
      validSequence_ = true;
      csi_ = false;
      parameterLength_ = 0;
      lastByteAt_ = now;
      return None;
    }
    if (state_ == State::Idle) return byte;

    // Consume a stale tail instead of dispatching it as a single-key command.
    if (uint32_t(now - lastByteAt_) >= 250) validSequence_ = false;
    lastByteAt_ = now;

    if (state_ == State::Escape) {
      if (byte == '[' || byte == 'O') {
        csi_ = byte == '[';
        state_ = State::Sequence;
      } else {
        reset();
      }
      return None;
    }

    // Linux-style function keys use ESC [[A-E. Consume their final letter too.
    if (byte == '[') {
      validSequence_ = false;
      return None;
    }
    if (byte >= 0x40 && byte <= 0x7e) {
      const int key = decodeArrow(byte);
      reset();
      return key;
    }

    // Only the exact CSI parameters 1;1, 1;2 and 1;5 are supported.
    // Keep consuming oversized/malformed sequences without buffering more.
    if (validSequence_ && csi_ && parameterLength_ < 3 &&
        ((byte >= '0' && byte <= '9') || byte == ';')) {
      parameters_[parameterLength_++] = static_cast<char>(byte);
    } else {
      validSequence_ = false;
    }
    return None;
  }

 private:
  enum class State : uint8_t { Idle, Escape, Sequence };
  State state_ = State::Idle;
  bool validSequence_ = false;
  bool csi_ = false;
  char parameters_[3] = {};
  uint8_t parameterLength_ = 0;
  uint32_t lastByteAt_ = 0;

  int decodeArrow(uint8_t finalByte) const {
    if (!validSequence_) return None;
    int modifier = Unmodified;
    if (parameterLength_ != 0) {
      if (!csi_ || parameterLength_ != 3 ||
          parameters_[0] != '1' || parameters_[1] != ';') return None;
      switch (parameters_[2]) {
        case '1': break;
        case '2': modifier = Shift; break;
        case '5': modifier = Ctrl; break;
        default: return None;  // Alt and combined modifiers are unassigned.
      }
    }
    switch (finalByte) {
      case 'A': return Up | modifier;
      case 'B': return Down | modifier;
      case 'C': return Right | modifier;
      case 'D': return Left | modifier;
      default: return None;
    }
  }

  void reset() {
    state_ = State::Idle;
    validSequence_ = false;
    csi_ = false;
    parameterLength_ = 0;
  }
};
