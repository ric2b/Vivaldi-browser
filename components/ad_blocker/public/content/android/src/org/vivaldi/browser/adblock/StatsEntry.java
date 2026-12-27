// Copyright (c) 2026 Vivaldi Technologies AS. All rights reserved.

package org.vivaldi.browser.adblock;

import org.jni_zero.CalledByNative;
import org.jni_zero.JniType;

import org.chromium.build.annotations.NullMarked;

import java.lang.Integer;
import java.lang.Long;
import java.util.Map;

@NullMarked
class StatsEntry {
    private final long mTotalCount;
    private final String mHost;
    private final Map<@Purpose Integer, Long> mCounts;

    @CalledByNative
    private StatsEntry(@JniType("int64_t") long totalCount, @JniType("std::string") String host,
            @JniType("std::map<adblock_filter::RuleSource::Purpose, int64_t>")
            Map<@Purpose Integer, Long> counts) {
        mTotalCount = totalCount;
        mHost = host;
        mCounts = counts;
    }

    public long getTotalCount() {
        return mTotalCount;
    }

    public String getHost() {
        return mHost;
    }

    public Map<@Purpose Integer, Long> getCounts() {
        return mCounts;
    }
}
