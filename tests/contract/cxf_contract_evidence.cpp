// Commissioning Fabric - contract cases: evidence.
// Live observations contradict each other, a claim shows nothing, and only what
// was observed after an activation commissions the asset.

#include "world.hpp"

using namespace cxf;
using cxf::test::Seen;
using cxf::test::World;

namespace {

/// The state an activated candidate reaches with one more health observation.
[[nodiscard]] LifecycleState state_after(World& world, const Seen& seen) {
  REQUIRE_OK(world.see("node", EvidenceDimension::kHealth, seen));
  REQUIRE_OK(world.evaluate("node"));
  return world.state("node");
}

[[nodiscard]] Code health_code(const World& world) {
  const Outcome<ReadinessReport> report = world.fabric->preview_readiness("node");
  REQUIRE_OK(report);
  return report->dimensions[static_cast<std::size_t>(EvidenceDimension::kHealth)].code;
}

}  // namespace

CXF_TEST(evidence, AnExpiredObservationContradictsNothing) {
  World world;
  world.admit("node");
  REQUIRE_OK(world.see("node", EvidenceDimension::kHealth));
  Seen old;
  old.verdict = EvidenceVerdict::kUnsatisfied;
  old.at = Timestamp::from_unix_seconds(cxf::test::kStart - 86400);
  old.freshness = cxf::test::seconds(60);
  CHECK_OK(world.see("node", EvidenceDimension::kHealth, old));
  CHECK(world.state("node") == LifecycleState::kDeclared);
}

CXF_TEST(evidence, AContradictionLastsForTheDefaultFreshness) {
  World world;
  world.admit("node");
  REQUIRE_OK(world.see("node", EvidenceDimension::kHealth));
  Seen bad;
  bad.verdict = EvidenceVerdict::kUnsatisfied;
  CHECK_CODE(world.see("node", EvidenceDimension::kHealth, bad), Code::kEvidenceContradictory);
  CHECK(health_code(world) == Code::kEvidenceContradictory);
  world.wait(10);
  CHECK(health_code(world) == Code::kEvidenceContradictory);
}

CXF_TEST(evidence, ADeclaredClaimDoesNotCommission) {
  World world;
  world.facility();
  world.activate("node", 1);
  // Everything the evaluation needs is still live from before the activation.
  Seen claim;
  claim.source = EvidenceSource::kDeclared;
  CHECK(state_after(world, claim) == LifecycleState::kActivating);
  Seen healthy;
  healthy.subject = "healthy";
  CHECK(state_after(world, healthy) == LifecycleState::kCommissioned);
}

CXF_TEST(evidence, AnUndecidedObservationDoesNotCommission) {
  World world;
  world.facility();
  world.activate("node", 1);
  Seen undecided;
  undecided.verdict = EvidenceVerdict::kUnknown;
  CHECK(state_after(world, undecided) == LifecycleState::kActivating);
}

CXF_TEST(evidence, AnObservationFromBeforeTheActivationDoesNotCommission) {
  World world;
  world.facility();
  world.activate("node", 1);
  Seen before;
  before.subject = "late-delivery";
  before.at = Timestamp::from_unix_seconds(cxf::test::kStart - 5);
  CHECK(state_after(world, before) == LifecycleState::kActivating);
}
