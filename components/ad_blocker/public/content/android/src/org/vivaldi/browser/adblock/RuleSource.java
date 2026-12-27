// Copyright (c) 2026 Vivaldi Technologies AS. All rights reserved.

package org.vivaldi.browser.adblock;

import org.jni_zero.CalledByNative;
import org.jni_zero.JniType;

import org.chromium.build.annotations.MonotonicNonNull;
import org.chromium.build.annotations.NullMarked;
import org.chromium.build.annotations.Nullable;

import java.lang.Integer;
import java.lang.Long;
import java.time.Instant;
import java.util.BitSet;

@NullMarked
/**
 * Information about a loaded rule source, including its fetching status and metadata retrieved
 * when extracting rules from it."
 */
public class RuleSource {
    private final long mId;
    private final String mLocation;
    private final RuleSourceSettings mSettings;
    private final @CategoryGroup int mCategoryGroup;
    private final BitSet mEnabledForCategories;
    private final @Purpose int mPurpose;
    private final String mTitle;
    private final @Nullable ParsedMetadata mParsedMetadata;
    private final @Nullable PresetDetails mPresetDetails;
    private final @Nullable Instant mLastUpdateTime;
    private final @Nullable @DownloadResult Integer mDownloadResult;
    private final @Nullable @ReadResult Integer mReadResult;
    private final @ErrorLevel int mErrorLevel;
    private final boolean mIsFetching;

    @CalledByNative
    private RuleSource(long id, @JniType("std::string") String location,
            @JniType("adblock_filter::RuleSourceSettings") RuleSourceSettings settings,
            @JniType("adblock_filter::CategoryGroup") int categoryGroup,
            @JniType("adblock_filter::BlockingCategories") BitSet enabledForCategories,
            @JniType("adblock_filter::RuleSource::Purpose") @Purpose int Purpose,
            @JniType("std::string") String title, @Nullable ParsedMetadata parsedMetadata,
            @Nullable PresetDetails presetDetails,
            @Nullable @JniType("std::optional<int64_t>") Long lastUpdateTime,
            @Nullable @JniType("std::optional<adblock_filter::RuleSource::DownloadResult>")
            @DownloadResult Integer downloadResult,
            @Nullable @JniType("std::optional<adblock_filter::RuleSource::ReadResult>")
            @ReadResult Integer readResult,
            @JniType("adblock_filter::RuleSource::ErrorLevel") int errorLevel, boolean isFetching) {
        mId = id;
        mLocation = location;
        mSettings = settings;
        mCategoryGroup = categoryGroup;
        mEnabledForCategories = enabledForCategories;
        mPurpose = Purpose;
        mTitle = title;
        mParsedMetadata = parsedMetadata;
        mPresetDetails = presetDetails;
        mLastUpdateTime = lastUpdateTime != null ? Instant.ofEpochMilli(lastUpdateTime): null;
        mDownloadResult = downloadResult;
        mReadResult = readResult;
        mErrorLevel = errorLevel;
        mIsFetching = isFetching;
    }

    /** Identifier. Used throughout the API to refer through this rule source. */
    public long getId() {
        return mId;
    }

    /**
     * Either the url or the path to the file that was used to create this source.
     */
    public String getLocation() {
        return mLocation;
    }

    /**
     * See RuleSourceSettings
     */
    public RuleSourceSettings getSettings() {
        return mSettings;
    }

    /**
     * Which group of blocking categories this rule source should be shown for.
     */
    public @CategoryGroup int getCategoryGroup() {
        return mCategoryGroup;
    }

    /**
     * Which set of BlockingCategory this source is enabled for.
     */
    public BitSet getEnabledForCategories() {
        return (BitSet) mEnabledForCategories.clone();
    }

    /**
     * Which sort of things does this list block.
     */
    public @Purpose int getPurpose() {
        return mPurpose;
    }

    /**
     * Returns the fetched title of the list, possibly with annotations for localized or preset
     * lists. If the title could not be fetched, a fallback is provided for presets. Otherwise, this
     * returns the same string as `getLocation`.
     */
    public String getTitle() {
        return mTitle;
    }

    /**
     * See the ParsedMetadata class. Null if this is not a source was never successfully parsed.
     */
    public @Nullable ParsedMetadata getParsedMetadata() {
        // This cannot be modified and therefore, we do not clone it.
        return mParsedMetadata;
    }

    /**
     * See the PresetDetails class. Null if this is not a preset.  (So can be used to test if this
     * is a preset.)
     */
    public @Nullable PresetDetails getPresetDetails() {
        // This cannot be modified and therefore, we do not clone it.
        return mPresetDetails;
    }

    /**
     * The last time the source was successfully fetched and the corresponding rules updated.
     */
    public @Nullable Instant getLastUpdateTime() {
        return mLastUpdateTime;
    }

    /**
     * The result of the last fetch attempt.
     */
    public @Nullable @DownloadResult Integer getDownloadResult() {
        return mDownloadResult != null ? mDownloadResult.intValue() : null;
    }

    /**
     * The result of the last parsing attempt, following a successful fetch.
     */
    public @Nullable @ReadResult Integer getReadResult() {
        return mReadResult != null ? mReadResult.intValue() : null;
    }

    /**
     * Summarizes last_download_result and last_read_result. This can be used for an easy visual
     * indicator. last_download_result and last_read_result should provide details about the actual
     * issues.
     */
    public @ErrorLevel int getErrorLevel() {
        return mErrorLevel;
    }

    /**
     * Whether fetching of the rule source is in progress.
     */
    public boolean isFetching() {
        return mIsFetching;
    }
}
