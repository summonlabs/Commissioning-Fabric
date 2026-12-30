// Commissioning Fabric - contract cases: the snapshot.
// What a checkpoint publishes in place of the journal can be read back.

#include "world.hpp"

#include "cxf/persist/record_io.hpp"
#include "cxf/persist/snapshot.hpp"

using namespace cxf;

CXF_TEST(snapshot, ASnapshotOfALargeStoreCanBeReadBack) {
  // A snapshot has one entry for every record of the store.
  CommitGroup group;
  group.commit = CommitSequence::from_value(7);
  group.entries.resize(70000);
  for (std::size_t i = 0; i < group.entries.size(); ++i) {
    group.entries[i].kind = RecordKind::kEvidence;
    group.entries[i].body.assign(3, static_cast<std::byte>(i & 0xFFu));
  }
  const cxf::test::TempDirectory directory("contract");
  SnapshotStore store(directory.child("fabric.snapshot"));
  REQUIRE_OK(store.publish(encode_frame(FrameKind::kSnapshot, group.commit, encode_group(group))));
  const Outcome<std::optional<DecodedFrame>> loaded =
      store.load(kMaxFrameBodyBytes + kFrameHeaderBytes);
  REQUIRE_OK(loaded);
  REQUIRE(loaded->has_value());
  const Outcome<CommitGroup> read = (*loaded)->group();
  REQUIRE_OK(read);
  CHECK_EQ(read->entries.size(), group.entries.size());
  CHECK(read->entries.back().body == group.entries.back().body);
}
