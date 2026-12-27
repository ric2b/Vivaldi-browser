// Copyright (c) 2026 Vivaldi Technologies AS. All rights reserved.

package org.vivaldi.browser.adblock;

import org.jni_zero.CalledByNative;
import org.jni_zero.JNINamespace;
import org.jni_zero.JniType;
import org.jni_zero.NativeMethods;

import org.chromium.base.Callback;
import org.chromium.base.ObserverList;
import org.chromium.build.annotations.MonotonicNonNull;
import org.chromium.build.annotations.NullMarked;
import org.chromium.build.annotations.Nullable;
import org.chromium.content_public.browser.WebContents;
import org.chromium.url.Origin;

import java.lang.Integer;
import java.lang.Long;
import java.lang.annotation.Retention;
import java.lang.annotation.RetentionPolicy;
import java.time.Instant;
import java.util.ArrayList;
import java.util.BitSet;
import java.util.HashMap;
import java.util.List;
import java.util.Map;

@NullMarked
@JNINamespace("adblock_filter")
public class AdblockServiceBridge {
    public interface LoadingObserver {
        void onAdblockServiceLoaded();
    }

    public interface Observer {
        /**
         * A rule source was added, or the properties of a rule source have been updated. Either
         * because a fetch started or completed.
         */
        void onRuleSourceUpdated(long sourceId);

        /**
         * The rule source with the given id was removed.
         */
        void onRuleSourceDeleted(long sourceId);

        /**
         * The name of a blocking category name did change. If name is null, the category should be
         * considered to be removed (hidden from the user).
         */
        void onBlockingCategoryNameChanged(
                @BlockingCategory int category, boolean wasAdded, @Nullable String name);

        /**
         * The description of a blocking category name did change.
         */
        void onBlockingCategoryDescriptionChanged(
                @BlockingCategory int category, String description);

        /**
         * The blocking category applying to all domains without override has changed in the given
         * group.
         */
        void onGlobalBlockingCategoryChanged(@CategoryGroup int group, SelectedCategory category);

        /**
         * The blocking category applying to a domain has changed in a given group, or the override
         * was removed. Both the domain and the category will be null if all overrides were cleared
         * in that group.
         */
        void onBlockingCategoryOverridesChanged(@CategoryGroup int group, @Nullable String domain,
                @Nullable SelectedCategory category);

        /**
         * Whole web page blocking was enabled or disabled for one or more blocking categories.
         */
        void onDocumentBlockingCategoriesChanged(BitSet categories);

        /**
         * Blocking of whole we page was overriden or ceased to be overriden for a domain. Both
         * `doOverride` and `domain` will be null if all overrides were cleared.
         */
        void onDocumentBlockingOverridesChanged(@Nullable String domain,
                @Nullable @DocumentBlockingOverrideType Integer doOverride);

        /**
         * Blocking of first party requests was enabled or disabled for one or more blocking
         * categories.
         */
        void onFirstPartyBlockingCategoriesChanged(BitSet categories);

        /**
         * Blocking of first party requests was overriden or ceased to be overriden for a  domain.
         * The domain will be null if all overrides were cleared.
         */
        void onFirstPartyBlockingOverridesChanged(@Nullable String domain, boolean doOverride);

        /**
         * Some requests have been blocked on the given tabs. Fired at most once per second.
         */
        void onNewBlockedUrlsReported(List<WebContents> tabsWithNewBlocks);

        /**
         * The website on which ad attribution is allowed has changed for a given tab. This also
         * fires when ad attribution is enabled or disabled for this tab.
         */
        void onAllowAttributionChanged(WebContents webContents);

        /**
         * some trackers that are necessary for ad attribution have been let through on the given
         * the given tabs.
         */
        void onNewAttributionTrackerAllowed(List<WebContents> tabsWithNewAttributionTrackers);
    }

    private final long mNativeAdblockServiceBridge;
    private boolean mLoaded;
    private @Nullable AddSourceException mLastAddRuleSourceException;

    private final ObserverList<Observer> mObservers = new ObserverList<>();
    private final ObserverList<LoadingObserver> mLoadingObservers = new ObserverList<>();

    public void addObserver(Observer observer) {
        mObservers.addObserver(observer);
    }

