// Copyright (c) 2026 Vivaldi Technologies AS. All rights reserved.

package org.vivaldi.browser.adblock;

import org.jni_zero.CalledByNative;
import org.jni_zero.JniType;

import org.chromium.build.annotations.NullMarked;

import java.lang.Integer;
import java.lang.Long;
import java.time.Instant;
import java.util.List;
import java.util.Map;

@NullMarked
class StatsData {
    private final Instant mReportingStarts;
    private final List<StatsEntry> mForDomainEntries;
    private final List<StatsEntry> mHostEntries;
    private final Map<@Purpose Integer, Long> mTotalRequestsBlocked;

    @CalledByNative
    StatsData(@JniType("long") long reportingStarts,
            @JniType("std::vector<adblock_filter::StatsData::Entry>")
            List<StatsEntry> forDomainEntries,
            @JniType("std::vector<adblock_filter::StatsData::Entry>") List<StatsEntry> hostEntries,
            @JniType("std::map<adblock_filter::RuleSource::Purpose, int64_t>")
            Map<@Purpose Integer, Long> totalRequestsBlocked) {
        mReportingStarts = Instant.ofEpochMilli(reportingStarts);
        mForDomainEntries = forDomainEntries;
        mHostEntries = hostEntries;
        mTotalRequestsBlocked = totalRequestsBlocked;
    }

    public Instant getReportingStarts() {
        return mReportingStarts;
    }

    public List<StatsEntry> getForDomainEntries() {
        return mForDomainEntries;
    }

    public List<StatsEntry> getHostEntries() {
        return mHostEntries;
    }

    public Map<@Purpose Integer, Long> getTotalRequestsBlocked() {
        return mTotalRequestsBlocked;
    }
}
