// Copyright (c) 2019 Vivaldi Technologies AS. All rights reserved

#include <memory>

#include "components/ad_blocker/content/index/rule_buffer_holder.h"
#include "third_party/re2/src/re2/re2.h"
#include "vivaldi/components/ad_blocker/content/index/flat/adblock_rules_list_generated.h"

namespace adblock_filter {

RuleBufferHolder::RuleBufferHolder(uint32_t source_id,
                                   std::string rule_buffer,
                                   const std::string& checksum)
    : source_id_(source_id),
      rule_buffer_(std::move(rule_buffer)),
      checksum_(checksum),
      rules_list_(flat::GetRulesList(rule_buffer_.data())) {}

RuleBufferHolder::~RuleBufferHolder() = default;

const re2::RE2& RuleBufferHolder::GetRegexForPattern(
    const flatbuffers::String* flat_string) const {
  const auto& hit = regex_cache_.find(flat_string);
  if (hit != regex_cache_.end()) {
    return *hit->second;
  }

  auto regex = std::make_unique<re2::RE2>(flat_string->string_view());

  // Invalid patterns would have been removed at parsing time.
  CHECK(regex->ok());

  auto result = regex_cache_.try_emplace(flat_string, std::move(regex));
  // Insertion should succeed. We just tested whether this element was present.
  CHECK(result.second);

  return *result.first->second;
}
}  // namespace adblock_filter