    public void removeObserver(Observer observer) {
        mObservers.removeObserver(observer);
    }

    public void addLoadingObserver(LoadingObserver observer) {
        mLoadingObservers.addObserver(observer);
    }

    public void removeLoadingObserver(LoadingObserver observer) {
        mLoadingObservers.removeObserver(observer);
    }

    private void checkLoaded() {
        if (!mLoaded) {
            throw new IllegalStateException("Adblocker service is not yet fully loaded");
        }
    }

    /**
     * Returns whether the service has completed loading. The adblocker cannot be configured before
     * loading is complete.
     */
    public boolean isLoaded() {
        return mLoaded;
    }

    /**
     * Gives a name to a specific ad blocking category. Providing a null name causes the category to
     * be removed from the list available for the UI. Providing a null blocking category is
     * equivalent to using the first possible removed category. in the UI. If both are null, this is
     * a(n expensive) no-op. When setting the name for a removed category, it will be moved at the
     * end of the list provided for the UI.
     */
    public void setAdBlockingCategoryName(
            @Nullable @BlockingCategory Integer blockingCategory, @Nullable String name) {
        checkLoaded();
        AdblockServiceBridgeJni.get().setAdBlockingCategoryName(
                mNativeAdblockServiceBridge, blockingCategory, name);
    }

    public void setAdBlockingCategoryDescription(
            @BlockingCategory Integer blockingCategory, String description) {
        checkLoaded();
        AdblockServiceBridgeJni.get().setAdBlockingCategoryDescription(
                mNativeAdblockServiceBridge, blockingCategory, description);
    }

    /**
     * Obtains the UI details for each blocking category that are part of `group`. The categories
     * are listed in the order in which they should appear in the UI.
     */
    public List<BlockingCategoryDetails> getBlockingCategoryDetails(@CategoryGroup int group) {
        checkLoaded();
        return AdblockServiceBridgeJni.get().getBlockingCategoryDetails(
                mNativeAdblockServiceBridge, group);
    }

    /**
     * Bring the enabled/disabled state of preset rule sources back to its initial state (before
     * customizations), for a given `blockingCategory`. If  `disableCustomSources` is true, then
     * non-preset sources will all be disabled also.
     */
    public void resetBlockingCategoryPresets(
            @BlockingCategory int blockingCategory, boolean disableCustomSources) {
        checkLoaded();
        AdblockServiceBridgeJni.get().resetBlockingCategoryPresets(
                mNativeAdblockServiceBridge, blockingCategory, disableCustomSources);
    }

    /**
     * Adds a custom rule source, with the provided location, settings and purpose. It will be added
     * to the AdBlocking preset group and enabled for the specified categories.
     */
    public long addRuleSource(String location, boolean locationIsFile,
            @Nullable @BlockingCategory Integer enableForCategory,
            @Nullable RuleSourceSettings settings, @Nullable @Purpose Integer purpose)
            throws AddSourceException {
        checkLoaded();
        Long sourceId = AdblockServiceBridgeJni.get().addRuleSource(mNativeAdblockServiceBridge,
                location, locationIsFile, enableForCategory, settings, purpose);

        AddSourceException lastAddRuleSourceException = mLastAddRuleSourceException;
        mLastAddRuleSourceException = null;

        assert (sourceId == null) == (lastAddRuleSourceException != null);
        if (sourceId != null) {
            return sourceId;
        }
        throw lastAddRuleSourceException;
    }

    /**
     * Removes the custom rule source with the provided id. Preset rule sources cannot be removed.
     */
    public void deleteRuleSource(long sourceId) {
        checkLoaded();
        AdblockServiceBridgeJni.get().deleteRuleSource(mNativeAdblockServiceBridge, sourceId);
    }

    /**
     * Returns a map of all known rule sources, keyed by their id.
     */
    public Map<Long, RuleSource> getRuleSources() {
        checkLoaded();
        return AdblockServiceBridgeJni.get().getRuleSources(mNativeAdblockServiceBridge);
    }

    /**
     * Returns the rule source matching the given id, or null if no matching id is found.
     */
    public @Nullable RuleSource getRuleSource(long sourceId) {
        checkLoaded();
        return AdblockServiceBridgeJni.get().getRuleSource(mNativeAdblockServiceBridge, sourceId);
    }

