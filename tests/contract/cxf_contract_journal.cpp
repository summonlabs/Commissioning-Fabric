// Commissioning Fabric - contract cases: the journal.
// Only a torn last frame is discarded. Damage in front of intact commits, or a
// frame of an unknown format, stops recovery.

#include "world.hpp"

#include <filesystem>

#include "cxf/persist/journal.hpp"
#include "cxf/persist/record_io.hpp"
#include "cxf/support/serial.hpp"

using namespace cxf;
using cxf::test::World;

namespace {

constexpr std::size_t kLengthField = 18;

struct Stored {
  World world{};
  std::string path{};
  std::vector<std::byte> bytes{};
  /// Where every frame begins, and where the last one ends.
  std::vector<std::size_t> frames{};

  Stored() {
    for (int i = 0; i < 4; ++i) {
      world.admit("node-" + std::to_string(i));
    }
    world.fabric.reset();
    path = world.options.directory + "/fabric.journal";
    const Outcome<std::vector<std::byte>> read = fs::read_file(path, 1u << 20);
    REQUIRE_OK(read);
    bytes = *read;
    std::size_t at = 0;
    while (at < bytes.size()) {
      frames.push_back(at);
      const FrameDecode decoded = decode_frame(std::span<const std::byte>(bytes).subspan(at));
      REQUIRE(decoded.status == FrameStatus::kOk);
      at += decoded.frame.bytes_consumed;
    }
    frames.push_back(at);
    REQUIRE(frames.size() == 5);
  }

  [[nodiscard]] Outcome<Fabric> open_damaged() {
    REQUIRE(cxf::test::write_file_bytes(path, bytes));
    return Fabric::open(world.options, world.clock);
  }
};

}  // namespace

CXF_TEST(journal, ALengthDamagedBeyondTheEndDropsNoLaterCommit) {
  Stored stored;
  put_le32(stored.bytes.data() + stored.frames[1] + kLengthField, 1u << 20);
  CHECK_CODE(stored.open_damaged(), Code::kStorageCorrupt);
}

CXF_TEST(journal, ALengthDamagedToTheVeryEndDropsNoLaterCommit) {
  Stored stored;
  const std::size_t rest = stored.bytes.size() - stored.frames[1] - kFrameHeaderBytes;
  put_le32(stored.bytes.data() + stored.frames[1] + kLengthField,
           static_cast<std::uint32_t>(rest));
  CHECK_CODE(stored.open_damaged(), Code::kStorageCorrupt);
}

CXF_TEST(journal, ALastFrameOfAnotherFormatIsNotATornWrite) {
  Stored stored;
  stored.bytes[stored.frames[3] + 4] = std::byte{2};
  CHECK_CODE(stored.open_damaged(), Code::kStorageUnsupportedFormat);
}

CXF_TEST(journal, ATornLastFrameIsDiscarded) {
  Stored stored;
  const std::size_t torn = stored.bytes.size() - stored.frames[3] - 7;
  stored.bytes.resize(stored.bytes.size() - 7);
  const Outcome<Fabric> opened = stored.open_damaged();
  REQUIRE_OK(opened);
  CHECK_EQ(opened->stats().discarded_tail_bytes, static_cast<std::uint64_t>(torn));
  CHECK_EQ(opened->stats().candidates, std::uint64_t{3});
}

CXF_TEST(journal, TheJournalEndsWhereRecoveryStopsReading) {
  const cxf::test::TempDirectory directory("contract");
  const std::string path = directory.child("fabric.journal");
  REQUIRE(cxf::test::write_file_text(path, "x"));
  std::error_code error;
  std::filesystem::resize_file(path, 512ull * 1024ull * 1024ull - 10ull, error);
  REQUIRE(!error);
  Outcome<Journal> journal = Journal::open(path);
  REQUIRE_OK(journal);
  const std::vector<std::byte> frame(64);
  CHECK_CODE(journal->append(frame), Code::kFieldTooLong);
}
