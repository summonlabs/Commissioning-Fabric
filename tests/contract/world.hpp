// Commissioning Fabric - one store and the steps of a commissioning.
#ifndef CXF_TESTS_CONTRACT_WORLD_HPP
#define CXF_TESTS_CONTRACT_WORLD_HPP

#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "cxf/runtime/fabric.hpp"
#include "cxf/support/clock.hpp"
#include "support/test_harness.hpp"

namespace cxf::test {

inline constexpr std::int64_t kStart = 1700000000;

[[nodiscard]] inline FreshnessWindow seconds(std::int64_t count) {
  return FreshnessWindow::of(Duration::from_seconds(count));
}

/// What one observation says; every field has the value of an ordinary one.
struct Seen {
  std::string subject{"subject"};
  EvidenceVerdict verdict{EvidenceVerdict::kSatisfied};
  EvidenceSource source{EvidenceSource::kObserved};
  FreshnessWindow freshness{};
  std::optional<Timestamp> at{};
  PlacementBinding placement{};
  std::uint64_t request{0};
};

struct World {
  TempDirectory directory{"contract"};
  ManualClock clock{Timestamp::from_unix_seconds(kStart)};
  FabricOptions options{};
  std::optional<Fabric> fabric{};
  std::uint64_t observations{0};

  World() {
    options.directory = directory.child("store");
    options.holder = "contract";
    open();
  }

  void open() {
    Outcome<Fabric> opened = Fabric::open(options, clock);
    REQUIRE_OK(opened);
    fabric.emplace(std::move(opened.value()));
  }
  void reopen() {
    fabric.reset();
    open();
  }
  void wait(std::int64_t count) { clock.advance(Duration::from_seconds(count)); }

  /// Every generation of the facility at one, and one fact.
  void facility() {
    FacilityChangeRequest request;
    request.topology = TopologyGeneration::from_value(1);
    request.power = PowerGeneration::from_value(1);
    request.dependency_facts.push_back(fact("pdu-a", 1));
    REQUIRE_OK(fabric->record_facility_change(request));
  }
  [[nodiscard]] static DependencyFact fact(const std::string& name, std::uint64_t generation) {
    DependencyFact value;
    value.kind = DependencyKind::kPowerFeed;
    value.name = name;
    value.generation = DependencyGeneration::from_value(generation);
    return value;
  }

  void admit(const std::string& name) {
    AdmitCandidateRequest request;
    request.name = name;
    DependencyRef feed;
    feed.kind = DependencyKind::kPowerFeed;
    feed.name = "pdu-a";
    feed.expected = DependencyGeneration::from_value(1);
    request.dependencies.push_back(feed);
    REQUIRE_OK(fabric->admit_candidate(request));
  }

  [[nodiscard]] Outcome<RequestOutcome> see(const std::string& name, EvidenceDimension dimension,
                                            const Seen& seen = {}) {
    SubmitEvidenceRequest request;
    request.request = RequestId::from_value(seen.request);
    request.candidate = name;
    request.dimension = dimension;
    request.subject = seen.subject;
    request.verdict = seen.verdict;
    request.source = seen.source;
    request.freshness = seen.freshness;
    request.observed_at = seen.at.value_or(clock.now());
    request.placement = seen.placement;
    // Two observations are never the same one, unless a request is repeated.
    request.detail = "observation";
    if (seen.request == 0) {
      request.detail += " " + std::to_string(++observations);
    }
    return fabric->submit_evidence(request);
  }

  [[nodiscard]] Outcome<RequestOutcome> identify(const std::string& name, std::uint64_t asset) {
    const Outcome<RequestOutcome> seen = see(name, EvidenceDimension::kIdentity);
    REQUIRE_OK(seen);
    BindIdentityRequest request;
    request.candidate = name;
    request.evidence = seen->evidence;
    request.identity.asset = AssetId::from_value(asset);
    request.identity.registry_name = "asset-" + std::to_string(asset);
    request.identity.serial = "SN-" + std::to_string(asset);
    return fabric->bind_identity(request);
  }

