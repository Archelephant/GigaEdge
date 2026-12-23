#include "gigaedge/tool_policy.hpp"

#include "gigaedge/sha256.hpp"

#include <algorithm>
#include <fstream>
#include <set>
#include <sstream>
#include <sys/stat.h>

namespace gigaedge {
namespace {

/**
 * @brief Checks whether a byte string is valid UTF-8 without control characters.
 *
 * Ownership/lifetime: stateless free function.
 * Thread-safety: thread-safe.
 * Preconditions: none.
 * Postconditions: none.
 * Error behavior: returns false on invalid sequences or ASCII control bytes.
 * Side effects: none.
 *
 * @param text Byte string to inspect.
 * @return True when text is valid UTF-8 and contains no control bytes.
 */
bool is_printable_utf8(const std::string& text) {
  for (size_t i = 0; i < text.size(); ++i) {
    const unsigned char c = static_cast<unsigned char>(text[i]);
    if (c == '\n' || c == '\t') {
      continue;
    }
    if (c < 0x20u || c == 0x7fu) {
      return false;
    }
    if (c < 0x80u) {
      continue;
    }
    size_t extra = 0;
    uint32_t cp = 0;
    if ((c & 0xe0u) == 0xc0u) {
      extra = 1;
      cp = c & 0x1fu;
    } else if ((c & 0xf0u) == 0xe0u) {
      extra = 2;
      cp = c & 0x0fu;
    } else if ((c & 0xf8u) == 0xf0u) {
      extra = 3;
      cp = c & 0x07u;
    } else {
      return false;
    }
    if (i + extra >= text.size()) {
      return false;
    }
    for (size_t j = 1; j <= extra; ++j) {
      const unsigned char cont = static_cast<unsigned char>(text[i + j]);
      if ((cont & 0xc0u) != 0x80u) {
        return false;
      }
      cp = (cp << 6) | (cont & 0x3fu);
    }
    if ((extra == 1 && cp < 0x80u) || (extra == 2 && cp < 0x800u) ||
        (extra == 3 && cp < 0x10000u) || cp > 0x10ffffu ||
        (cp >= 0xd800u && cp <= 0xdfffu)) {
      return false;
    }
    i += extra;
  }
  return true;
}

/**
 * @brief Trims ASCII whitespace from both ends of a string.
 *
 * Ownership/lifetime: returns an owning copy.
 * Thread-safety: thread-safe.
 * Preconditions: none.
 * Postconditions: none.
 * Error behavior: cannot fail.
 * Side effects: none.
 *
 * @param text Input string.
 * @return Trimmed copy.
 */
std::string trim(const std::string& text) {
  const char* ws = " \t\r";
  const size_t begin = text.find_first_not_of(ws);
  if (begin == std::string::npos) {
    return "";
  }
  const size_t end = text.find_last_not_of(ws);
  return text.substr(begin, end - begin + 1);
}

/**
 * @brief Strips one matching pair of single or double quotes from a scalar.
 *
 * Ownership/lifetime: returns an owning copy.
 * Thread-safety: thread-safe.
 * Preconditions: none.
 * Postconditions: none.
 * Error behavior: returns the input unchanged when quotes are unmatched.
 * Side effects: none.
 *
 * @param text Scalar value.
 * @return Unquoted scalar.
 */
std::string unquote(const std::string& text) {
  if (text.size() >= 2 &&
      ((text.front() == '"' && text.back() == '"') ||
       (text.front() == '\'' && text.back() == '\''))) {
    return text.substr(1, text.size() - 2);
  }
  return text;
}

/**
 * @brief Validates one rule scalar for length, safety and character class.
 *
 * Ownership/lifetime: stateless free function.
 * Thread-safety: thread-safe.
 * Preconditions: none.
 * Postconditions: none.
 * Error behavior: returns an error string for empty, oversized or unsafe values.
 * Side effects: none.
 *
 * @param item Rule string to validate.
 * @param is_pattern True for denied_patterns (wildcards allowed).
 * @return Empty string on success, otherwise an error reason.
 */
std::string validate_rule(const std::string& item, bool is_pattern) {
  if (item.empty() || item.size() > 256) {
    return "rule must be 1..256 characters";
  }
  if (!is_printable_utf8(item)) {
    return "rule contains control characters or invalid UTF-8";
  }
  if (item.find("..") != std::string::npos ||
      item.find('/') != std::string::npos ||
      item.find('\\') != std::string::npos ||
      item.find_first_of(" \t") != std::string::npos) {
    return "rule contains path traversal, separator or whitespace";
  }
  if (is_pattern) {
    if (!is_valid_glob(item)) {
      return "invalid glob pattern";
    }
  } else if (item.find_first_of("*?[]") != std::string::npos) {
    return "wildcards are only allowed in denied_patterns";
  }
  return "";
}

/**
 * @brief Parses an inline YAML list such as "[]" or "[a, b]".
 *
 * Ownership/lifetime: appends owning strings to `out`.
 * Thread-safety: thread-safe on distinct `out` vectors.
 * Preconditions: `value` starts with '[' and ends with ']'.
 * Postconditions: `out` gains validated, deduplicated items on success only.
 * Error behavior: returns a non-empty error string on malformed syntax.
 * Side effects: none beyond `out`.
 *
 * @param value Full inline list value.
 * @param is_pattern Whether items must be valid glob patterns.
 * @param out Destination vector for parsed items.
 * @return Empty string on success, otherwise an error reason.
 */
std::string parse_inline_list(const std::string& value, bool is_pattern,
                              std::vector<std::string>& out) {
  std::string inner = trim(value.substr(1, value.size() - 2));
  if (inner.empty()) {
    return "";
  }
  std::vector<std::string> parsed;
  std::stringstream ss(inner);
  std::string item;
  while (std::getline(ss, item, ',')) {
    const std::string clean = unquote(trim(item));
    const std::string err = validate_rule(clean, is_pattern);
    if (!err.empty()) {
      return err + ": " + clean;
    }
    parsed.push_back(clean);
    if (parsed.size() > 512) {
      return "too many rules in list";
    }
  }
  std::sort(parsed.begin(), parsed.end());
  if (std::adjacent_find(parsed.begin(), parsed.end()) != parsed.end()) {
    return "duplicate rule in list";
  }
  out.insert(out.end(), parsed.begin(), parsed.end());
  return "";
}

/**
 * @brief Checks POSIX file type, permissions and ownership for a policy file.
 *
 * Ownership/lifetime: stateless free function.
 * Thread-safety: thread-safe.
 * Preconditions: none.
 * Postconditions: none.
 * Error behavior: returns a non-empty reason when checks fail.
 * Side effects: calls stat() only.
 *
 * @param path Path to inspect.
 * @param options Validation options.
 * @return Empty string on success, otherwise an error reason.
 */
std::string check_file_permissions(const std::string& path, const PolicyLoadOptions& options) {
  struct stat st{};
  if (::stat(path.c_str(), &st) != 0) {
    return "cannot stat policy file";
  }
  if (!S_ISREG(st.st_mode)) {
    return "policy path is not a regular file";
  }
  if (st.st_size > options.max_file_bytes || st.st_size < 0) {
    return "policy file exceeds size limit";
  }
  const mode_t mode = st.st_mode & 07777;
  if ((mode & 0027u) != 0) {
    return "policy file must not be group-writable or accessible to others";
  }
  if ((mode & 0440u) == 0) {
    return "policy file must be readable by its owner and group";
  }
  if (options.require_root_owner && st.st_uid != 0) {
    return "policy file must be owned by root";
  }
  return "";
}

} // namespace

bool is_valid_glob(const std::string& pattern) {
  if (pattern.empty() || pattern.size() > 256) {
    return false;
  }
  bool has_wildcard = false;
  for (char ch : pattern) {
    const unsigned char c = static_cast<unsigned char>(ch);
    if (c < 0x21u || c > 0x7eu) {
      return false;
    }
    if (ch == '[' || ch == ']' || ch == '/' || ch == '\\') {
      return false;
    }
    if (ch == '*' || ch == '?') {
      has_wildcard = true;
    }
  }
  return has_wildcard && pattern.find("..") == std::string::npos;
}

bool glob_match(const std::string& pattern, const std::string& text) {
  if (pattern.empty() || pattern.size() > 256 || text.size() > 256) {
    return false;
  }
  size_t p = 0;
  size_t t = 0;
  size_t star_p = std::string::npos;
  size_t star_t = 0;
  while (t < text.size()) {
    if (p < pattern.size() && (pattern[p] == '?' || pattern[p] == text[t])) {
      ++p;
      ++t;
    } else if (p < pattern.size() && pattern[p] == '*') {
      star_p = p++;
      star_t = t;
    } else if (star_p != std::string::npos) {
      p = star_p + 1;
      t = ++star_t;
    } else {
      return false;
    }
  }
  while (p < pattern.size() && pattern[p] == '*') {
    ++p;
  }
  return p == pattern.size();
}

std::string ToolPolicy::load(const std::string& path, const PolicyLoadOptions& options) {
  const std::string perm_err = check_file_permissions(path, options);
  if (!perm_err.empty()) {
    return perm_err;
  }
  std::ifstream in(path, std::ios::binary);
  if (!in) {
    return "cannot open policy file";
  }
  std::ostringstream buffer;
  buffer << in.rdbuf();
  if (!in.good() && !in.eof()) {
    return "cannot read policy file";
  }
  const std::string content = buffer.str();
  if (static_cast<long>(content.size()) > options.max_file_bytes) {
    return "policy file exceeds size limit";
  }
  if (!is_printable_utf8(content)) {
    return "policy file contains invalid UTF-8 or control characters";
  }

  std::set<std::string> seen_keys;
  int version = 0;
  bool has_version = false;
  std::vector<std::string> domains, services, entities, patterns;
  std::string active_list_key;
  size_t active_indent = 0;

  std::istringstream lines(content);
  std::string raw_line;
  while (std::getline(lines, raw_line)) {
    if (raw_line.size() > 512) {
      return "line too long";
    }
    const std::string stripped = trim(raw_line);
    if (stripped.empty() || stripped[0] == '#') {
      continue;
    }
    const size_t indent = raw_line.find_first_not_of(" \t");
    if (!active_list_key.empty() && indent > active_indent && stripped[0] == '-' &&
        (stripped.size() == 1 || stripped[1] == ' ' || stripped[1] == '\t')) {
      const std::string item = unquote(trim(stripped.substr(1)));
      const bool is_pattern = active_list_key == "denied_patterns";
      const std::string err = validate_rule(item, is_pattern);
      if (!err.empty()) {
        return active_list_key + ": " + err + ": " + item;
      }
      auto& target = active_list_key == "denied_domains" ? domains
                   : active_list_key == "denied_services" ? services
                   : active_list_key == "denied_entities" ? entities
                                                          : patterns;
      if (std::find(target.begin(), target.end(), item) != target.end()) {
        return "duplicate rule in " + active_list_key;
      }
      if (target.size() >= 512) {
        return "too many rules in " + active_list_key;
      }
      target.push_back(item);
      continue;
    }
    active_list_key.clear();

    const size_t colon = stripped.find(':');
    if (colon == std::string::npos || indent != 0) {
      return "expected top-level 'key: value' line";
    }
    const std::string key = trim(stripped.substr(0, colon));
    const std::string value = trim(stripped.substr(colon + 1));
    if (!seen_keys.insert(key).second) {
      return "duplicate key: " + key;
    }
    if (key == "version") {
      if (value != "1") {
        return "version must be 1";
      }
      version = 1;
      has_version = true;
      continue;
    }
    if (key != "denied_domains" && key != "denied_services" &&
        key != "denied_entities" && key != "denied_patterns") {
      return "unknown key: " + key;
    }
    const bool is_pattern = key == "denied_patterns";
    auto& target = key == "denied_domains" ? domains
                 : key == "denied_services" ? services
                 : key == "denied_entities" ? entities
                                            : patterns;
    if (value.empty()) {
      active_list_key = key;
      active_indent = indent;
      continue;
    }
    if (value.size() < 2 || value.front() != '[' || value.back() != ']') {
      return key + ": expected inline list or block list";
    }
    const std::string err = parse_inline_list(value, is_pattern, target);
    if (!err.empty()) {
      return key + ": " + err;
    }
  }

  if (!has_version || version != 1) {
    return "missing version: 1";
  }
  if (seen_keys.size() != 5) {
    return "missing required key(s): denied_domains, denied_services, denied_entities, denied_patterns";
  }

  // Commit atomically only after complete validation.
  version_ = version;
  sha256_ = sha256_hex(content);
  denied_domains_ = std::move(domains);
  denied_services_ = std::move(services);
  denied_entities_ = std::move(entities);
  denied_patterns_ = std::move(patterns);
  return "";
}

std::string ToolPolicy::matched_rule(const std::string& service, const std::string& entity) const {
  const size_t dot = service.find('.');
  if (dot == std::string::npos || dot == 0 || dot + 1 >= service.size() ||
      service.find('.', dot + 1) != std::string::npos) {
    return "malformed_service";
  }
  const std::string domain = service.substr(0, dot);
  if (std::find(denied_domains_.begin(), denied_domains_.end(), domain) != denied_domains_.end()) {
    return "denied_domains";
  }
  if (std::find(denied_services_.begin(), denied_services_.end(), service) != denied_services_.end()) {
    return "denied_services";
  }
  if (!entity.empty() &&
      std::find(denied_entities_.begin(), denied_entities_.end(), entity) != denied_entities_.end()) {
    return "denied_entities";
  }
  for (const std::string& pattern : denied_patterns_) {
    if (glob_match(pattern, service) || (!entity.empty() && glob_match(pattern, entity))) {
      return "denied_patterns";
    }
  }
  return "";
}

PolicyDecision ToolPolicy::decide(const std::string& service, const std::string& entity) const {
  return matched_rule(service, entity).empty() ? PolicyDecision::Allow
                                               : PolicyDecision::DeniedByPolicy;
}

} // namespace gigaedge
