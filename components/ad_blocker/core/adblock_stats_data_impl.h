// Copyright (c) 2026 Vivaldi Technologies AS. All rights reserved

#ifndef COMPONENTS_AD_BLOCKER_CORE_ADBLOCK_STATS_DATA_IMPL_H_
#define COMPONENTS_AD_BLOCKER_CORE_ADBLOCK_STATS_DATA_IMPL_H_

#include "base/time/time.h"
#include "components/ad_blocker/public/core/adblock_stats_data.h"

namespace adblock_filter {

class StatsDataImpl : public StatsData {
 public:
  enum class EntryType {
    KBlockedForDomain,
    kBlockedHost,
  };

  StatsDataImpl();
  ~StatsDataImpl() override;

  StatsDataImpl(StatsDataImpl&& other);
  StatsDataImpl& operator=(StatsDataImpl&& other);

  void AddEntry(const Entry& entry, EntryType type);
  void SetTotal(RuleSource::Purpose purpose, int64_t total);
  void SetReportingStart(base::Time timestamp);

  /* Implementing StatsData */
  base::Time ReportingStart() const override;
  const Entries& ForDomainEntries() const override;
  const Entries& HostEntries() const override;
  const RuleSource::PurposeArray<int64_t>& TotalRequestsBlocked()
      const override;

 private:
  base::Time reporting_start_timestamp_;
  Entries for_domain_entries_;
  Entries host_entries_;
  RuleSource::PurposeArray<int64_t> total_requests_blocked_{0};
};

}  // namespace adblock_filter

#endif  // COMPONENTS_AD_BLOCKER_CORE_ADBLOCK_STATS_DATA_IMPL_H_
