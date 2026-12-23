#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace gigaedge {

/**
 * @brief Result of evaluating one Home Assistant tool call against the denylist.
 */
enum class PolicyDecision {
  Allow,          ///< Call is not denied by policy (catalog check happens separately).
  DeniedByPolicy, ///< Call matched an operator deny rule.
};

/**
 * @brief Options controlling policy file validation.
 */
struct PolicyLoadOptions {
  long max_file_bytes = 65536; ///< Maximum permitted policy file size.
  bool require_root_owner = true; ///< Require uid 0 on POSIX (deployment default).
};

/**
 * @brief Snapshot of an operator-controlled, subtractive Home Assistant denylist.
 *
 * The allowlist is the live Home Assistant MCP catalog; this policy can only
 * subtract calls from it. A policy is loaded atomically: an invalid file returns
 * an error and leaves the previously loaded snapshot untouched.
 *
 * Ownership/lifetime: value type owning all rule strings; no external pointers.
 * Thread-safety: immutable after load; safe for concurrent reads, not for
 * concurrent load() calls on the same instance (external synchronization needed).
 * Inputs: root-owned YAML file (0640) with version, denied_domains,
 * denied_services, denied_entities and denied_patterns keys.
 * Outputs: parsed rule sets, SHA-256 digest, rule counts, and per-call decisions.
 * Error behavior: load() returns a non-empty error message on any schema,
 * permission, encoding, size or glob violation.
 * Side effects: reads the policy file only; never writes to it.
 */
class ToolPolicy {
public:
  /**
   * @brief Constructs an empty policy with version 0 and no rules.
   *
   * Ownership/lifetime: stack or member object; no resources beyond vectors.
   * Thread-safety: not thread-safe for concurrent mutation.
   * Preconditions: none.
   * Postconditions: empty() is true, sha256() is empty.
   * Error behavior: cannot fail.
   */
  ToolPolicy() = default;

  /**
   * @brief Loads and validates a policy file into this snapshot.
   *
   * Ownership/lifetime: replaces this instance's owned rule sets on success only.
   * Thread-safety: callers must serialize load() with other operations on this object.
   * Preconditions: `path` names an existing regular file.
   * Postconditions: on success, holds the validated rules and file SHA-256; on
   * failure, the previous state is unchanged.
   * Error behavior: returns an error string on invalid permission, ownership,
   * size, UTF-8, schema, duplicate key, invalid glob or path traversal.
   * Side effects: reads the file (no writes).
   *
   * @param path Filesystem path to the policy YAML file.
   * @param options Validation limits and ownership requirement.
   * @return Empty string on success, otherwise a human-readable reason.
   */
  std::string load(const std::string& path, const PolicyLoadOptions& options = {});

  /**
   * @brief Evaluates one tool call against the active deny rules.
   *
   * Ownership/lifetime: returns a value; does not retain arguments.
   * Thread-safety: thread-safe for concurrent calls on an unchanged policy.
   * Preconditions: `service` has the form "domain.service"; `entity` may be empty.
   * Postconditions: none (pure query).
   * Error behavior: malformed service names are denied (fail-closed) with the
   * reason `malformed_service`.
   * Side effects: none.
   *
   * @param service Fully qualified Home Assistant service name.
   * @param entity Optional entity_id targeted by the call.
   * @return PolicyDecision::Allow or PolicyDecision::DeniedByPolicy.
   */
  PolicyDecision decide(const std::string& service, const std::string& entity = "") const;

  /**
   * @brief Returns the deny-rule category that matched a call, or an empty string.
   *
   * Ownership/lifetime: returns a view into this policy's owned strings.
   * Thread-safety: thread-safe for concurrent calls on an unchanged policy.
   * Preconditions: same as decide().
   * Postconditions: none.
   * Error behavior: returns "malformed_service" for a service without a dot.
   * Side effects: none.
   *
   * @param service Fully qualified Home Assistant service name.
   * @param entity Optional entity_id.
   * @return Rule category name (`denied_domains`, `denied_services`,
   * `denied_entities`, `denied_patterns`, `malformed_service`) or "" if allowed.
   */
  std::string matched_rule(const std::string& service, const std::string& entity = "") const;

  /**
   * @brief Returns the schema version (0 before a successful load).
   * @return Schema version integer, either 0 or 1.
   */
  int version() const { return version_; }
  /**
   * @brief Returns the number of denied_domains rules.
   * @return Count of domain deny rules.
   */
  size_t denied_domain_count() const { return denied_domains_.size(); }
  /**
   * @brief Returns the number of denied_services rules.
   * @return Count of service deny rules.
   */
  size_t denied_service_count() const { return denied_services_.size(); }
  /**
   * @brief Returns the number of denied_entities rules.
   * @return Count of entity deny rules.
   */
  size_t denied_entity_count() const { return denied_entities_.size(); }
  /**
   * @brief Returns the number of denied_patterns rules.
   * @return Count of glob deny patterns.
   */
  size_t denied_pattern_count() const { return denied_patterns_.size(); }
  /**
   * @brief Returns true when no policy has been loaded successfully.
   * @return True if version() is 0; false otherwise.
   */
  bool empty() const { return version_ == 0; }
  /**
   * @brief Returns the lowercase hex SHA-256 of the loaded policy file.
   * @return Reference to the 64-character digest, empty before a successful load.
   */
  const std::string& sha256() const { return sha256_; }

private:
  int version_ = 0; ///< Loaded schema version (0 when empty).
  std::string sha256_; ///< SHA-256 hex digest of the loaded policy file.
  std::vector<std::string> denied_domains_; ///< Denied Home Assistant domains.
  std::vector<std::string> denied_services_; ///< Denied domain.service names.
  std::vector<std::string> denied_entities_; ///< Denied entity identifiers.
  std::vector<std::string> denied_patterns_; ///< Denied glob patterns.
};

/**
 * @brief Matches a glob-like pattern supporting '*' and '?' against text.
 *
 * Ownership/lifetime: stateless free function.
 * Thread-safety: thread-safe (no shared state, bounded recursion depth).
 * Preconditions: pattern was validated by is_valid_glob().
 * Postconditions: none.
 * Error behavior: returns false when pattern or text exceeds 256 bytes.
 * Side effects: none.
 *
 * @param pattern Validated glob pattern ('*' matches any sequence, '?' one char).
 * @param text Text to match.
 * @return True if the entire text matches the pattern.
 */
bool glob_match(const std::string& pattern, const std::string& text);

/**
 * @brief Validates a deny pattern for safe, unambiguous glob syntax.
 *
 * Ownership/lifetime: stateless free function.
 * Thread-safety: thread-safe.
 * Preconditions: none.
 * Postconditions: none.
 * Error behavior: never throws; returns false for invalid or unsafe patterns.
 * Side effects: none.
 *
 * @param pattern Candidate pattern string.
 * @return True if the pattern is non-empty, <= 256 bytes and contains at least
 *         one wildcard, with no path separators, traversal or brackets.
 */
bool is_valid_glob(const std::string& pattern);

} // namespace gigaedge
