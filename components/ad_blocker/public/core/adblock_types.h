// Copyright (c) 2019 Vivaldi Technologies AS. All rights reserved

#ifndef COMPONENTS_AD_BLOCKER_PUBLIC_CORE_ADBLOCK_TYPES_H_
#define COMPONENTS_AD_BLOCKER_PUBLIC_CORE_ADBLOCK_TYPES_H_

#include <optional>

#include "base/containers/enum_array.h"
#include "base/containers/enum_set.h"
#include "base/time/time.h"
#include "url/gurl.h"

namespace adblock_filter {

// Information extracted by the parser in addition to the rules themselves.
// These include information about the number of rules parsed and metadata from
// the adblock file comments.
struct ParsedMetadata {
  // Used in unit tests.
  bool operator==(const ParsedMetadata& other) const;

  // For sources that we mirror (normally all preset sources), the URL from
  // which it was mirrored.
  std::optional<GURL> mirrored_from;

  // URL pointing to the original website for this list.
  std::optional<GURL> homepage;

  // How often the list is refreshed, in hours.
  std::optional<base::TimeDelta> expires;

  // URL pointing to licensing info for the list.
  std::optional<GURL> license;

  // Version number of the list.
  std::optional<int64_t> version;

  // The number of entries in the file that resulted in a rule being compiled.
  int valid_rules = 0;

  // The number of entries in the file that resolved to valid rules that either
  // didn't make sense or are not supported at this time.
  int unsupported_rules = 0;

  // The number of entries in the file that resolved to valid rules that could
  // not be parsed to a rule or were explicitly against the spec.
  int invalid_rules = 0;
};

// This is a collection of tweaks used when parsing the rules froma given
// source. They should be customizable from the UI.
struct RuleSourceSettings {
  // If false, any present abp snippet rules will be ignored.
  bool allow_abp_snippets = false;

  // If true, any rule that looks like just a host name will be converted to
  // match only the host part of the url.
  bool naked_hostname_is_pure_host = true;

  // If true, any allow rule using the document type will cause all resources
  // loaded by matching documents to be allowed (ABP behavior).
  bool use_whole_document_allow = true;

  //  true, rules that match on just the hostname of the url, including rules in
  //  hosts file format will block the whole document if strict blocking is
  //  enabled.
  bool pure_host_is_document_block = true;
};

// BLocking categories represent either adblocking levels or separate features
// using the adblocker engine. Rule sources can be enabled or disabled for each
// blocking category and other features can be configured per category. Each
// domain can be assigned a set of blocking categories from wich rule sources
// apply. It's up to the UI to ensure that categories that represent blocking
// levels are not used at the same time for a given domain.
// GENERATED_JAVA_ENUM_PACKAGE: org.vivaldi.browser.adblock
enum class BlockingCategory {
  kFirst = 0,
  kSecurityFirst = kFirst,
  kSecurity = kSecurityFirst,
  kSecurityLast = kSecurity,
  kInternalFirst,
  kInternal = kInternalFirst,
  kInternalLast = kInternal,
  kAdBlockingFirst,
  kAdBlocking1 = kAdBlockingFirst,
  kAdBlocking2,
  kAdBlocking3,
  kAdBlocking4,
  kAdBlocking5,
  kAdBlocking6,
  kAdBlocking7,
  kAdBlocking8,
  kAdBlocking9,
  kAdBlocking10,
  kAdBlocking11,
  kAdBlocking12,
  kAdBlocking13,
  kAdBlockingLast = kAdBlocking13,
  kLast = kAdBlockingLast,
};

using BlockingCategories = base::EnumSet<BlockingCategory,
                                         BlockingCategory::kFirst,
                                         BlockingCategory::kLast>;

template <typename T>
using BlockingCategoryArray = base::EnumArray<T,
                                              BlockingCategory,
                                              BlockingCategory::kFirst,
                                              BlockingCategory::kLast>;

// A group of BlockingCategories. In general, only one blocking category should
// be selected per group.
// GENERATED_JAVA_ENUM_PACKAGE: org.vivaldi.browser.adblock
enum class CategoryGroup {
  kFirst,
  kSecurity = kFirst,
  kInternal,
  kAdBlocking,
  kLast = kAdBlocking
};

template <typename T>
using CategoryGroupArray = base::
    EnumArray<T, CategoryGroup, CategoryGroup::kFirst, CategoryGroup::kLast>;

// This represent a category selection among the categories of a group. It is a
// nullopt if no category is selected, which effectively disables the group.
// This is wrapped in a struct to facilitate type conversion on Android.
struct SelectedCategory {
  bool operator==(const SelectedCategory&) const = default;

  std::optional<BlockingCategory> blocking_category;
};

// The list of selection for each group
using SelectedCategories = CategoryGroupArray<SelectedCategory>;

}  // namespace adblock_filter
#endif  // COMPONENTS_AD_BLOCKER_PUBLIC_CORE_ADBLOCK_TYPES_H_
