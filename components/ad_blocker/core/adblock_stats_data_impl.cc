// Copyright (c) 2026 Vivaldi Technologies AS. All rights reserved

#include "components/ad_blocker/core/adblock_stats_data_impl.h"

namespace adblock_filter {
StatsDataImpl::StatsDataImpl() = default;
StatsDataImpl::~StatsDataImpl() = default;

StatsDataImpl::StatsDataImpl(StatsDataImpl&& other) = default;
StatsDataImpl& StatsDataImpl::operator=(StatsDataImpl&& other) = default;

void StatsDataImpl::AddEntry(const Entry& entry, EntryType type) {
  switch (type) {
    case EntryType::KBlockedForDomain:
      for_domain_entries_.push_back(entry);
      break;
    case EntryType::kBlockedHost:
      host_entries_.push_back(entry);
      break;
  }
}

void StatsDataImpl::SetTotal(RuleSource::Purpose purpose, int64_t total) {
  total_requests_blocked_[purpose] = total;
}

void StatsDataImpl::SetReportingStart(base::Time timestamp) {
  reporting_start_timestamp_ = timestamp;
}

base::Time StatsDataImpl::ReportingStart() const {
  return reporting_start_timestamp_;
}
const StatsData::Entries& StatsDataImpl::ForDomainEntries() const {
  return for_domain_entries_;
}
const StatsData::Entries& StatsDataImpl::HostEntries() const {
  return host_entries_;
}
const RuleSource::PurposeArray<int64_t>& StatsDataImpl::TotalRequestsBlocked()
    const {
  return total_requests_blocked_;
}

}  // namespace adblock_filter