    /**
     * Trigger an immediate attempt to download an updated version of the list. If a download was
     * already in progress, its result will be used and a new one won't be triggered
     */
    public void fetchRuleSourceNow(long sourceId) {
        checkLoaded();
        AdblockServiceBridgeJni.get().fetchRuleSourceNow(mNativeAdblockServiceBridge, sourceId);
    }

    /**
     * Indicates the sort of things blocked by the given rule source, so that it can be reflected in
     * stats. This won't do anything for preset lists.
     */

    public void setRuleSourcePurpose(long sourceId, @Purpose int purpose) {
        checkLoaded();
        AdblockServiceBridgeJni.get().setRuleSourcePurpose(
                mNativeAdblockServiceBridge, sourceId, purpose);
    }

    /**
     * Changes the settings used when parsing the given rule source. This will cause the rule source
     * to be re-parsed and recompiled.
     */
    public void setRuleSourceSettings(long sourceId, RuleSourceSettings settings) {
        checkLoaded();
        AdblockServiceBridgeJni.get().setRuleSourceSettings(
                mNativeAdblockServiceBridge, sourceId, settings);
    }

    /**
     * Ensures the rule source is active, either generally, or for the given category. For sources
     * where HasPresetToggleGroup() is true, blockingCategory must be null. For other sources, it
     * must be present and indicate which blocking category the source should be enabled for.
     */
    public void enableRuleSource(
            long sourceId, @Nullable @BlockingCategory Integer blockingCategory) {
        checkLoaded();
        AdblockServiceBridgeJni.get().enableRuleSource(
                mNativeAdblockServiceBridge, sourceId, blockingCategory);
    }

    /**
     * Ensures the rule source is active, either generally, or for the given category. For sources
     * where HasPresetToggleGroup() is true, blockingCategory must be null. For other sources, it
     * must be present and indicate which blocking category the source should be disabled for.
     */
    public void disableRuleSource(
            long sourceId, @Nullable @BlockingCategory Integer blockingCategory) {
        checkLoaded();
        AdblockServiceBridgeJni.get().disableRuleSource(
                mNativeAdblockServiceBridge, sourceId, blockingCategory);
    }

    /**
     * Sets the selected `category` in a given `group`. This selection applies to all domains which
     * have no override for the same group. The category must be part of that group unless it is an
     * empty selection. The rule sources enabled for this blocking category will be used when
     * filtering requests or hiding elements on those domains.
     */
    public void setGlobalBlockingCategory(@CategoryGroup int group, SelectedCategory category) {
        checkLoaded();
        AdblockServiceBridgeJni.get().setGlobalBlockingCategory(
                mNativeAdblockServiceBridge, group, category);
    }

    /**
     * Obtains the list of which blocking category is selected for each group. This category applies
     * by default to all domains which have no override for the same group.
     */
    public Map<@CategoryGroup Integer, SelectedCategory> getGlobalBlockingCategories() {
        checkLoaded();
        return AdblockServiceBridgeJni.get().getGlobalBlockingCategories(
                mNativeAdblockServiceBridge);
    }

    /**
     * Select a different blocking `category` for a given `domain` and `group`. A null category
     * parameter removes the override for the group. The selected category must be valid for the
     * group unless it is an empty selection. This method fails if `domain` is not a valid domain.
     */
    public boolean setBlockingCategoryOverride(
            String domain, @CategoryGroup int group, @Nullable SelectedCategory category) {
        checkLoaded();
        return AdblockServiceBridgeJni.get().setBlockingCategoryOverride(
                mNativeAdblockServiceBridge, domain, group, category);
    }

    /**
     * Obtains the list of all overrides set by setBlockingCategoriesOverride for a given group.
     */
    public Map<String, SelectedCategory> getAllBlockingCategoryOverrides(@CategoryGroup int group) {
        checkLoaded();
        return AdblockServiceBridgeJni.get().getAllBlockingCategoryOverrides(
                mNativeAdblockServiceBridge, group);
    }

