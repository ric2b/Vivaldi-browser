// Copyright (c) 2026 Vivaldi Technologies AS. All rights reserved.

package org.vivaldi.browser.adblock;

import org.jni_zero.CalledByNative;
import org.jni_zero.JniType;

import org.chromium.build.annotations.NullMarked;
import org.chromium.build.annotations.Nullable;
import org.chromium.url.GURL;

import java.lang.Integer;
import java.lang.Long;

@NullMarked
/**
 * Information extracted by the parser in addition to the rules themselves. These include
 * information about the number of rules parsed and metadata from the adblock file comments.
 */
public class ParsedMetadata {
    private final @Nullable GURL mMirroredFrom;
    private final @Nullable GURL mHomepage;
    private final @Nullable GURL mLicense;
    private final @Nullable Integer mExpires;
    private final @Nullable Long mVersion;
    private final int mValidRules;
    private final int mUnsupportedRules;
    private final int mInvalidRules;

    @CalledByNative
    private ParsedMetadata(@Nullable @JniType("std::optional<GURL>") GURL mirroredFrom,
            @Nullable @JniType("std::optional<GURL>") GURL homepage,
            @Nullable @JniType("std::optional<GURL>") GURL license,
            @Nullable @JniType("std::optional<int>") Integer expires,
            @Nullable @JniType("std::optional<int64_t>") Long version, int validRules,
            int unsupportedRules, int invalidRules) {
        mMirroredFrom = mirroredFrom;
        mHomepage = homepage;
        mLicense = license;
        mExpires = expires;
        mVersion = version;
        mValidRules = validRules;
        mUnsupportedRules = unsupportedRules;
        mInvalidRules = invalidRules;
    }

    /**
     * For sources that we mirror (normally all preset sources), the URL from which it was
     * mirrored.
     */
    public @Nullable GURL getMirroredFrom() {
        return mMirroredFrom;
    }

    /**
     * URL pointing to the original website for this list.
     */
    public @Nullable GURL getHomepage() {
        return mHomepage;
    }

    /**
     * URL pointing to licensing info for the list.
     */
    public @Nullable GURL getLicense() {
        return mLicense;
    }

    /**
     * How often the list is refreshed, in hours.
     */
    public @Nullable Integer getExpires() {
        return mExpires;
    }

    /**
     * Version number of the list.
     */
    public @Nullable Long getVersion() {
        return mVersion;
    }

    /**
     * The number of entries in the file that resulted in a rule being compiled.
     */
    public int getValidRules() {
        return mValidRules;
    }

    /**
     * The number of entries in the file that resolved to valid rules that either didn't make
     * sense or are not supported at this time.
     */
    public int getUnsupportedRules() {
        return mUnsupportedRules;
    }

    /**
     * The number of entries in the file that resolved to valid rules that could not be parsed
     * to a rule or were explicitly against the spec.
     */
    public int getInvalidRules() {
        return mInvalidRules;
    }
}
