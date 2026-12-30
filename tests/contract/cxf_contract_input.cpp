// Commissioning Fabric - contract cases: values from outside.
// A value that recovery could not read back is refused before it is written.

#include "world.hpp"

#include "cxf/codec/text_codec.hpp"

using namespace cxf;
using cxf::test::Seen;
using cxf::test::World;

CXF_TEST(input, AFactThatCannotBeReadBackIsNotWritten) {
  World world;
  world.admit("node");
  FacilityChangeRequest change;
  change.dependency_facts.push_back(World::fact("feed-\xff", 1));
  CHECK_CODE(world.fabric->record_facility_change(change), Code::kMalformedInput);
  world.reopen();
  CHECK_EQ(world.fabric->stats().candidates, std::uint64_t{1});
  world.admit("later");
  CHECK_OK(world.fabric->verify_store());
}

CXF_TEST(input, APositionWithoutASiteIsRefused) {
  World world;
  world.admit("node");
  Seen seen;
  seen.placement.position = "U\xff";
  CHECK_CODE(world.see("node", EvidenceDimension::kPlacement, seen), Code::kFieldOutOfRange);
  world.reopen();
  CHECK_EQ(world.fabric->stats().evidence, std::uint64_t{0});
}

CXF_TEST(input, AWindowLongerThanAnInstantIsRefused) {
  CHECK_CODE(FreshnessWindow::parse("18446744074"), Code::kFieldOutOfRange);
  CHECK_CODE(FreshnessWindow::parse("18446744073709551615"), Code::kFieldOutOfRange);
  const Outcome<FreshnessWindow> longest = FreshnessWindow::parse("9223372036");
  REQUIRE_OK(longest);
  CHECK(!longest->window().is_negative());
}

CXF_TEST(input, AStatedZeroIsNotTheDefaultWindow) {
  const Outcome<ParsedCommand> command = parse_command_line(
      "evidence candidate=node dimension=health subject=diag verdict=satisfied source=observed "
      "observed=now age=0");
  REQUIRE_OK(command);
  CHECK_CODE(parse_evidence(*command, FabricOptions{}, Timestamp::from_unix_seconds(5)),
             Code::kFieldOutOfRange);
}