    /**
     *  Remove all overrides set by SetBlockingCategoriesOverride within a given
     *  group.
     */
    public void removeAllBlockingCategoryOverrides(@CategoryGroup int group) {
        checkLoaded();
        AdblockServiceBridgeJni.get().removeAllBlockingCategoryOverrides(
                mNativeAdblockServiceBridge, group);
    }

    /***
     * Retrieves which blocking categories apply for an origin, for each group, based on the global
     * ones and overrides.
     */
    public Map<@CategoryGroup Integer, SelectedCategory> getBlockingCategoriesForOrigin(
            Origin origin) {
        checkLoaded();
        return AdblockServiceBridgeJni.get().getBlockingCategoriesForOrigin(
                mNativeAdblockServiceBridge, origin);
    }

    /**
     * Enable blocking of whole web pages for the specifid blocking category.
     */
    public void enableDocumentBlockingForCategory(@BlockingCategory int blockingCategory) {
        checkLoaded();
        AdblockServiceBridgeJni.get().enableDocumentBlockingForCategory(
                mNativeAdblockServiceBridge, blockingCategory);
    }

    /**
     * Disable blocking of whole web pages for the specifid blocking category.
     */
    public void disableDocumentBlockingForCategory(@BlockingCategory int blockingCategory) {
        checkLoaded();
        AdblockServiceBridgeJni.get().disableDocumentBlockingForCategory(
                mNativeAdblockServiceBridge, blockingCategory);
    }

    /**
     * Get the list of categories for which whole web page will be blocked.
     */
    public BitSet getDocumentBlockingCategories() {
        checkLoaded();
        return AdblockServiceBridgeJni.get().getDocumentBlockingCategories(
                mNativeAdblockServiceBridge);
    }

    /**
     * Override blocking of whole web pages for a specific domain. An override means that pages from
     * this domain will not be blocked. Note that this cannot set or remove temporary overrides.
     * This method fails if `domain` is not a valid domain.
     */
    public boolean setDocumentBlockingOverride(String domain, boolean doOverride) {
        checkLoaded();
        return AdblockServiceBridgeJni.get().setDocumentBlockingOverride(
                mNativeAdblockServiceBridge, domain, doOverride);
    }

    /**
     * Obtains the list of all overrides set by setDocumentBlockingOverride. This does not
     * retrieve temporary overrides.
     */
    public List<String> getAllDocumentBlockingOverrides() {
        checkLoaded();
        return AdblockServiceBridgeJni.get().getAllDocumentBlockingOVerrides(
                mNativeAdblockServiceBridge);
    }

    /**
     * Removes all overrides set by setDocumentBlockingOverride. This does not remove temporary
     * overrides.
     */
    public void removeAllDocumentBlockingOverrides() {
        checkLoaded();
        AdblockServiceBridgeJni.get().removeAllDocumentBlockingOverrides(
                mNativeAdblockServiceBridge);
    }

    /**
     * Retrieves whether whole web page blocking is overriden for a given origin.
     */
    public @DocumentBlockingOverrideType @Nullable Integer getDocumentBlockingOverrideForOrigin(
            Origin origin) {
        checkLoaded();
        return AdblockServiceBridgeJni.get().getDocumentBlockingOverrideForOrigin(
                mNativeAdblockServiceBridge, origin);
    }

    /**
     * Enable blocking of first party requests for the specifid blocking category.
     */
    public void enableFirstPartyBlockingForCategory(@BlockingCategory int blockingCategory) {
        checkLoaded();
        AdblockServiceBridgeJni.get().enableFirstPartyBlockingForCategory(
                mNativeAdblockServiceBridge, blockingCategory);
    }

    /**
     * Disable blocking of first party requests for the specifid blocking category.
     */
    public void disableFirstPartyBlockingForCategory(@BlockingCategory int blockingCategory) {
        checkLoaded();
        AdblockServiceBridgeJni.get().disableFirstPartyBlockingForCategory(
                mNativeAdblockServiceBridge, blockingCategory);
    }

    /**
     * Get the list of categories for which first party requests will be blocked.
     */
    public BitSet getFirstPartyBlockingCategories() {
        checkLoaded();
        return AdblockServiceBridgeJni.get().getFirstPartyBlockingCategories(
                mNativeAdblockServiceBridge);
    }

