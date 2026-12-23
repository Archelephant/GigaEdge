#include "gigaedge/sha256.hpp"
#include "gigaedge/tool_policy.hpp"

#include <catch2/catch_test_macros.hpp>

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <sys/stat.h>
#include <unistd.h>

namespace {

namespace fs = std::filesystem;

/**
 * @brief RAII temporary policy file for tests.
 */
struct TempFile {
  fs::path path;
  explicit TempFile(const std::string& content, mode_t mode = 0640) {
    static unsigned counter = 0;
    path = fs::temp_directory_path() /
           ("gigaedge_policy_test_" + std::to_string(::getpid()) + "_" +
            std::to_string(++counter) + ".yaml");
    std::ofstream out(path, std::ios::binary);
    out << content;
    out.close();
    ::chmod(path.c_str(), mode);
  }
  ~TempFile() { std::error_code ec; fs::remove(path, ec); }
  TempFile(const TempFile&) = delete;
  TempFile& operator=(const TempFile&) = delete;
};

std::string valid_policy(const std::string& extra = "") {
  return "version: 1\n"
         "denied_domains: [shell_command, python_script]\n"
         "denied_services: [light.turn_off]\n"
         "denied_entities: [switch.garage]\n"
         "denied_patterns: [script.*]\n" +
         extra;
}

} // namespace

