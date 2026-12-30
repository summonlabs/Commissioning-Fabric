// Commissioning Fabric - contract cases: replay.
// A repeated request is answered with its stored result: the same ids, the same
// digests, the same state and the same commit.

#include "world.hpp"

#include "cxf/codec/archive.hpp"
#include "cxf/persist/journal.hpp"
#include "cxf/persist/record_io.hpp"

using namespace cxf;
using cxf::test::Seen;
using cxf::test::World;

CXF_TEST(replay, AReplayNamesTheEvidenceItRecorded) {
  World world;
  world.admit("node");
  Seen seen;
  seen.request = 900;
  const Outcome<RequestOutcome> first = world.see("node", EvidenceDimension::kHealth, seen);
  REQUIRE_OK(first);
  world.reopen();
  const Outcome<RequestOutcome> second = world.see("node", EvidenceDimension::kHealth, seen);
  REQUIRE_OK(second);
  CHECK(second->replayed);
  CHECK(second->evidence == first->evidence);
}

CXF_TEST(replay, AReplayedReportNamesItsToken) {
  World world;
  world.facility();
  world.prepare("node", 1);
  const ActivationGrant granted = world.grant("node");
  const Timestamp at = world.clock.now();
  REQUIRE_OK(world.report("node", granted, ActivationResultKind::kSucceeded, at, 900));
  world.reopen();
  const Outcome<RequestOutcome> second =
      world.report("node", granted, ActivationResultKind::kSucceeded, at, 900);
  REQUIRE_OK(second);
  CHECK(second->token == granted.token);
}

CXF_TEST(replay, AReplayedFacilityChangeStillSaysThatItChanged) {
  World world;
  FacilityChangeRequest change;
  change.request = RequestId::from_value(900);
  change.power = PowerGeneration::from_value(3);
  const Outcome<RequestOutcome> first = world.fabric->record_facility_change(change);
  REQUIRE_OK(first);
  REQUIRE(first->facility_changed);
  world.reopen();
  const Outcome<RequestOutcome> second = world.fabric->record_facility_change(change);
  REQUIRE_OK(second);
  CHECK(second->facility_changed);
}

CXF_TEST(replay, AGrantIsReplayedAfterItsReportWasDeferred) {
  World world;
  world.facility();
  world.prepare("node", 1);
  const Outcome<ReadinessResult> plan = world.evaluate("node");
  REQUIRE_OK(plan);
  const Outcome<ActivationGrant> first = world.authorize("node", *plan, 900);
  REQUIRE_OK(first);
  REQUIRE_OK(world.report("node", *first, ActivationResultKind::kDeferred));
  world.wait(5);
  world.reopen();
  const Outcome<ActivationGrant> second = world.authorize("node", *plan, 900);
  REQUIRE_OK(second);
  CHECK(second->token == first->token);
  CHECK(second->plan == first->plan);
  CHECK(second->candidate == first->candidate);
  CHECK(second->binding == first->binding);
  CHECK(second->issued_at == first->issued_at);
  CHECK(second->validity == first->validity);
  CHECK_OK(world.report("node", *second, ActivationResultKind::kSucceeded));
}

CXF_TEST(replay, AnEvaluationIsReplayedAfterItsPlanWasDropped) {
  World world;
  world.facility();
  world.prepare("node", 1);
  const Outcome<ReadinessResult> first = world.evaluate("node", 900);
  REQUIRE_OK(first);
  for (std::size_t i = 0; i < kMaxRetainedPlansPerCandidate; ++i) {
    REQUIRE_OK(world.evaluate("node"));
  }
  const Outcome<ReadinessResult> second = world.evaluate("node", 900);
  REQUIRE_OK(second);
  CHECK(second->plan == first->plan);
  CHECK(second->outcome.plan == first->plan);
  CHECK(second->plan_digest == first->plan_digest);
}

CXF_TEST(replay, AReplayReportsTheStateItsRequestReached) {
  World world;
  world.admit("node");
  const Outcome<RequestOutcome> identified = world.identify("node", 1);
  REQUIRE_OK(identified);
  AdmitCandidateRequest request;
  request.request = RequestId::from_value(900);
  request.name = "other";
  REQUIRE_OK(world.fabric->admit_candidate(request));
  CancelRequest cancel;
  cancel.candidate = "other";
  REQUIRE_OK(world.fabric->cancel(cancel));
  const Outcome<RequestOutcome> replayed = world.fabric->admit_candidate(request);
  REQUIRE_OK(replayed);
  CHECK(replayed->replayed);
  CHECK(replayed->state == LifecycleState::kDeclared);
}

CXF_TEST(replay, ACancellationIsNotAnsweredByARelease) {
  World world;
  world.admit("node");
  QuarantineRequest hold;
  hold.candidate = "node";
  REQUIRE_OK(world.fabric->quarantine(hold));
  ReleaseQuarantineRequest release;
  release.request = RequestId::from_value(900);
  release.candidate = "node";
  REQUIRE_OK(world.fabric->release_quarantine(release));
  CancelRequest cancel;
  cancel.request = RequestId::from_value(900);
  cancel.candidate = "node";
  CHECK_CODE(world.fabric->cancel(cancel), Code::kIdempotencyKeyReuse);
}

CXF_TEST(replay, TheOldestResultIsDroppedFirst) {
  World world;
  world.admit("node");
  const FabricMeta before = world.fabric->meta();
  world.fabric.reset();
  // One commit with as many retained results as the store keeps, all of them
  // under identities that are higher than the one used below.
  CommitGroup group;
  group.commit = before.commit.next();
  group.epoch = before.epoch;
  group.recorded_at = world.clock.now();
  for (std::size_t i = 0; i < kMaxRetainedRequests; ++i) {
    RequestResult result;
    result.request = RequestId::from_value(1000000 + i);
    result.kind = RequestKind::kSubmitEvidence;
    result.request_digest = DigestBuilder::of(std::string_view("request"));
    result.accepted = true;
    result.effect_digest = DigestBuilder::of(std::string_view("effect"));
    result.commit = group.commit;
    result.recorded_at = world.clock.now();
    group.entries.push_back(GroupEntry{RecordKind::kRequestResult, encode_body(result)});
  }
  FabricMeta meta = before;
  meta.commit = group.commit;
  group.entries.push_back(GroupEntry{RecordKind::kFabricMeta, encode_body(meta)});
  {
    Outcome<Journal> journal = Journal::open(world.options.directory + "/fabric.journal");
    REQUIRE_OK(journal);
    REQUIRE_OK(journal->append(
        encode_frame(FrameKind::kCommitGroup, group.commit, encode_group(group))));
    REQUIRE_OK(journal->flush());
  }
  world.open();
  REQUIRE(world.fabric->stats().retained_requests == kMaxRetainedRequests);
  Seen seen;
  seen.request = 5;
  const Outcome<RequestOutcome> first = world.see("node", EvidenceDimension::kHealth, seen);
  REQUIRE_OK(first);
  const Outcome<RequestOutcome> second = world.see("node", EvidenceDimension::kHealth, seen);
  REQUIRE_OK(second);
  CHECK(second->replayed);
  CHECK(second->commit == first->commit);
}
