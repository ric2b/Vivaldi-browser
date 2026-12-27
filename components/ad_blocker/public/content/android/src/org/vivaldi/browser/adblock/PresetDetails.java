// Copyright (c) 2026 Vivaldi Technologies AS. All rights reserved.

package org.vivaldi.browser.adblock;

import org.jni_zero.CalledByNative;
import org.jni_zero.JniType;

import org.chromium.build.annotations.NullMarked;
import org.chromium.build.annotations.Nullable;

import java.util.BitSet;

@NullMarked
/**
 * Used for preset rule sources, to provide additional details.
 */
public class PresetDetails {
    private final boolean mHasPresetToggleGroup;
    private final @Nullable String mDescription;
    private final BitSet mCountries;
    private final BitSet mLanguages;
    private final BitSet mOtherPurposes;
    private final int mIndex;
    private final @Nullable Boolean mMatchesCurrentLocale;

    @CalledByNative
    private PresetDetails(boolean hasPresetToggleGroup,
            @JniType("std::optional<std::string>") @Nullable String description,
            @JniType("adblock_filter::RuleSource::Countries") BitSet countries,
            @JniType("adblock_filter::RuleSource::Languages") BitSet languages,
            @JniType("adblock_filter::RuleSource::Purposes") BitSet otherPurposes, int index,
            @JniType("std::optional<bool>") @Nullable Boolean matchesCurrentLocale) {
        mHasPresetToggleGroup = hasPresetToggleGroup;
        mDescription = description;
        mCountries = countries;
        mLanguages = languages;
        mOtherPurposes = otherPurposes;
        mIndex = index;
        mMatchesCurrentLocale = matchesCurrentLocale;
    }

    /**
     * This preset is toggled for its whole category group, which means it can only be enabled
     * or disabled for that whole group at once. See AdblockServiceBridge.enableRuleSource.
     */
    public boolean hasToggleGroup() {
        return mHasPresetToggleGroup;
    }

    /**
     * An explanation of what the rule source does.
     */
    public @Nullable String getDescription() {
        return mDescription;
    }

    /**
     * A set of countries that this list is useful for. See the generated enum from
     * RuleSource::Country
     */
    public BitSet getCountries() {
        return (BitSet) mCountries.clone();
    }

    /**
     * A set of languages that this list is useful for. See the generated enum from
     * RuleSource::Language
     */
    public BitSet getLanguages() {
        return (BitSet) mLanguages.clone();
    }

    /**
     * A set of purposes that apply to this list aside its main purpose. See the generated enum
     * from RuleSource::Purpose
     */
    public BitSet getOtherPurposes() {
        return (BitSet) mOtherPurposes.clone();
    }

    /**
     * An index to use for ordering rule sources in the UI. Indices are neither contiguous, nor
     * guaranteed to be stable from one build to the next.
     */
    public int getIndex() {
        return mIndex;
    }

    /**
     * Returns true if this preset is applicable for the locale/region that the user is
     * currently using
     */
    public @Nullable Boolean getMatchesCurrentLocale() {
        return mMatchesCurrentLocale;
    }
}