    /**
     * Override blocking of first party requests for a specific domain. An override means that first
     * party requests will not be blocked on this domain. This method fails if `domain` is not a
     * valid domain.
     */
    public boolean setFirstPartyBlockingOverride(String domain, boolean doOverride) {
        checkLoaded();
        return AdblockServiceBridgeJni.get().setFirstPartyBlockingOverride(
                mNativeAdblockServiceBridge, domain, doOverride);
    }

    /**
     * Obtains the list of all overrides set by setFirstPartyBlockingOverride.
     */
    public List<String> getAllFirstPartyBlockingOVerrides() {
        checkLoaded();
        return AdblockServiceBridgeJni.get().getAllFirstPartyBlockingOVerrides(
                mNativeAdblockServiceBridge);
    }

    /**
     * Removes all overrides set by setFirstPartyBlockingOverride.
     */
    public void removeAllFirstPartyBlockingOverrides() {
        checkLoaded();
        AdblockServiceBridgeJni.get().removeAllFirstPartyBlockingOverrides(
                mNativeAdblockServiceBridge);
    }

    /**
     * Retrieves whether blocking of first party requests is overriden for a given origin.
     */
    public boolean getFirstPartyBlockingOverrideForOrigin(Origin origin) {
        checkLoaded();
        return AdblockServiceBridgeJni.get().getFirstPartyBlockingOverrideForOrigin(
                mNativeAdblockServiceBridge, origin);
    }

    /**
     * Gets the list of urls that were blocked and how many times they were blocked on the
     * currently loaded page for the given webContents and by rule lists with the given purpose. The
     * null entry of the outer map gives the total amount of urls blocked across all domains. The
     * null entry of the inner map gives the total amount of urls blocked across all purposes.
     */
    public Map<@Nullable @Purpose Integer, Map<@Nullable String, Long>> getBlockedUrlsInfo(
            WebContents webContents) {
        checkLoaded();
        return AdblockServiceBridgeJni.get().getBlockedUrlsInfo(
                mNativeAdblockServiceBridge, webContents);
    }

    /**
     * Gets the current website for which ad attribution is enabled on this tab. Trackers may be
     * allowed through so long as the tab is on this domain.
     */
    public String getAdAtributionDomain(WebContents webContents) {
        checkLoaded();
        return AdblockServiceBridgeJni.get().getAdAtributionDomain(
                mNativeAdblockServiceBridge, webContents);
    }

    /**
     * Whether we believe this tab is on the same domain as the one returned by
     * GetCurrentAdLandingDomain(). If it is, ad attribution trackers may be allowed.
     */
    public boolean isAdAttributionActive(WebContents webContents) {
        checkLoaded();
        return AdblockServiceBridgeJni.get().isAdAttributionActive(
                mNativeAdblockServiceBridge, webContents);
    }

    /**
     * Gets a list of tracker urls that were allowed to load as part of ad attribution on the given
     * tab.
     */
    public List<String> getAllowedAdAttributionTrackers(WebContents webContents) {
        checkLoaded();
        return AdblockServiceBridgeJni.get().getAllowedAdAttributionTrackers(
                mNativeAdblockServiceBridge, webContents);
    }

    /**
     * Returns whether a rule from a partner list disabled the adblocker for the whole page.
     */
    public boolean isShowingPartnerAds(WebContents web_contents) {
        checkLoaded();
        return AdblockServiceBridgeJni.get().isShowingPartnerAds(
                mNativeAdblockServiceBridge, web_contents);
    }

    public void getStatsData(Instant beginTime, Instant endTime, Callback<StatsData> callback) {
        checkLoaded();
        AdblockServiceBridgeJni.get().getStatsData(mNativeAdblockServiceBridge,
                beginTime.toEpochMilli(), endTime.toEpochMilli(), callback);
    }

    public void clearStatsData(Instant beginTime, Instant endTime) {
        checkLoaded();
        AdblockServiceBridgeJni.get().clearStatsData(
                mNativeAdblockServiceBridge, beginTime.toEpochMilli(), endTime.toEpochMilli());
    }

    public static Map<@Purpose Integer, String> getPurposeNames() {
        return AdblockServiceBridgeJni.get().getPurposeNames();
    }

