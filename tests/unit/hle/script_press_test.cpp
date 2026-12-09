#include <chrono>
#include "check.h"
#include "larp/hle/modules/gameinput/script.h"
using namespace larp;
using namespace larp::hle::gameinput;
using namespace std::chrono;
TEST(input_script_overlapping_presses_keep_button_held) {
  script::Script input;
  const auto start = input.started;
  input.pending = *script::parse("0s press A 1000\n0.5s press A 1000\n");
  input.advance(start, 0);
  CHECK((input.buttons & A) != 0);
  input.advance(start + milliseconds(500), 0);
  input.advance(start + milliseconds(1000), 0);
  CHECK((input.buttons & A) != 0);
  input.advance(start + milliseconds(1499), 0);
  CHECK((input.buttons & A) != 0);
  input.advance(start + milliseconds(1500), 0);
  CHECK((input.buttons & A) == 0);
  CHECK(input.releases.empty());
}

TEST(input_script_mixed_overlapping_presses_release_each_button_independently) {
  script::Script input;
  const auto start = input.started;
  const auto steps = script::parse("0s press A 1000\n0s press B 2000\n0.5s press A 1000\n0.75s press B 1500\n");
  REQUIRE(steps.has_value());
  input.pending = *steps;
  input.advance(start, 0);
  CHECK((input.buttons & (A | B)) == (A | B));
  input.advance(start + milliseconds(500), 0);
  input.advance(start + milliseconds(750), 0);
  input.advance(start + milliseconds(1000), 0);
  CHECK((input.buttons & (A | B)) == (A | B));
  input.advance(start + milliseconds(1500), 0);
  CHECK((input.buttons & A) == 0);
  CHECK((input.buttons & B) != 0);
  input.advance(start + milliseconds(2000), 0);
  CHECK((input.buttons & A) == 0);
  CHECK((input.buttons & B) != 0);
  input.advance(start + milliseconds(2250), 0);
  CHECK((input.buttons & (A | B)) == 0);
  CHECK(input.releases.empty());
}
