// Copyright (c) 2019 Vivaldi Technologies AS. All rights reserved

#ifndef COMPONENTS_AD_BLOCKER_CONTENT_INDEX_RULE_BUFFER_HOLDER_H_
#define COMPONENTS_AD_BLOCKER_CONTENT_INDEX_RULE_BUFFER_HOLDER_H_

#include <map>

#include "base/memory/ref_counted.h"

namespace re2 {
class RE2;
}

namespace flatbuffers {
struct String;
}

namespace adblock_filter {

namespace flat {
struct RulesList;
}

class RuleBufferHolder : public base::RefCountedThreadSafe<RuleBufferHolder> {
 public:
  RuleBufferHolder(uint32_t source_id,
                   std::string rule_buffer,
                   const std::string& checksum);
  RuleBufferHolder(const RuleBufferHolder&) = delete;
  RuleBufferHolder& operator=(const RuleBufferHolder&) = delete;

  uint32_t source_id() const { return source_id_; }
  const std::string& checksum() const { return checksum_; }

  const flat::RulesList* rules_list() const { return rules_list_; }
  const re2::RE2& GetRegexForPattern(
      const flatbuffers::String* flat_string) const;

 private:
  friend class base::RefCountedThreadSafe<RuleBufferHolder>;
  ~RuleBufferHolder();

  const uint32_t source_id_;
  const std::string rule_buffer_;
  const std::string checksum_;
  const flat::RulesList* rules_list_;

  mutable std::map<const flatbuffers::String*, std::unique_ptr<re2::RE2>>
      regex_cache_;
};
}  // namespace adblock_filter
#endif  // COMPONENTS_AD_BLOCKER_CONTENT_INDEX_RULE_BUFFER_HOLDER_H_