TEST_CASE("SHA-256 matches NIST vectors and handles block boundaries", "[policy]") {
  REQUIRE(gigaedge::sha256_hex(std::string("")) ==
          "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
  REQUIRE(gigaedge::sha256_hex(std::string("abc")) ==
          "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
  REQUIRE(gigaedge::sha256_hex(std::string(55, 'a')) ==
          "9f4390f8d30c2dd92ec9f095b65e2b9ae9b0a925a5258e241c9f1e910f734318");
  REQUIRE(gigaedge::sha256_hex(std::string(56, 'a')) ==
          "b35439a4ac6f0948b6d6f9e3c6af0f5f590ce20f1bde7090ef7970686ec6738a");
  REQUIRE(gigaedge::sha256_hex(std::string(64, 'a')) ==
          "ffe054fe7ae0cb6dc65c3af9b61d5209f439851db43d0ba5997337df154668eb");
  const std::string with_nul("a\0b", 3);
  REQUIRE(gigaedge::sha256_hex(with_nul) ==
          "59b271ae1bbcb1d31d41929817f4b16fb439eb4f31520b5ad1d5ce98920a7138");
  REQUIRE(gigaedge::sha256_hex(with_nul) ==
          gigaedge::sha256_hex(gigaedge::sha256_bytes(
              reinterpret_cast<const uint8_t*>(with_nul.data()), with_nul.size())));
}

TEST_CASE("Glob validation and matching are bounded and fail closed", "[policy]") {
  using gigaedge::glob_match;
  using gigaedge::is_valid_glob;

  REQUIRE(is_valid_glob("*"));
  REQUIRE(is_valid_glob("script.*"));
  REQUIRE(is_valid_glob("light.?urn_on"));
  REQUIRE_FALSE(is_valid_glob(""));
  REQUIRE_FALSE(is_valid_glob("light.turn_on"));
  REQUIRE_FALSE(is_valid_glob("a[bc]*"));
  REQUIRE_FALSE(is_valid_glob("../script.*"));
  REQUIRE_FALSE(is_valid_glob(std::string(257, '*')));
  REQUIRE_FALSE(is_valid_glob("a*b\n"));

  REQUIRE(glob_match("script.*", "script.reload"));
  REQUIRE(glob_match("light.?urn_on", "light.turn_on"));
  REQUIRE(glob_match("*", "anything"));
  REQUIRE(glob_match("a*b", "axxxb"));
  REQUIRE(glob_match("a*b", "ab"));
  REQUIRE(glob_match("a**b", "axb"));
  REQUIRE_FALSE(glob_match("a*b", "axxxc"));
  REQUIRE_FALSE(glob_match("light.turn_on", "light.turn_off"));
  REQUIRE_FALSE(glob_match("", "x"));
  REQUIRE_FALSE(glob_match("*", std::string(257, 'x')));
}

TEST_CASE("ToolPolicy accepts valid inline and block-list policies", "[policy]") {
  gigaedge::PolicyLoadOptions opts;
  opts.require_root_owner = false;

  SECTION("inline lists") {
    TempFile f(valid_policy());
    gigaedge::ToolPolicy policy;
    REQUIRE(policy.load(f.path.string(), opts).empty());
    REQUIRE(policy.version() == 1);
    REQUIRE(policy.denied_domain_count() == 2);
    REQUIRE(policy.denied_service_count() == 1);
    REQUIRE(policy.denied_entity_count() == 1);
    REQUIRE(policy.denied_pattern_count() == 1);
    REQUIRE_FALSE(policy.empty());
    REQUIRE(policy.sha256() == gigaedge::sha256_hex(valid_policy()));

    REQUIRE(policy.decide("light.turn_on", "light.kitchen") == gigaedge::PolicyDecision::Allow);
    REQUIRE(policy.matched_rule("light.turn_on", "light.kitchen").empty());
    REQUIRE(policy.decide("shell_command.exec", "sensor.x") == gigaedge::PolicyDecision::DeniedByPolicy);
    REQUIRE(policy.matched_rule("shell_command.exec") == "denied_domains");
    REQUIRE(policy.decide("light.turn_off") == gigaedge::PolicyDecision::DeniedByPolicy);
    REQUIRE(policy.matched_rule("light.turn_off") == "denied_services");
    REQUIRE(policy.decide("switch.toggle", "switch.garage") == gigaedge::PolicyDecision::DeniedByPolicy);
    REQUIRE(policy.matched_rule("switch.toggle", "switch.garage") == "denied_entities");
    REQUIRE(policy.decide("script.reload") == gigaedge::PolicyDecision::DeniedByPolicy);
    REQUIRE(policy.matched_rule("script.reload") == "denied_patterns");
    REQUIRE(policy.matched_rule("switch.toggle", "script.door") == "denied_patterns");
    REQUIRE(policy.matched_rule("badservice") == "malformed_service");
    REQUIRE(policy.decide("a.b.c") == gigaedge::PolicyDecision::DeniedByPolicy);
    REQUIRE(policy.matched_rule(".service") == "malformed_service");
    REQUIRE(policy.matched_rule("domain.") == "malformed_service");
  }

  SECTION("block lists, comments and quotes") {
    const std::string text =
        "# operator denylist\n"
        "version: 1\n"
        "denied_domains:\n"
        "  - shell_command\n"
        "  - 'python_script'\n"
        "denied_services: []\n"
        "denied_entities:\n"
        "  - \"switch.garage\"\n"
        "denied_patterns:\n"
        "  - script.*\n";
    TempFile f(text);
    gigaedge::ToolPolicy policy;
    REQUIRE(policy.load(f.path.string(), opts).empty());
    REQUIRE(policy.denied_domain_count() == 2);
    REQUIRE(policy.denied_entity_count() == 1);
    REQUIRE(policy.denied_pattern_count() == 1);
    REQUIRE(policy.matched_rule("python_script.run") == "denied_domains");
  }

  SECTION("empty policy allows catalog calls") {
    const std::string text =
        "version: 1\ndenied_domains: []\ndenied_services: []\n"
        "denied_entities: []\ndenied_patterns: []\n";
    TempFile f(text);
    gigaedge::ToolPolicy policy;
    REQUIRE(policy.load(f.path.string(), opts).empty());
    REQUIRE(policy.decide("light.turn_on", "light.kitchen") == gigaedge::PolicyDecision::Allow);
  }
}

TEST_CASE("ToolPolicy rejects malformed input and preserves previous policy", "[policy]") {
  gigaedge::PolicyLoadOptions opts;
  opts.require_root_owner = false;
  TempFile good(valid_policy());
  gigaedge::ToolPolicy policy;
  REQUIRE(policy.load(good.path.string(), opts).empty());
  const std::string baseline_hash = policy.sha256();

  const std::vector<std::string> bad = {
      "denied_domains: []\ndenied_services: []\ndenied_entities: []\ndenied_patterns: []\n",
      "version: 2\ndenied_domains: []\ndenied_services: []\ndenied_entities: []\ndenied_patterns: []\n",
      "version: 1\ndenied_domains: []\ndenied_services: []\ndenied_entities: []\n",
      "version: 1\nversion: 1\ndenied_domains: []\ndenied_services: []\ndenied_entities: []\ndenied_patterns: []\n",
      "version: 1\nunknown_key: []\ndenied_domains: []\ndenied_services: []\ndenied_entities: []\ndenied_patterns: []\n",
      "version: 1\ndenied_domains: [shell_command, shell_command]\ndenied_services: []\ndenied_entities: []\ndenied_patterns: []\n",
      "version: 1\ndenied_domains:\n  - shell_command\n  - shell_command\ndenied_services: []\ndenied_entities: []\ndenied_patterns: []\n",
      "version: 1\ndenied_domains: [../evil]\ndenied_services: []\ndenied_entities: []\ndenied_patterns: []\n",
      "version: 1\ndenied_domains: [a/b]\ndenied_services: []\ndenied_entities: []\ndenied_patterns: []\n",
      "version: 1\ndenied_domains: [a\\b]\ndenied_services: []\ndenied_entities: []\ndenied_patterns: []\n",
      "version: 1\ndenied_domains: []\ndenied_services: []\ndenied_entities: []\ndenied_patterns: [no_wildcard]\n",
      "version: 1\ndenied_domains: []\ndenied_services: []\ndenied_entities: []\ndenied_patterns: [a[bc]*]\n",
      "version: 1\ndenied_domains: [shell*]\ndenied_services: []\ndenied_entities: []\ndenied_patterns: []\n",
      "version: 1\ndenied_domains: [\"a\nb\"]\ndenied_services: []\ndenied_entities: []\ndenied_patterns: []\n",
      "version: 1\ndenied_domains: [bad value]\ndenied_services: []\ndenied_entities: []\ndenied_patterns: []\n",
      "version: 1\ndenied_domains: [[nested]]\ndenied_services: []\ndenied_entities: []\ndenied_patterns: []\n",
      "version: 1\ndenied_domains: shell_command\ndenied_services: []\ndenied_entities: []\ndenied_patterns: []\n",
      "version: 1\ndenied_domains: []\n  - orphan\ndenied_services: []\ndenied_entities: []\ndenied_patterns: []\n",
      "version: 1\ndenied_domains: []\ndenied_services: []\ndenied_entities: []\ndenied_patterns: []\n\xff\xfe",
      "version: 1\ndenied_domains: []\ndenied_services: []\ndenied_entities: []\ndenied_patterns: []\n" +
          std::string(600, 'x'),
      std::string(600, 'x') + "\n",
  };

  for (const std::string& content : bad) {
    TempFile f(content);
    REQUIRE_FALSE(policy.load(f.path.string(), opts).empty());
    REQUIRE(policy.sha256() == baseline_hash);
    REQUIRE(policy.denied_domain_count() == 2);
  }
}

TEST_CASE("ToolPolicy enforces file permissions, ownership and size", "[policy]") {
  TempFile world_readable(valid_policy(), 0644);
  TempFile group_writable(valid_policy(), 0660);
  TempFile valid_mode(valid_policy(), 0640);
  gigaedge::PolicyLoadOptions opts;
  opts.require_root_owner = false;

  gigaedge::ToolPolicy policy;
  REQUIRE_FALSE(policy.load(world_readable.path.string(), opts).empty());
  REQUIRE_FALSE(policy.load(group_writable.path.string(), opts).empty());
  REQUIRE(policy.load(valid_mode.path.string(), opts).empty());
  REQUIRE_FALSE(policy.load(valid_mode.path.string()).empty()); // default requires root owner

  opts.max_file_bytes = 10;
  REQUIRE_FALSE(policy.load(valid_mode.path.string(), opts).empty());
  REQUIRE_FALSE(policy.load("/nonexistent/gigaedge/policy.yaml", opts).empty());
  REQUIRE_FALSE(policy.load(fs::temp_directory_path().string(), opts).empty());

  opts.max_file_bytes = 65536;
  const std::string oversized = valid_policy() + std::string(70000, ' ');
  TempFile big(oversized, 0640);
  REQUIRE_FALSE(policy.load(big.path.string(), opts).empty());
}

TEST_CASE("Fresh ToolPolicy has empty state", "[policy]") {
  gigaedge::ToolPolicy policy;
  REQUIRE(policy.empty());
  REQUIRE(policy.version() == 0);
  REQUIRE(policy.sha256().empty());
  REQUIRE(policy.denied_domain_count() == 0);
  REQUIRE(policy.denied_service_count() == 0);
  REQUIRE(policy.denied_entity_count() == 0);
  REQUIRE(policy.denied_pattern_count() == 0);
}