    @CalledByNative
    private AdblockServiceBridge(long nativeAdblockServiceBridge) {
        mNativeAdblockServiceBridge = nativeAdblockServiceBridge;
        mLoaded = false;
    }

    @CalledByNative
    private void onAdblockServiceLoaded() {
        mLoaded = true;
        for (LoadingObserver observer : mLoadingObservers) {
            observer.onAdblockServiceLoaded();
        }
    }

    @CalledByNative
    private void onBlockingCategoryNameChanged(
            @JniType("adblock_filter::BlockingCategory") @BlockingCategory int blockingCategory,
            boolean wasAdded, @Nullable @JniType("std::optional<std::string>") String name) {
        for (Observer observer : mObservers) {
            observer.onBlockingCategoryNameChanged(blockingCategory, wasAdded, name);
        }
    }

    @CalledByNative
    private void onBlockingCategoryDescriptionChanged(
            @JniType("adblock_filter::BlockingCategory") @BlockingCategory int blockingCategory,
            @JniType("std::string") String description) {
        for (Observer observer : mObservers) {
            observer.onBlockingCategoryDescriptionChanged(blockingCategory, description);
        }
    }

    @CalledByNative
    private void onRuleSourceUpdated(long sourceId) {
        for (Observer observer : mObservers) {
            observer.onRuleSourceUpdated(sourceId);
        }
    }

    @CalledByNative
    private void onRuleSourceDeleted(long sourceId) {
        for (Observer observer : mObservers) {
            observer.onRuleSourceDeleted(sourceId);
        }
    }

    @CalledByNative
    private void onGlobalBlockingCategoryChanged(
            @JniType("adblock_filter::CategoryGroup") @CategoryGroup int group,
            @JniType("adblock_filter::SelectedCategory") SelectedCategory category) {
        for (Observer observer : mObservers) {
            observer.onGlobalBlockingCategoryChanged(group, category);
        }
    }

    @CalledByNative
    private void onBlockingCategoryOverridesChanged(
            @JniType("adblock_filter::CategoryGroup") @CategoryGroup int group,
            @Nullable @JniType("std::optional<std::string>") String domain,
            @JniType("std::optional<adblock_filter::SelectedCategory>")
            @Nullable SelectedCategory category) {
        for (Observer observer : mObservers) {
            observer.onBlockingCategoryOverridesChanged(group, domain, category);
        }
    }

    @CalledByNative
    private void onDocumentBlockingCategoriesChanged(
            @JniType("adblock_filter::BlockingCategories") BitSet blockingCategories) {
        for (Observer observer : mObservers) {
            observer.onDocumentBlockingCategoriesChanged(blockingCategories);
        }
    }

    @CalledByNative
    private void onDocumentBlockingOverridesChanged(
            @JniType("std::optional<std::string>") @Nullable String domain,
            @JniType("std::optional<adblock_filter::RuleManager::DocumentBlockingOverrideType>")
            @Nullable @DocumentBlockingOverrideType Integer doOverride) {
        for (Observer observer : mObservers) {
            observer.onDocumentBlockingOverridesChanged(domain, doOverride);
        }
    }

    @CalledByNative
    private void onFirstPartyBlockingCategoriesChanged(
            @JniType("adblock_filter::BlockingCategories") BitSet blockingCategories) {
        for (Observer observer : mObservers) {
            observer.onFirstPartyBlockingCategoriesChanged(blockingCategories);
        }
    }

    @CalledByNative
    private void onFirstPartyBlockingOverridesChanged(
            @Nullable @JniType("std::optional<std::string>") String domain, boolean doOverride) {
        for (Observer observer : mObservers) {
            observer.onFirstPartyBlockingOverridesChanged(domain, doOverride);
        }
    }

    @CalledByNative
    private void onNewBlockedUrlsReported(
            @JniType("std::vector<content::WebContents*>") List<WebContents> tabs) {
        for (Observer observer : mObservers) {
            observer.onNewBlockedUrlsReported(tabs);
        }
    }

    @CalledByNative
    private void onAllowAttributionChanged(@JniType("content::WebContents*") WebContents tab) {
        for (Observer observer : mObservers) {
            observer.onAllowAttributionChanged(tab);
        }
    }

