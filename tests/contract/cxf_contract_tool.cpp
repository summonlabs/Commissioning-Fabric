// Commissioning Fabric - contract cases: the command line tool.

#include "support/child_process.hpp"
#include "support/test_harness.hpp"

#include <string>
#include <vector>

namespace {

using cxf::test::ChildRun;

[[nodiscard]] ChildRun tool(const std::string& store, const std::vector<std::string>& arguments) {
  cxf::test::ChildOptions options;
  options.program = CXF_CLI_PATH;
  options.arguments = {"--store", store};
  options.arguments.insert(options.arguments.end(), arguments.begin(), arguments.end());
  const cxf::Outcome<ChildRun> run = cxf::test::run_child(options);
  REQUIRE_OK(run);
  return *run;
}

[[nodiscard]] std::string value_of(const ChildRun& run, const std::string& key) {
  return cxf::test::find_key_value(cxf::test::find_line_with_prefix(run.out, key + "="), key);
}

}  // namespace

CXF_TEST(tool, AReplayedEvaluationPrintsTheDigestOfItsOwnPlan) {
  const cxf::test::TempDirectory directory("contract");
  const std::string store = directory.child("store");
  REQUIRE(tool(store, {"admit", "name=node"}).exit_code == 0);
  const ChildRun first = tool(store, {"evaluate", "candidate=node", "request=900"});
  REQUIRE(first.exit_code == 0);
  REQUIRE(tool(store, {"evaluate", "candidate=node"}).exit_code == 0);
  const ChildRun second = tool(store, {"evaluate", "candidate=node", "request=900"});
  REQUIRE(second.exit_code == 0);
  CHECK_EQ(value_of(second, "plan"), value_of(first, "plan"));
  CHECK_EQ(value_of(second, "plan_digest"), value_of(first, "plan_digest"));
}

CXF_TEST(tool, AMistypedDirectoryDoesNotVerify) {
  const cxf::test::TempDirectory directory("contract");
  const std::string absent = directory.child("absent");
  for (const char* const command : {"verify", "list", "store", "events", "checkpoint"}) {
    CHECK_EQ(tool(absent, {command}).exit_code, 7);
  }
  CHECK(!cxf::test::path_exists(absent));
  const std::string other = directory.child("other");
  REQUIRE(cxf::test::ensure_directory(other));
  CHECK_EQ(tool(other, {"verify"}).exit_code, 7);
  CHECK(cxf::test::list_directory_names(other).empty());
  REQUIRE(tool(absent, {"init"}).exit_code == 0);
  CHECK_EQ(tool(absent, {"verify"}).exit_code, 0);
}

CXF_TEST(tool, AMalformedFieldCreatesNoStore) {
  const cxf::test::TempDirectory directory("contract");
  const std::string store = directory.child("store");
  CHECK_EQ(tool(store, {"admit", "name=not/a/name"}).exit_code, 2);
  CHECK_EQ(tool(store, {"admit", "name=node", "colour=red"}).exit_code, 2);
  CHECK(!cxf::test::path_exists(store));
}