  [[nodiscard]] static PlacementBinding slot(const std::string& position,
                                             std::uint64_t topology = 0) {
    PlacementBinding placement;
    placement.site = SiteId::from_value(1);
    placement.rack = RackId::from_value(7);
    placement.position = position;
    placement.topology = TopologyGeneration::from_value(topology);
    return placement;
  }
  /// An attestation that saw one placement and a binding that names another one
  /// or the same.
  [[nodiscard]] Outcome<RequestOutcome> place(const std::string& name,
                                              const PlacementBinding& bound,
                                              const PlacementBinding& saw = {}) {
    Seen seen;
    seen.placement = saw;
    seen.at = clock.now();
    seen.subject = "slot-" + bound.position + "-" + bound.topology.str();
    const Outcome<RequestOutcome> attested = see(name, EvidenceDimension::kPlacement, seen);
    REQUIRE_OK(attested);
    BindPlacementRequest request;
    request.candidate = name;
    request.evidence = attested->evidence;
    request.placement = bound;
    return fabric->bind_placement(request);
  }

  /// Everything an evaluation needs to call the candidate ready.
  void prepare(const std::string& name, std::uint64_t asset) {
    admit(name);
    REQUIRE_OK(identify(name, asset));
    REQUIRE_OK(place(name, slot("U" + std::to_string(asset))));
    for (const EvidenceDimension dimension :
         {EvidenceDimension::kCompatibility, EvidenceDimension::kElectrical,
          EvidenceDimension::kCooling, EvidenceDimension::kNetwork, EvidenceDimension::kHealth,
          EvidenceDimension::kPolicy, EvidenceDimension::kServiceClass}) {
      REQUIRE_OK(see(name, dimension));
    }
  }

  [[nodiscard]] Outcome<ReadinessResult> evaluate(const std::string& name,
                                                  std::uint64_t request = 0) {
    EvaluateReadinessRequest wanted;
    wanted.request = RequestId::from_value(request);
    wanted.candidate = name;
    return fabric->evaluate_readiness(wanted);
  }

  [[nodiscard]] Outcome<ActivationGrant> authorize(const std::string& name,
                                                   const ReadinessResult& plan,
                                                   std::uint64_t request = 0) {
    AuthorizeActivationRequest wanted;
    wanted.request = RequestId::from_value(request);
    wanted.candidate = name;
    wanted.plan = plan.plan;
    wanted.plan_digest = plan.plan_digest;
    return fabric->authorize_activation(wanted);
  }

  [[nodiscard]] ActivationGrant grant(const std::string& name) {
    const Outcome<ReadinessResult> plan = evaluate(name);
    REQUIRE_OK(plan);
    REQUIRE(plan->report.ready);
    const Outcome<ActivationGrant> granted = authorize(name, *plan);
    REQUIRE_OK(granted);
    return *granted;
  }

  [[nodiscard]] Outcome<RequestOutcome> report(const std::string& name,
                                               const ActivationGrant& granted,
                                               ActivationResultKind result,
                                               std::optional<Timestamp> at = {},
                                               std::uint64_t request = 0) {
    ReportActivationRequest wanted;
    wanted.request = RequestId::from_value(request);
    wanted.candidate = name;
    wanted.token = granted.token;
    wanted.binding = granted.binding;
    wanted.result = result;
    wanted.observed_at = at.value_or(clock.now());
    return fabric->report_activation(wanted);
  }

  /// A candidate whose activation was reported successful ten seconds ago.
  void activate(const std::string& name, std::uint64_t asset) {
    prepare(name, asset);
    const ActivationGrant granted = grant(name);
    REQUIRE_OK(report(name, granted, ActivationResultKind::kSucceeded));
    wait(10);
  }

  void commission(const std::string& name, std::uint64_t asset) {
    activate(name, asset);
    Seen after;
    after.subject = "after";
    REQUIRE_OK(see(name, EvidenceDimension::kHealth, after));
    const Outcome<ReadinessResult> done = evaluate(name);
    REQUIRE_OK(done);
    REQUIRE(state(name) == LifecycleState::kCommissioned);
  }

  [[nodiscard]] LifecycleState state(const std::string& name) const {
    const Outcome<StatusView> view = fabric->status(name);
    REQUIRE_OK(view);
    return view->summary.state;
  }
};

}  // namespace cxf::test

#endif  // CXF_TESTS_CONTRACT_WORLD_HPP
