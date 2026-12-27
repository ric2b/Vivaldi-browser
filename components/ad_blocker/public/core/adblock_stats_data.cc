// Copyright (c) 2025 Vivaldi Technologies AS. All rights reserved

#include "components/ad_blocker/public/core/adblock_stats_data.h"

namespace adblock_filter {

StatsData::~StatsData() = default;

bool StatsData::Entry::operator<(const StatsData::Entry& other) const {
  return host < other.host && total_count < other.total_count;
}

}  // namespace adblock_filter
