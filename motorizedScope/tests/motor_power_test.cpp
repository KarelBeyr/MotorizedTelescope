// Exercise the actual sketch, with only its hardware/library boundaries faked.
#include "../motorizedScope.ino"
#include <stdlib.h>

#define CHECK(condition) do { \
  if (!(condition)) { \
    fprintf(stderr, "FAIL at line %d: %s\n", __LINE__, #condition); \
    exit(1); \
  } \
} while (0)

static void stationary() {
  azMotor->running = false;
  elMotor->running = false;
}

static void sendKeys(const char *keys) {
  for (const char *p = keys; *p; ++p) handleSerialByte(static_cast<uint8_t>(*p));
}

static void fresh() {
  scanState = ScanState::Idle;
  stationary();
  azMotor->enableSucceeds = elMotor->enableSucceeds = true;
  azMotor->disableSucceeds = elMotor->disableSucceeds = true;
  deenergizeMotors();
  azMotor->setCurrentPosition(0);
  elMotor->setCurrentPosition(0);
  dryRunMode = false;
  Serial.output.clear();
}

int main() {
  setup();
  CHECK(!motorsEnergized);
  CHECK(fakePins[AZ_EN] == HIGH && fakePins[EL_EN] == HIGH);

  // Every motion entry point and both corner commands are blocked while off.
  fresh();
  const unsigned enables = azMotor->enableCalls + elMotor->enableCalls;
  const unsigned moves = azMotor->moveCalls + elMotor->moveCalls;
  for (const char *p = "hcbg"; *p; ++p) handleCommand(*p);
  Serial.input = "\x1b[A\x1b[B\x1bOC\x1bOD"
                 "\x1b[1;2A\x1b[1;2B\x1b[1;2C\x1b[1;2D"
                 "\x1b[1;5A\x1b[1;5B\x1b[1;5C\x1b[1;5D";
  loop();
  CHECK(!commandAbsoluteMove(1, 2));
  CHECK(!homeDefined && !targetDefined && !scanActive());
  CHECK(azMotor->enableCalls + elMotor->enableCalls == enables);
  CHECK(azMotor->moveCalls + elMotor->moveCalls == moves);
  CHECK(!motorsEnergized);

  // Camera and help/status remain usable without motor current.
  const unsigned photos = canonRemote.triggerCalls;
  handleCommand('f');
  CHECK(canonRemote.triggerCalls == photos + 1);
  handleCommand('!');
  CHECK(Serial.output.find("Check/clear connection info > SET > OK") != String::npos);
  handleCommand('p');
  CHECK(Serial.output.find("unset (counts unreferenced)") != String::npos);

  // Verify each direction, distance and speed through the real serial handler.
  const char *arrowKeys[] = {"\x1b[A", "\x1b[B", "\x1b[C", "\x1b[D",
                            "\x1b[1;2A", "\x1b[1;2B", "\x1b[1;2C", "\x1b[1;2D",
                            "\x1b[1;5A", "\x1b[1;5B", "\x1b[1;5C", "\x1b[1;5D"};
  const int32_t azDistances[] = {AZ_SMALL_MOVEMENT, AZ_LARGE_MOVEMENT, AZ_MICRO_MOVEMENT};
  const int32_t elDistances[] = {EL_SMALL_MOVEMENT, EL_LARGE_MOVEMENT, EL_MICRO_MOVEMENT};
  handleCommand('e');
  const unsigned movesBeforeLetters = azMotor->moveCalls + elMotor->moveCalls;
  sendKeys("lLrRuUdD");  // These keys are now unassigned, even with power on.
  CHECK(azMotor->moveCalls + elMotor->moveCalls == movesBeforeLetters);
  for (unsigned i = 0; i < 12; ++i) {
    stationary();
    const int32_t azBefore = azMotor->position, elBefore = elMotor->position;
    sendKeys(arrowKeys[i]);
    const unsigned direction = i % 4, scale = i / 4;
    const int32_t azDelta = direction == 2 ? azDistances[scale]
                           : direction == 3 ? -azDistances[scale] : 0;
    const int32_t elDelta = direction == 0 ? elDistances[scale]
                           : direction == 1 ? -elDistances[scale] : 0;
    CHECK(azMotor->position == azBefore + azDelta);
    CHECK(elMotor->position == elBefore + elDelta);
    CHECK((direction < 2 ? elMotor : azMotor)->lastSpeed == (scale == 1 ? FAST_SPEED : SLOW_SPEED));
  }
  fresh();

  // Enable is explicit and idempotent; it does not change the coordinates.
  handleCommand('e');
  CHECK(motorsEnergized);
  CHECK(fakePins[AZ_EN] == LOW && fakePins[EL_EN] == LOW);
  handleCommand('c');
  sendKeys("\x1b[C");
  stationary();
  handleCommand('b');
  CHECK(homeDefined && targetDefined);
  const int32_t corner = targetAz;
  handleCommand('e');
  CHECK(homeDefined && targetDefined && targetAz == corner);

  // x during motion, including deceleration after s, must keep holding power.
  sendKeys("\x1b[A");
  handleCommand('x');
  CHECK(motorsEnergized && homeDefined && targetDefined);
  handleCommand('s');
  handleCommand('x');
  CHECK(motorsEnergized);
  stationary();
  handleCommand('x');
  CHECK(!motorsEnergized && !homeDefined && !targetDefined);
  CHECK(fakePins[AZ_EN] == HIGH && fakePins[EL_EN] == HIGH);
  handleCommand('e');
  CHECK(!homeDefined && !targetDefined);
  handleCommand('g');
  CHECK(!scanActive());

  // All active scan phases block release, even when both axes are stationary.
  const ScanState phases[] = {ScanState::Moving, ScanState::Settling,
                             ScanState::WaitingForBluetooth, ScanState::AfterShot};
  for (ScanState phase : phases) {
    scanState = phase;
    homeDefined = targetDefined = true;
    const unsigned releases = azMotor->disableCalls + elMotor->disableCalls;
    handleCommand('x');
    const unsigned scanMoves = azMotor->moveCalls + elMotor->moveCalls;
    for (const char *keys : arrowKeys) sendKeys(keys);
    CHECK(azMotor->moveCalls + elMotor->moveCalls == scanMoves);
    CHECK(motorsEnergized && scanState == phase && homeDefined && targetDefined);
    CHECK(azMotor->disableCalls + elMotor->disableCalls == releases);
  }
  handleCommand('s');
  CHECK(!scanActive() && motorsEnergized);
  handleCommand('x');
  CHECK(!motorsEnergized);

  // A partial enable failure must return both outputs to off and block motion.
  fresh();
  elMotor->enableSucceeds = false;
  handleCommand('e');
  CHECK(!motorsEnergized);
  CHECK(fakePins[AZ_EN] == HIGH && fakePins[EL_EN] == HIGH);
  fresh();
  handleCommand('e');
  azMotor->disableSucceeds = elMotor->disableSucceeds = false;
  handleCommand('x');
  CHECK(!motorsEnergized);
  CHECK(fakePins[AZ_EN] == HIGH && fakePins[EL_EN] == HIGH);

  // Re-enable, re-mark corners, and complete a dry scan with power held on.
  fresh();
  handleCommand('e');
  handleCommand('c');
  sendKeys("\x1b[C");
  stationary();
  handleCommand('b');
  handleCommand('y');
  handleCommand('g');
  CHECK(scanActive());
  for (unsigned tick = 0; tick < 20 && scanActive(); ++tick) {
    stationary();
    fakeNow += DRY_RUN_PAUSE_MS;
    updateScan();
    CHECK(motorsEnergized);
  }
  CHECK(!scanActive() && photosTaken == columns * rows);
  handleCommand('x');
  CHECK(!motorsEnergized && !homeDefined && !targetDefined);
  puts("PASS: arrow scales/directions/speeds, freed letters, power/scan gates, stop, failures, dry scan and pairing help.");
  return 0;
}
