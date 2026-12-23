// SPDX-FileCopyrightText: 2026 Sigmastone OÜ
// SPDX-License-Identifier: MPL-2.0

// The seeded generator and the ids.

#include <stdexcept>
#include <vector>

#include <doctest/doctest.h>

#include "neurotrader.hpp"

namespace nt = neurotrader;

namespace {

class Idle : public nt::Algorithm {
public:
  std::vector<nt::Action> step(const nt::Step &) override { return {}; }
};

} // namespace

TEST_CASE("the generator is SplitMix64, whose first values for a seed of zero are published") {
  nt::Random random(0);
  CHECK(random() == 0xe220a8397b1dcdafULL);
  CHECK(random() == 0x6e789e6aa1b965f4ULL);
  CHECK(random() == 0x06c45d188009454fULL);
}

TEST_CASE("a generator put back at a saved position continues as it would have") {
  nt::Random first(42);
  first();
  first();
  nt::Random second(7);
  second.set_state(first.state());
  CHECK(first() == second());
  CHECK(first.uniform() == second.uniform());
}

TEST_CASE("the generator's ranges hold") {
  nt::Random random(1);
  for (int draw = 0; draw < 1000; ++draw) {
    const double value = random.uniform();
    CHECK(value >= 0.0);
    CHECK(value < 1.0);
    CHECK(random.below(7) < 7);
  }
  CHECK(random.below(0) == 0);
}

TEST_CASE("an algorithm has no generator until it has a seed") {
  Idle idle;
  CHECK_THROWS_AS(idle.random(), std::logic_error);
  CHECK_FALSE(idle.random_state().has_value());
  idle.seed(5);
  CHECK_FALSE(idle.random_state().has_value());
  const auto drawn = idle.random()();
  CHECK(drawn == nt::Random(5)());
  CHECK(idle.random_state().has_value());
}

TEST_CASE("an id is read from its text and written back") {
  const auto id = nt::Id::parse("10000000-0000-4000-8000-0000000000AB");
  CHECK(id.to_string() == "10000000-0000-4000-8000-0000000000ab");
  CHECK(id.bytes()[0] == 0x10);
  CHECK(id.bytes()[15] == 0xab);
  CHECK_FALSE(id.is_nil());
  CHECK(nt::Id().is_nil());
  CHECK(nt::Id() < id);
  CHECK_FALSE(nt::Id::try_parse("10000000-0000-4000-8000-0000000000a").has_value());
  CHECK_FALSE(nt::Id::try_parse("10000000+0000-4000-8000-0000000000ab").has_value());
  CHECK_FALSE(nt::Id::try_parse("1000000g-0000-4000-8000-0000000000ab").has_value());
  CHECK_THROWS_AS(nt::Id::parse("btc"), std::invalid_argument);
}

TEST_CASE("the rules of an instrument are known from setup on, and a test can set them") {
  Idle algorithm;
  const auto listed = nt::Id::parse("10000000-0000-4000-8000-000000000001");
  const auto other = nt::Id::parse("10000000-0000-4000-8000-000000000002");
  CHECK_THROWS_AS(algorithm.rules(listed), std::logic_error);
  algorithm.set_rules({{listed, {.quantity_step = nt::Decimal("0.001")}}});
  CHECK(algorithm.rules(listed).floor_quantity(nt::Decimal("1.2345")) == nt::Decimal("1.234"));
  CHECK(algorithm.rules(other).is_empty());
}
