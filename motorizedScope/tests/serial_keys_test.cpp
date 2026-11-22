#include "../SerialKeyParser.h"
#include <stdio.h>
#include <stdlib.h>

#define CHECK(condition) do { \
  if (!(condition)) { \
    fprintf(stderr, "FAIL at line %d: %s\n", __LINE__, #condition); \
    exit(1); \
  } \
} while (0)

static void expect(const char *bytes, const int *expected, unsigned count) {
  SerialKeyParser parser;
  unsigned received = 0;
  uint32_t now = 0;
  for (const char *p = bytes; *p; ++p) {
    const int key = parser.feed(static_cast<uint8_t>(*p), now++);
    if (key != SerialKeyParser::None) {
      CHECK(received < count);
      CHECK(key == expected[received++]);
    }
  }
  CHECK(received == count);
}

int main() {
  const int arrows[] = {SerialKeyParser::Up, SerialKeyParser::Down,
                       SerialKeyParser::Right, SerialKeyParser::Left};
  expect("\x1b[A\x1b[B\x1b[C\x1b[D", arrows, 4);
  expect("\x1bOA\x1bOB\x1bOC\x1bOD", arrows, 4);

  expect("\x1b[1;1A\x1b[1;1B\x1b[1;1C\x1b[1;1D", arrows, 4);
  const int shifted[] = {SerialKeyParser::Up | SerialKeyParser::Shift,
                         SerialKeyParser::Down | SerialKeyParser::Shift,
                         SerialKeyParser::Right | SerialKeyParser::Shift,
                         SerialKeyParser::Left | SerialKeyParser::Shift};
  const int controlled[] = {SerialKeyParser::Up | SerialKeyParser::Ctrl,
                            SerialKeyParser::Down | SerialKeyParser::Ctrl,
                            SerialKeyParser::Right | SerialKeyParser::Ctrl,
                            SerialKeyParser::Left | SerialKeyParser::Ctrl};
  expect("\x1b[1;2A\x1b[1;2B\x1b[1;2C\x1b[1;2D", shifted, 4);
  expect("\x1b[1;5A\x1b[1;5B\x1b[1;5C\x1b[1;5D", controlled, 4);

  const int commands[] = {'l', 'L', 'r', 'R', 'u', 'U', 'd', 'D',
                          '?', '!', 't', 'f', 'g', 'h', 'c', 'b', 'y', 'p', 's'};
  expect("lLrRuUdD?!tfghcbyps", commands, 19);
  const int mixed[] = {'p', SerialKeyParser::Left, 'D', SerialKeyParser::Up, '?'};
  expect("p\x1b[DD\x1bOA?", mixed, 5);

  // Home/End/Delete/F-keys and unsupported modifiers must not trigger commands.
  expect("\x1b[H\x1b[F\x1b[3~\x1bOP\x1bOQ\x1bOR\x1bOS", nullptr, 0);
  expect("\x1b[[A\x1b[[B\x1b[[C\x1b[[D\x1b[[E", nullptr, 0);
  expect("\x1b[1;3D\x1b[1;4A\x1b[1;6B\x1b[1;7C\x1b[1;8D", nullptr, 0);
  expect("\x1b[1;0D\x1b[2;5D\x1b[1;50D\x1b[1;D\x1b[;5D", nullptr, 0);
  expect("\x1b[999999999999999999999D\x1bO1;2D\x1b[15~", nullptr, 0);
  const int modifierReset[] = {SerialKeyParser::Left | SerialKeyParser::Ctrl,
                              SerialKeyParser::Left};
  expect("\x1b[1;5D\x1b[D", modifierReset, 2);
  expect("\x1b" "D\x1b" "g\x1b" "f", nullptr, 0);
  expect("\x1b[\nD", nullptr, 0);

  const int repeated[] = {SerialKeyParser::Left, SerialKeyParser::Left,
                         SerialKeyParser::Left};
  expect("\x1b[D\x1b[D\x1b[D", repeated, 3);
  const int resync[] = {SerialKeyParser::Right};
  expect("\x1b[\x1bOC", resync, 1);
  const int stop[] = {'s', 'p'};
  expect("\x1b[1;sp", stop, 2);
  expect("\x1bsp", stop, 2);

  // Bytes can arrive across loop iterations without blocking or losing state.
  SerialKeyParser split;
  CHECK(split.feed(0x1b, 100) == SerialKeyParser::None);
  CHECK(split.feed('[', 130) == SerialKeyParser::None);
  CHECK(split.feed('D', 160) == SerialKeyParser::Left);

  SerialKeyParser splitModifier;
  const char *modified = "\x1b[1;5D";
  for (uint32_t i = 0; i < 5; ++i)
    CHECK(splitModifier.feed(static_cast<uint8_t>(modified[i]), i * 30) == SerialKeyParser::None);
  CHECK(splitModifier.feed('D', 150) == (SerialKeyParser::Left | SerialKeyParser::Ctrl));

  SerialKeyParser stale;
  CHECK(stale.feed(0x1b, 100) == SerialKeyParser::None);
  CHECK(stale.feed('[', 101) == SerialKeyParser::None);
  CHECK(stale.feed('D', 351) == SerialKeyParser::None);
  CHECK(stale.feed('p', 352) == 'p');
  CHECK(stale.feed(0x1b, 400) == SerialKeyParser::None);
  CHECK(stale.feed('[', 700) == SerialKeyParser::None);
  CHECK(stale.feed('1', 701) == SerialKeyParser::None);
  CHECK(stale.feed(';', 702) == SerialKeyParser::None);
  CHECK(stale.feed('2', 703) == SerialKeyParser::None);
  CHECK(stale.feed('D', 704) == SerialKeyParser::None);
  CHECK(stale.feed('s', 705) == 's');

  SerialKeyParser wrap;
  CHECK(wrap.feed(0x1b, UINT32_MAX - 10) == SerialKeyParser::None);
  CHECK(wrap.feed('O', UINT32_MAX - 1) == SerialKeyParser::None);
  CHECK(wrap.feed('B', 5) == SerialKeyParser::Down);

  puts("PASS: plain/Shift/Ctrl arrows, unsupported modifiers, fragments/timeouts, commands, stop and timer wrap.");
  return 0;
}
