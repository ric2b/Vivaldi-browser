// Copyright (c) 2025 Vivaldi Technologies AS. All rights reserved

#ifndef COMPONENTS_AD_BLOCKER_PUBLIC_CORE_ADBLOCK_STATS_STORE_H_
#define COMPONENTS_AD_BLOCKER_PUBLIC_CORE_ADBLOCK_STATS_STORE_H_

#include <memory>

#include "base/functional/callback.h"
#include "components/ad_blocker/public/core/adblock_stats_data.h"

namespace adblock_filter {

using GetStatsDataCallback =
    base::OnceCallback<void(std::unique_ptr<StatsData>)>;

class StatsStore {
 public:
  virtual ~StatsStore();

  // Deletes all ad blocking stats in the store between |begin_time| and
  // |end_time|.
  virtual void ClearStatsData(base::Time begin_time, base::Time end_time) = 0;

  // Retrieves statistics data about blocked URLS, from `begin_time` to
  // `end_time`. See `StatsData`
  virtual void GetStatsData(base::Time begin_time,
                            base::Time end_time,
                            GetStatsDataCallback callback) const = 0;
};

}  // namespace adblock_filter

#endif  // COMPONENTS_AD_BLOCKER_PUBLIC_CORE_ADBLOCK_STATS_STORE_H_
