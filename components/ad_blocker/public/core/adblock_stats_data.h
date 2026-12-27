// Copyright (c) 2025 Vivaldi Technologies AS. All rights reserved

#ifndef COMPONENTS_AD_BLOCKER_PUBLIC_CORE_ADBLOCK_STATS_DATA_H_
#define COMPONENTS_AD_BLOCKER_PUBLIC_CORE_ADBLOCK_STATS_DATA_H_

#include <string>
#include <vector>
#include "base/time/time.h"
#include "components/ad_blocker/public/core/adblock_rule_source.h"

namespace adblock_filter {

// Data used to report on number of blocked requests.
class StatsData {
 public:
  struct Entry {
    bool operator<(const Entry& other) const;

    // Total number of requests blocked for `host`
    int64_t total_count = 0;

    // Either the host that was blocked, or the host of the website under which
    // the request was blocked.
    std::string host;

    // Number of request blocked for `hosts`, separated by the purpose of the
    // request.
    RuleSource::PurposeArray<int64_t> counts{};
  };
  using Entries = std::vector<Entry>;

  virtual ~StatsData();

  // Returns the first point in time from which we have recorded data that we
  // can report. This is the time at which the counters were first initialized,
  // or the last time they were reset.
  virtual base::Time ReportingStart() const = 0;

  // Counts of how many requests were blocked when loading a given website.
  virtual const Entries& ForDomainEntries() const = 0;

  // Count of how many requests from a host domain were blocked.
  virtual const Entries& HostEntries() const = 0;

  // Grand total of how many requests were blocked, separated by the purpose of
  // the blocked request.
  virtual const RuleSource::PurposeArray<int64_t>& TotalRequestsBlocked()
      const = 0;
};

}  // namespace adblock_filter

#endif  // COMPONENTS_AD_BLOCKER_PUBLIC_CORE_ADBLOCK_STATS_DATA_H_