    @CalledByNative
    private void onNewAttributionTrackerAllowed(
            @JniType("std::vector<content::WebContents*>") List<WebContents> tabs) {
        for (Observer observer : mObservers) {
            observer.onNewAttributionTrackerAllowed(tabs);
        }
    }

    @CalledByNative
    private void onAddSourceError(@JniType("std::string") String error) {
        mLastAddRuleSourceException = new AddSourceException(error);
    }

    @NativeMethods
    interface Natives {
        void setAdBlockingCategoryName(long nativeAdblockServiceBridge,
                @JniType("std::optional<adblock_filter::BlockingCategory>") @Nullable
                @BlockingCategory Integer blockingCategory,
                @Nullable @JniType("std::optional<std::string>") String name);

        void setAdBlockingCategoryDescription(long nativeAdblockServiceBridge,
                @JniType("adblock_filter::BlockingCategory")
                @BlockingCategory Integer blockingCategory,
                @JniType("std::string") String description);

        @JniType("std::vector<adblock_filter::RuleManager::BlockingCategoryDetails>")
        List<BlockingCategoryDetails> getBlockingCategoryDetails(long nativeAdblockServiceBridge,
                @JniType("adblock_filter::CategoryGroup") @CategoryGroup int group);

        void resetBlockingCategoryPresets(long nativeAdblockServiceBridge,
                @JniType("adblock_filter::BlockingCategory") @BlockingCategory int blockingCategory,
                boolean disableCustomSources);

        @Nullable
        @JniType("std::optional<int64_t>")
        Long addRuleSource(long nativeAdblockServiceBridge, @JniType("std::string") String location,
                boolean locationIsFile,
                @Nullable @JniType("std::optional<adblock_filter::BlockingCategory>")
                @BlockingCategory Integer enableForCategory,
                @Nullable @JniType("std::optional<adblock_filter::RuleSourceSettings>")
                RuleSourceSettings settings,
                @Nullable @JniType("std::optional<adblock_filter::RuleSource::Purpose>")
                @Purpose Integer purpose);

        void deleteRuleSource(long nativeAdblockServiceBridge, long sourceId);

        @JniType("std::map<int64_t, const RuleSource&>")
        Map<Long, RuleSource> getRuleSources(long nativeAdblockServiceBridge);

        @JniType("RuleSource*")
        RuleSource getRuleSource(long nativeAdblockServiceBridge, long sourceId);

        void fetchRuleSourceNow(long nativeAdblockServiceBridge, long sourceId);

        void setRuleSourcePurpose(long nativeAdblockServiceBridge, long sourceId,
                @JniType("adblock_filter::RuleSource::Purpose") @Purpose int purpose);

        void setRuleSourceSettings(long nativeAdblockServiceBridge, long sourceId,
                @JniType("adblock_filter::RuleSourceSettings") RuleSourceSettings settings);

        void enableRuleSource(long nativeAdblockServiceBridge, long sourceId,
                @JniType("std::optional<adblock_filter::BlockingCategory>") @Nullable
                @BlockingCategory Integer blockingCategory);

        void disableRuleSource(long nativeAdblockServiceBridge, long sourceId,
                @JniType("std::optional<adblock_filter::BlockingCategory>") @Nullable
                @BlockingCategory Integer blockingCategory);

        void setGlobalBlockingCategory(long nativeAdblockServiceBridge,
                @JniType("adblock_filter::CategoryGroup") @CategoryGroup int group,
                @JniType("adblock_filter::SelectedCategory") SelectedCategory category);

        @JniType("std::map<adblock_filter::CategoryGroup adblock_filter::SelectedCategory")
        Map<@CategoryGroup Integer, SelectedCategory> getGlobalBlockingCategories(
                long nativeAdblockServiceBridge);

        @JniType("bool")
        boolean setBlockingCategoryOverride(long nativeAdblockServiceBridge,
                @JniType("std::string") String domain,
                @JniType("adblock_filter::CategoryGroup") @CategoryGroup int group,
                @JniType("std::optional<adblock_filter::SelectedCategory>")
                @Nullable SelectedCategory categories);

        @JniType("std::map<std::string, SelectedCategory>")
        Map<String, SelectedCategory> getAllBlockingCategoryOverrides(
                long nativeAdblockServiceBridge,
                @JniType("adblock_filter::CategoryGroup") @CategoryGroup int group);

