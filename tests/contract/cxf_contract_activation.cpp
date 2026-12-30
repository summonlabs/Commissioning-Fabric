// Commissioning Fabric - contract cases: plans, grants and reports.
// What a plan or a grant was derived from still holds when it is used.

#include "world.hpp"

using namespace cxf;
using cxf::test::World;

namespace {

void move_feed(World& world) {
  FacilityChangeRequest moved;
  moved.dependency_facts.push_back(World::fact("pdu-a", 2));
  REQUIRE_OK(world.fabric->record_facility_change(moved));
}

}  // namespace

CXF_TEST(activation, AMovedFactFencesThePlan) {
  World world;
  world.facility();
  world.prepare("node", 1);
  const Outcome<ReadinessResult> plan = world.evaluate("node");
  REQUIRE_OK(plan);
  REQUIRE(plan->report.ready);
  move_feed(world);
  CHECK_CODE(world.authorize("node", *plan), Code::kPlanStale);
}

CXF_TEST(activation, AMovedFactFencesTheGrant) {
  World world;
  world.facility();
  world.prepare("node", 1);
  const ActivationGrant granted = world.grant("node");
  move_feed(world);
  const Outcome<StatusView> view = world.fabric->status("node");
  REQUIRE_OK(view);
  CHECK(!view->authority_valid);
  CHECK_CODE(world.report("node", granted, ActivationResultKind::kSucceeded),
             Code::kFencingTokenStale);
}

CXF_TEST(activation, AReportWithoutAnInstantWasObservedWhenItWasMade) {
  World world;
  world.facility();
  world.prepare("node", 1);
  const ActivationGrant granted = world.grant("node");
  REQUIRE_OK(world.report("node", granted, ActivationResultKind::kSucceeded, Timestamp::epoch()));
  const Outcome<CandidateView> view = world.fabric->view("node");
  REQUIRE_OK(view);
  REQUIRE(view->authority.has_value());
  CHECK(view->authority->consumed_at == world.clock.now());
}

CXF_TEST(activation, AnActivationIsNotObservedInTheFuture) {
  World world;
  world.facility();
  world.prepare("node", 1);
  const ActivationGrant granted = world.grant("node");
  CHECK_CODE(world.report("node", granted, ActivationResultKind::kSucceeded,
                          world.clock.now() + Duration::from_seconds(3600)),
             Code::kFieldOutOfRange);
  CHECK_OK(world.report("node", granted, ActivationResultKind::kSucceeded));
}
