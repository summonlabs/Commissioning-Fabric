// Commissioning Fabric - contract cases: identity and placement.
// A binding names what its attestation saw, one asset enters service once, and a
// quarantine is left by a release.

#include "world.hpp"

using namespace cxf;
using cxf::test::World;

CXF_TEST(binding, AQuarantineIsLeftByAReleaseOnly) {
  World world;
  world.admit("node");
  QuarantineRequest hold;
  hold.candidate = "node";
  hold.reason = QuarantineReason::kPolicyDenied;
  REQUIRE_OK(world.fabric->quarantine(hold));
  CHECK_CODE(world.identify("node", 1), Code::kStateNotAllowed);
  CHECK(world.state("node") == LifecycleState::kQuarantined);
  ReleaseQuarantineRequest release;
  release.candidate = "node";
  REQUIRE_OK(world.fabric->release_quarantine(release));
  CHECK_OK(world.identify("node", 1));
}

CXF_TEST(binding, AnAssetInServiceIsBoundToNobodyElse) {
  World world;
  world.facility();
  world.commission("first", 1);
  world.admit("second");
  CHECK_CODE(world.identify("second", 1), Code::kAssetAlreadyCommissioned);
  CHECK_OK(world.identify("second", 2));
}

CXF_TEST(binding, AnAssetInServiceIsNotAuthorizedAgain) {
  World world;
  world.facility();
  world.prepare("second", 1);
  world.commission("first", 1);
  const Outcome<ReadinessResult> plan = world.evaluate("second");
  REQUIRE_OK(plan);
  CHECK_CODE(world.authorize("second", *plan), Code::kAssetAlreadyCommissioned);
}

CXF_TEST(binding, TwoActivationsOfOneAssetCommissionItOnce) {
  World world;
  world.facility();
  world.activate("second", 1);
  world.commission("first", 1);
  cxf::test::Seen after;
  after.subject = "after";
  REQUIRE_OK(world.see("second", EvidenceDimension::kHealth, after));
  CHECK_CODE(world.evaluate("second"), Code::kAssetAlreadyCommissioned);
  CHECK(world.state("second") == LifecycleState::kActivating);
}

CXF_TEST(binding, ABindingNamesThePlacementThatWasSeen) {
  World world;
  world.facility();
  world.admit("node");
  REQUIRE_OK(world.identify("node", 1));
  CHECK_CODE(world.place("node", World::slot("U1"), World::slot("U2")), Code::kFieldConflict);
  CHECK_OK(world.place("node", World::slot("U3"), World::slot("U3")));
}

CXF_TEST(binding, APlacementReadFromAnotherTopologyIsRefused) {
  World world;
  world.facility();
  world.admit("node");
  REQUIRE_OK(world.identify("node", 1));
  CHECK_CODE(world.place("node", World::slot("U1", 9)), Code::kEvidenceGenerationMismatch);
  CHECK_OK(world.place("node", World::slot("U1", 1)));
}

CXF_TEST(binding, ASecondPlacementNeedsAMovedTopology) {
  World world;
  world.facility();
  world.admit("node");
  REQUIRE_OK(world.identify("node", 1));
  REQUIRE_OK(world.place("node", World::slot("U1")));
  CHECK_CODE(world.place("node", World::slot("U2")), Code::kFieldConflict);
  FacilityChangeRequest moved;
  moved.topology = TopologyGeneration::from_value(2);
  REQUIRE_OK(world.fabric->record_facility_change(moved));
  REQUIRE_OK(world.evaluate("node"));
  CHECK_OK(world.place("node", World::slot("U4")));
}