        void removeAllBlockingCategoryOverrides(long nativeAdblockServiceBridge,
                @JniType("adblock_filter::CategoryGroup") @CategoryGroup int group);

        @JniType("std::map<adblock_filter::CategoryGroup adblock_filter::SelectedCategory")
        Map<@CategoryGroup Integer, SelectedCategory> getBlockingCategoriesForOrigin(
                long nativeAdblockServiceBridge, @JniType("url::Origin") Origin origin);

        void enableDocumentBlockingForCategory(long nativeAdblockServiceBridge,
                @JniType("adblock_filter::BlockingCategory") @BlockingCategory int category);

        void disableDocumentBlockingForCategory(long nativeAdblockServiceBridge,
                @JniType("adblock_filter::BlockingCategory") @BlockingCategory int category);

        @JniType("adblock_filter::BlockingCategories")
        BitSet getDocumentBlockingCategories(long nativeAdblockServiceBridge);

        @JniType("bool")
        boolean setDocumentBlockingOverride(long nativeAdblockServiceBridge,
                @JniType("std::string") String domain, boolean doOverride);

        @JniType("std::vector<std::string>")
        List<String> getAllDocumentBlockingOVerrides(long nativeAdblockServiceBridge);

        void removeAllDocumentBlockingOverrides(long nativeAdblockServiceBridge);

        @JniType("std::optional<adblock_filter::RuleManager::DocumentBlockingOverrideType>")
        @Nullable
        @DocumentBlockingOverrideType
        Integer getDocumentBlockingOverrideForOrigin(
                long nativeAdblockServiceBridge, @JniType("url::Origin") Origin origin);

        void enableFirstPartyBlockingForCategory(long nativeAdblockServiceBridge,
                @JniType("adblock_filter::BlockingCategory") @BlockingCategory int category);

        void disableFirstPartyBlockingForCategory(long nativeAdblockServiceBridge,
                @JniType("adblock_filter::BlockingCategory") @BlockingCategory int category);

        @JniType("adblock_filter::BlockingCategories")
        BitSet getFirstPartyBlockingCategories(long nativeAdblockServiceBridge);

        @JniType("bool")
        boolean setFirstPartyBlockingOverride(long nativeAdblockServiceBridge,
                @JniType("std::string") String domain, boolean doOverride);

        @JniType("std::vector<std::string>")
        List<String> getAllFirstPartyBlockingOVerrides(long nativeAdblockServiceBridge);

        void removeAllFirstPartyBlockingOverrides(long nativeAdblockServiceBridge);

        boolean getFirstPartyBlockingOverrideForOrigin(
                long nativeAdblockServiceBridge, @JniType("url::Origin") Origin origin);

        @JniType("std::map<std::optional<RuleSource::Purpose>, "
                + "std::map<std::optional<std::string>, int64_t>>")
        public Map<@Nullable @Purpose Integer, Map<@Nullable String, Long>>
        getBlockedUrlsInfo(long nativeAdblockServiceBridge,
                @JniType("content::WebContents*") WebContents webContents);

        @JniType("std::string")
        String getAdAtributionDomain(long nativeAdblockServiceBridge,
                @JniType("content::WebContents*") WebContents webContents);

        boolean isAdAttributionActive(long nativeAdblockServiceBridge,
                @JniType("content::WebContents*") WebContents webContents);

        @JniType("std::vector<std::string>")
        List<String> getAllowedAdAttributionTrackers(long nativeAdblockServiceBridge,
                @JniType("content::WebContents*") WebContents webContents);

        boolean isShowingPartnerAds(long nativeAdblockServiceBridge,
                @JniType("content::WebContents*") WebContents web_contents);

        void getStatsData(long nativeAdblockServiceBridge, long beginTime, long endTime,
                @JniType("base::OnceCallback<void(const adblock_filter::StatsData&)>")
                Callback<StatsData> callback);

        void clearStatsData(long nativeAdblockServiceBridge, long beginTime, long endTime);

        @JniType("std::map<adblock_filter::RuleSource::Purpose, std::string>")
        Map<@Purpose Integer, String> getPurposeNames();
    }
}
