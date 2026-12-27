// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

package org.chromium.chrome.browser.settings;

import static org.chromium.build.NullUtil.assumeNonNull;

import android.app.Activity;
import android.content.Context;
import android.content.Intent;
import android.content.SharedPreferences;
import android.content.pm.PackageManager;
import android.content.res.Configuration;
import android.os.Bundle;
import android.os.Handler;
import android.os.Parcelable;
import android.provider.Settings;
import android.view.View;

import androidx.lifecycle.Lifecycle;
import androidx.preference.Preference;
import androidx.recyclerview.widget.RecyclerView.LayoutManager;

import org.chromium.base.CallbackController;
import org.chromium.base.ContextUtils;
import org.chromium.base.DeviceInfo;
import org.chromium.base.supplier.MonotonicObservableSupplier;
import org.chromium.base.supplier.ObservableSuppliers;
import org.chromium.base.supplier.OneshotSupplierImpl;
import org.chromium.base.supplier.SettableMonotonicObservableSupplier;
import org.chromium.base.supplier.SupplierUtils;
import org.chromium.base.task.PostTask;
import org.chromium.base.task.TaskTraits;
import org.chromium.build.annotations.Initializer;
import org.chromium.build.annotations.NullMarked;
import org.chromium.build.annotations.Nullable;
import org.chromium.chrome.R;
import org.chromium.chrome.browser.appearance.settings.AppearanceSettingsFragment;
import org.chromium.chrome.browser.autofill.settings.SettingsNavigationHelper;
import org.chromium.chrome.browser.autofill.settings.options.AutofillOptionsFragment;
import org.chromium.chrome.browser.autofill.settings.options.AutofillOptionsMediator;
import org.chromium.chrome.browser.autofill.settings.options.AutofillOptionsReferrer;
import org.chromium.chrome.browser.device_lock.DeviceLockActivityLauncherImpl;
import org.chromium.chrome.browser.feature_engagement.TrackerFactory;
import org.chromium.chrome.browser.flags.ChromeFeatureList;
//import org.chromium.chrome.browser.glic.GlicEnabling; Vivaldi
import org.chromium.chrome.browser.homepage.HomepageManager;
import org.chromium.chrome.browser.password_manager.ManagePasswordsReferrer;
import org.chromium.chrome.browser.password_manager.PasswordExportLauncher;
import org.chromium.chrome.browser.password_manager.PasswordManagerHelper;
import org.chromium.chrome.browser.password_manager.PasswordManagerLauncher;
import org.chromium.chrome.browser.password_manager.settings.PasswordsPreference;
import org.chromium.chrome.browser.preferences.ChromePreferenceKeys;
import org.chromium.chrome.browser.preferences.Pref;
import org.chromium.chrome.browser.profiles.Profile;
import org.chromium.chrome.browser.safety_hub.SafetyHubMetricUtils;
import org.chromium.chrome.browser.search_engines.TemplateUrlServiceFactory;
import org.chromium.chrome.browser.settings.search.ChromeBaseSearchIndexProvider;
import org.chromium.chrome.browser.signin.SigninAndHistorySyncActivityLauncherImpl;
import org.chromium.chrome.browser.signin.services.IdentityServicesProvider;
import org.chromium.chrome.browser.signin.services.ProfileDataCache;
import org.chromium.chrome.browser.signin.services.SigninManager;
import org.chromium.chrome.browser.sync.SyncServiceFactory;
import org.chromium.chrome.browser.sync.settings.ManageSyncSettings;
import org.chromium.chrome.browser.sync.settings.SignInPreference;
import org.chromium.chrome.browser.toolbar.settings.AddressBarPreference;
import org.chromium.chrome.browser.tracing.settings.DeveloperSettings;
import org.chromium.chrome.browser.ui.default_browser_promo.DefaultBrowserPromoUtils;
import org.chromium.chrome.browser.ui.messages.snackbar.SnackbarManager;
import org.chromium.chrome.browser.ui.settings_promo_card.SettingsPromoCardPreference;
import org.chromium.chrome.browser.ui.signin.BottomSheetSigninAndHistorySyncCoordinator;
import org.chromium.chrome.browser.ui.signin.SignOutCoordinator;
import org.chromium.components.browser_ui.bottomsheet.BottomSheetController;
import org.chromium.components.browser_ui.settings.ChromeBasePreference;
import org.chromium.components.browser_ui.settings.ManagedPreferenceDelegate;
import org.chromium.components.browser_ui.settings.SettingsCustomTabLauncher;
import org.chromium.components.browser_ui.settings.SettingsUtils;
import org.chromium.components.browser_ui.settings.search.SettingsIndexData;
import org.chromium.components.search_engines.TemplateUrl;
import org.chromium.components.search_engines.TemplateUrlService;
import org.chromium.components.signin.AccountManagerFacade;
import org.chromium.components.signin.AccountManagerFacadeProvider;
import org.chromium.components.signin.SigninFeatureMap;
import org.chromium.components.signin.identitymanager.IdentityManager;
import org.chromium.components.signin.metrics.SigninAccessPoint;
import org.chromium.components.sync.SyncService;
import org.chromium.components.user_prefs.UserPrefs;
import org.chromium.ui.base.ActivityResultTracker;
import org.chromium.ui.base.DeviceFormFactor;
import org.chromium.ui.base.WindowAndroid;
import org.chromium.ui.modaldialog.ModalDialogManager;

import java.util.ArrayList;
import java.util.HashMap;
import java.util.List;
import java.util.Map;
import java.util.function.Supplier;

// Vivaldi
import android.graphics.drawable.Drawable;
import androidx.appcompat.content.res.AppCompatResources;
import androidx.recyclerview.widget.RecyclerView;

import org.chromium.build.BuildConfig;
import org.chromium.chrome.browser.ChromeApplicationImpl;
import org.chromium.components.browser_ui.settings.ChromeSwitchPreference;
import org.chromium.components.browser_ui.settings.PaddedItemDecorationWithDivider;

import org.vivaldi.browser.common.VivaldiDefaultBrowserUtils;
import org.vivaldi.browser.common.VivaldiUtils;
import org.vivaldi.browser.preferences.AppIconPickerPreference;
import org.vivaldi.browser.preferences.VivaldiAddressBarPreferences;
import org.vivaldi.browser.preferences.PreferenceSearchManager;
import org.vivaldi.browser.preferences.VivaldiPreferences;
import org.vivaldi.browser.preferences.VivaldiPreferencesBridge;
import org.vivaldi.browser.preferences.VivaldiRelaunchDialogHost;
import org.vivaldi.browser.rating.RateVivaldiUtils;

import java.util.Objects;

/** The main settings screen, shown when the user first opens Settings. */
@NullMarked
public class MainSettings extends ChromeBaseSettingsFragment
        implements TemplateUrlService.LoadListener,
                MultiColumnSettings.Observer,
                TemplateUrlService.TemplateUrlServiceObserver,
                SharedPreferences.OnSharedPreferenceChangeListener,
                SyncService.SyncStateChangedListener,
                SigninManager.SignInStateObserver,
                HomepageManager.HomepageStateListener,
                SettingsCustomTabLauncher.SettingsCustomTabLauncherClient {
    private final CallbackController mCallbackController = new CallbackController();
    public static final String PREF_SETTINGS_PROMO_CARD = "settings_promo_card";
    public static final String PREF_ACCOUNT_AND_GOOGLE_SERVICES_SECTION =
            "account_and_google_services_section";
    public static final String PREF_SIGN_IN = "sign_in";
    public static final String PREF_GOOGLE_SERVICES = "google_services";
    public static final String PREF_BASICS_SECTION = "basics_section";
    public static final String PREF_SEARCH_ENGINE = "search_engine";
    public static final String PREF_PASSWORDS = "passwords";
    public static final String PREF_TABS = "tabs";
    public static final String PREF_HOMEPAGE = "homepage";
    public static final String PREF_AUTOFILL_AND_PASSWORDS = "autofill_and_passwords";
    public static final String PREF_AUTOFILL_SECTION = "autofill_section";
    public static final String PREF_PRIVACY = "privacy";
    public static final String PREF_NOTIFICATIONS = "notifications";
    public static final String PREF_DOWNLOADS = "downloads";
    public static final String PREF_DEVELOPER = "developer";
    public static final String PREF_AUTOFILL_OPTIONS = "autofill_options";
    public static final String PREF_AUTOFILL_ADDRESSES = "autofill_addresses";
    public static final String PREF_AUTOFILL_PAYMENTS = "autofill_payment_methods";
    public static final String PREF_SAFETY_HUB = "safety_hub";
    public static final String PREF_ADDRESS_BAR = "address_bar";
    public static final String PREF_APPEARANCE = "appearance";
    public static final String PREF_DEFAULT_BROWSER = "default_browser";
    public static final String PREF_GLIC = "glic";

    // Tag for Fragment backstack entry loading the search results into the display fragment.
    // Popping the entry means we are transitioning from result -> search state.
    public static final String RESULT_BACKSTACK = "enter_result_settings";

    public static final String PREF_VIVALDI_SYNC = "vivaldi_sync";
    public static final String PREF_STATUS_BAR_VISIBILITY = "status_bar_visibility";
    public static final String PREF_DOUBLE_TAP_BACK_TO_EXIT = "double_tap_back_to_exit";
    public static final String PREF_ALLOW_BACKGROUND_MEDIA = "allow_background_media";
    // End Vivaldi

    public interface Observer {
        /** Called when a preference item is selected. */
        void onPreferenceSelected(Preference preference);
    }

    private final Map<String, Preference> mAllPreferences = new HashMap<>();

    private ManagedPreferenceDelegate mManagedPreferenceDelegate;
    private MonotonicObservableSupplier<ModalDialogManager> mModalDialogManagerSupplier;
    // TODO(crbug.com/354927682): This should be removed when the snackbar issue is addressed.
    // Will be true if `onSignedOut()` was called when the current activity state is not
    // `Lifecycle.State.STARTED`.
    private boolean mShouldShowSnackbar;
    private final SettableMonotonicObservableSupplier<String> mPageTitle =
            ObservableSuppliers.createMonotonic();
    private SettingsCustomTabLauncher mSettingsCustomTabLauncher;

    private @Nullable MultiColumnSettings mMultiColumnSettings;
    private @Nullable SelectionDecoration mSelectionDecoration;
    private Supplier<@Nullable WindowAndroid> mWindowAndroidSupplier;
    private ActivityResultTracker mActivityResultTracker;
    private Supplier<@Nullable BottomSheetController> mBottomSheetControllerSupplier;
    private Supplier<@Nullable SnackbarManager> mSnackbarManagerSupplier;
    private @Nullable BottomSheetSigninAndHistorySyncCoordinator mSigninCoordinator;

    private final List<Observer> mObserverList = new ArrayList<>();

    // Saved state of the ListView to restore the scroll offset.
    private @Nullable Parcelable mSavedListState;

    // Avoids using large numbers of dependencies to simplify testing / mocking.
    private boolean mSkipUpdatePreferencesForTesting;

    // Vivaldi
    private SharedPreferences.@Nullable OnSharedPreferenceChangeListener mPrefsListener;

    public MainSettings() {
        setHasOptionsMenu(true);
    }

    /** Sets dependencies required for the activityless sign-in flow. */
    @Initializer
    public void setDependencies(
            MonotonicObservableSupplier<ModalDialogManager> modalDialogManagerSupplier,
            Supplier<@Nullable WindowAndroid> windowAndroidSupplier,
            ActivityResultTracker activityResultTracker,
            Supplier<@Nullable BottomSheetController> bottomSheetControllerSupplier,
            Supplier<@Nullable SnackbarManager> snackbarManagerSupplier) {
        mModalDialogManagerSupplier = modalDialogManagerSupplier;
        mWindowAndroidSupplier = windowAndroidSupplier;
        mActivityResultTracker = activityResultTracker;
        mBottomSheetControllerSupplier = bottomSheetControllerSupplier;
        mSnackbarManagerSupplier = snackbarManagerSupplier;
    }

    public MonotonicObservableSupplier<ModalDialogManager>
            getModalDialogManagerSupplierForTesting() {
        return mModalDialogManagerSupplier;
    }

    @Override
    public void onCreatePreferences(@Nullable Bundle savedInstanceState, @Nullable String rootKey) {
        createPreferences();
    }

    @Override
    public void onCreate(@Nullable Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        mPageTitle.set(getString(R.string.settings));
        SigninManager signinManager = IdentityServicesProvider.get().getSigninManager(getProfile());
        assumeNonNull(signinManager);
        if (signinManager.isSigninSupported(/* requireUpdatedPlayServices= */ false)) {
            signinManager.addSignInStateObserver(this);
        }
    }

    @Override
    public MonotonicObservableSupplier<String> getPageTitle() {
        return mPageTitle;
    }

    /** Saves the preference list view state. */
    public void saveListState() {
        var layoutManager = getLayoutManager();
        if (layoutManager != null) mSavedListState = layoutManager.onSaveInstanceState();
    }

    /** Restores the preference list view state. */
    public void restoreListState() {
        if (mSavedListState == null) return;

        var layoutManager = getLayoutManager();
        if (layoutManager != null) layoutManager.onRestoreInstanceState(mSavedListState);
        mSavedListState = null;
    }

    private @Nullable LayoutManager getLayoutManager() {
        if (!isAdded() || getView() == null) return null;
        if (!getViewLifecycleOwner()
                .getLifecycle()
                .getCurrentState()
                .isAtLeast(Lifecycle.State.CREATED)) {
            return null;
        }
        var listView = getListView();
        return listView != null ? listView.getLayoutManager() : null;
    }

    @Override
    public void onViewCreated(View view, @Nullable Bundle savedInstanceState) {
        super.onViewCreated(view, savedInstanceState);

        // Vivaldi
        RecyclerView recyclerView = getListView();
        if (recyclerView == null) return;

        Supplier<Integer> zeroSupplier = () -> 0;
        PaddedItemDecorationWithDivider itemDecoration =
                new PaddedItemDecorationWithDivider(zeroSupplier);
        Drawable dividerDrawable =
                AppCompatResources.getDrawable(
                        Objects.requireNonNull(getContext()), R.drawable.settings_divider);
        assert dividerDrawable != null;
        itemDecoration.setDividerWithPadding(dividerDrawable, zeroSupplier, zeroSupplier);
        recyclerView.addItemDecoration(itemDecoration);
        recyclerView.post(recyclerView::invalidateItemDecorations);
        // End Vivaldi

        // Disable animations of preference changes.
        getListView().setItemAnimator(null);
        if (mSelectionDecoration != null) {
            getListView().addItemDecoration(mSelectionDecoration);
        }
    }

    @Override
    public void onDestroy() {
        super.onDestroy();
        setMultiColumnSettings(null, null);
        mCallbackController.destroy();
        SigninManager signinManager = IdentityServicesProvider.get().getSigninManager(getProfile());
        assumeNonNull(signinManager);
        if (signinManager.isSigninSupported(/* requireUpdatedPlayServices= */ false)) {
            signinManager.removeSignInStateObserver(this);
        }
        if (mSigninCoordinator != null) {
            mSigninCoordinator.destroy();
            mSigninCoordinator = null;
        }

        // Vivaldi VAB-11771
        if (mPrefsListener != null) {
            VivaldiPreferences.unregisterOnSharedPreferenceChangeListener(mPrefsListener);
            mPrefsListener = null;
        } // End Vivaldi
    }

    @SuppressWarnings("UseSharedPreferencesManagerFromChromeCheck")
    @Override
    public void onStart() {
        super.onStart();
        TemplateUrlService templateUrlService =
                TemplateUrlServiceFactory.getForProfile(getProfile());
        if (templateUrlService != null) {
            templateUrlService.addObserver(this);
        }

        SharedPreferences sharedPreferences = ContextUtils.getAppSharedPreferences();
        if (sharedPreferences != null) {
            sharedPreferences.registerOnSharedPreferenceChangeListener(this);
        }

        SyncService syncService = SyncServiceFactory.getForProfile(getProfile());
        if (syncService != null) {
            syncService.addSyncStateChangedListener(this);
        }

        // The homepage can be enabled or disabled from the homepage subpage, which stays visible
        // alongside this fragment in multi-column mode, so listen for changes instead of relying
        // on onStart() being called again.
        HomepageManager.getInstance().addListener(this);

        if (mShouldShowSnackbar) {
            mShouldShowSnackbar = false;
            PostTask.postTask(TaskTraits.UI_DEFAULT, this::showSignoutSnackbar);
        }
        updatePreferences();

        // Vivaldi
        VivaldiPreferences.registerOnSharedPreferenceChangeListener(mPrefsListener);
    }

    @SuppressWarnings("UseSharedPreferencesManagerFromChromeCheck")
    @Override
    public void onStop() {
        super.onStop();

        HomepageManager.getInstance().removeListener(this);

        SyncService syncService = SyncServiceFactory.getForProfile(getProfile());
        if (syncService != null) {
            syncService.removeSyncStateChangedListener(this);
        }

        SharedPreferences sharedPreferences = ContextUtils.getAppSharedPreferences();
        if (sharedPreferences != null) {
            sharedPreferences.unregisterOnSharedPreferenceChangeListener(this);
        }

        TemplateUrlService templateUrlService =
                TemplateUrlServiceFactory.getForProfile(getProfile());
        if (templateUrlService != null) {
            templateUrlService.removeObserver(this);
        }
    }

    @Override
    public boolean onPreferenceTreeClick(Preference preference) {
        onPreferenceSelected(preference);
        return super.onPreferenceTreeClick(preference);
    }

    private void onPreferenceSelected(Preference preference) {
        if (mSelectionDecoration != null) {
            mSelectionDecoration.setSelectedPreference(preference);
        }

        for (var observer : mObserverList) {
            observer.onPreferenceSelected(preference);
        }
    }

    @Override
    public void onConfigurationChanged(Configuration newConfig) {
        super.onConfigurationChanged(newConfig);
        // Ensure the preference disabled state is reflected when device is folded or unfolded.
        updateAddressBarPreference();
    }

    @Override
    public void setCustomTabLauncher(SettingsCustomTabLauncher customTabLauncher) {
        mSettingsCustomTabLauncher = customTabLauncher;
    }

    @Initializer
    private void createPreferences() {
        mManagedPreferenceDelegate = createManagedPreferenceDelegate();

        if (ChromeApplicationImpl.isVivaldi()) {
            SettingsUtils.addPreferencesFromResource(this, R.xml.vivaldi_main_preferences);
            PreferenceSearchManager.getInstance().initialize(getActivity());
        } else
        SettingsUtils.addPreferencesFromResource(this, R.xml.main_preferences);

        IdentityManager identityManager =
                IdentityServicesProvider.get().getIdentityManager(getProfile());
        assert identityManager != null;
        ProfileDataCache profileDataCache =
                ProfileDataCache.createWithDefaultImageSizeAndNoBadge(
                        getContext(), identityManager);
        AccountManagerFacade accountManagerFacade = AccountManagerFacadeProvider.getInstance();

        // Vivaldi
        if (!BuildConfig.IS_VIVALDI) {
        if (ChromeFeatureList.isEnabled(ChromeFeatureList.DEFAULT_BROWSER_PROMO_ANDROID2)) {
            SettingsPromoCardPreference settingsPromoCardPreference =
                    findPreference(PREF_SETTINGS_PROMO_CARD);
            settingsPromoCardPreference.initialize(
                    TrackerFactory.getTrackerForProfile(getProfile()));
        }

        OneshotSupplierImpl<BottomSheetSigninAndHistorySyncCoordinator> signinCoordinatorSupplier =
                new OneshotSupplierImpl<>();
        SignInPreference signInPreference = findPreference(PREF_SIGN_IN);
        if (SigninFeatureMap.getInstance().isActivitylessSigninAllEntryPointEnabled()) {
            // TODO(crbug.com/495349057): update this to use the new sign-in coordinator API with
            // suppliers.
            SupplierUtils.waitForAll(
                    mCallbackController.makeCancelable(
                            () -> {
                                OneshotSupplierImpl<Profile> profileSupplier =
                                        new OneshotSupplierImpl<>();
                                profileSupplier.set(getProfile());
                                var l = SigninAndHistorySyncActivityLauncherImpl.get();
                                mSigninCoordinator =
                                        l
                                                .createBottomSheetSigninCoordinatorAndObserveAddAccountResult(
                                                        SupplierUtils.asNonNull(
                                                                        mWindowAndroidSupplier)
                                                                .get(),
                                                        getActivity(),
                                                        mActivityResultTracker,
                                                        signInPreference,
                                                        DeviceLockActivityLauncherImpl.get(),
                                                        profileSupplier,
                                                        SupplierUtils.asNonNull(
                                                                mBottomSheetControllerSupplier),
                                                        SupplierUtils.asNonNull(
                                                                mModalDialogManagerSupplier),
                                                        mSnackbarManagerSupplier,
                                                        SigninAccessPoint.SETTINGS);
                                signinCoordinatorSupplier.set(mSigninCoordinator);
                            }),
                    mWindowAndroidSupplier);
        }
        signInPreference.initialize(
                getProfile(), profileDataCache, accountManagerFacade, signinCoordinatorSupplier);
        } // End Vivaldi

        if (!ChromeApplicationImpl.isVivaldi()) {
        ChromeBasePreference googleServicePreference = findPreference(PREF_GOOGLE_SERVICES);
        googleServicePreference.setViewId(R.id.account_management_google_services_row);
        } // End Vivaldi

        cachePreferences();

        if (ChromeApplicationImpl.isVivaldi()) {
            if (BuildConfig.IS_OEM_AUTOMOTIVE_BUILD) {
                if (VivaldiUtils.driverDistractionHandlingEnabled(getContext())) {
                    // Incompatible with driver distraction handling, exclude.
                    PreferenceSearchManager.getInstance()
                            .excludePreference(PREF_ALLOW_BACKGROUND_MEDIA);
                }
            }
        } // End Vivaldi

        updateAutofillPreferences();
        updateGlicPreference();

        // TODO(crbug.com/40242060): Remove the passwords managed subtitle for local and UPM
        // unenrolled users who can see it directly in the context of the setting.
        setManagedPreferenceDelegateForPreference(PREF_PASSWORDS);
        setManagedPreferenceDelegateForPreference(PREF_SEARCH_ENGINE);

        // Vivaldi
        if (!BuildConfig.IS_VIVALDI) {
        // The Notifications preference should lead to the Android Settings notifications page.
        Intent intent = new Intent();
        if (shouldShowNotificationPref(getContext(), intent)) {
            addNotificationIntentFlags(intent, SettingsHostUtil.isShownInTab(this));
            Preference notifications = findPreference(PREF_NOTIFICATIONS);
            notifications.setOnPreferenceClickListener(
                    preference -> {
                        onPreferenceSelected(preference);
                        startActivity(intent);
                        // We handle the click so the default action isn't triggered.
                        return true;
                    });

        } else {
            removePreferenceIfPresent(PREF_NOTIFICATIONS);
        }
        } // End Vivaldi

        TemplateUrlService templateUrlService =
                TemplateUrlServiceFactory.getForProfile(getProfile());
        if (!templateUrlService.isLoaded()) {
            templateUrlService.registerLoadListener(this);
            templateUrlService.load();
        }

        if (!BuildConfig.IS_VIVALDI)
        if (!shouldShowSafetyHubPref()) {
            getPreferenceScreen().removePreference(findPreference(PREF_SAFETY_HUB));
        } else {
            findPreference(PREF_SAFETY_HUB)
                    .setOnPreferenceClickListener(
                            preference -> {
                                SafetyHubMetricUtils.recordExternalInteractions(
                                        SafetyHubMetricUtils.ExternalInteractions
                                                .OPEN_FROM_SETTINGS_PAGE);
                                return false;
                            });
        }

        if (ChromeApplicationImpl.isVivaldi()) {
            // Handle changes to reverse search suggestion order preference
            Preference reverseSearchSuggestion =
                    findPreference(VivaldiPreferences.REVERSE_SEARCH_SUGGESTION);
            if (reverseSearchSuggestion != null)
                reverseSearchSuggestion.setOnPreferenceChangeListener((preference, o) -> {
                    Activity activity = getActivity();
                    if (activity instanceof VivaldiRelaunchDialogHost) {
                        ((VivaldiRelaunchDialogHost) activity).showRelaunchDialog(null);
                    }
                    return true;
                });

            Preference vivaldiSyncPreference = findPreference(PREF_VIVALDI_SYNC);
            if (vivaldiSyncPreference != null) {
                vivaldiSyncPreference.setOnPreferenceClickListener( preference -> {
                    return true;
                });
            }

            // Handle set as default browser setting
            Preference setDefaultBrowserPref =
                    findPreference(VivaldiPreferences.SET_AS_DEFAULT_BROWSER);
            if (setDefaultBrowserPref != null) {
                setDefaultBrowserPref.setOnPreferenceClickListener(preference -> {
                    VivaldiDefaultBrowserUtils.setAsDefaultBrowser(getActivity());
                    return true;
                });
            }

            // Handle Omnibox Bookmark Nicknames Toggle
            ChromeSwitchPreference omniboxNicknames = findPreference(
                    VivaldiAddressBarPreferences.PREF_ADDRESS_BAR_OMNIBOX_SHOW_NICKNAMES);
            if (omniboxNicknames != null) {
                omniboxNicknames.setOnPreferenceChangeListener((preference, newValue) -> {
                    VivaldiPreferencesBridge vivaldiPrefs = new VivaldiPreferencesBridge();
                    vivaldiPrefs.SetAddressBarOmniboxShowNicknames((boolean) newValue);
                    return true;
                });
            }

            // Handle Omnibox Prioritize Bookmarks Toggle
            ChromeSwitchPreference omniboxBookmarksBoosted = findPreference(
                    VivaldiAddressBarPreferences.PREF_ADDRESS_BAR_OMNIBOX_BOOKMARKS_BOOSTED);
            if (omniboxBookmarksBoosted != null) {
                if (BuildConfig.IS_VIVALDI) {
                    getPreferenceScreen().removePreference(omniboxBookmarksBoosted);
                } else {
                    omniboxBookmarksBoosted.setOnPreferenceChangeListener(
                            (preference, newValue) -> {
                        VivaldiPreferencesBridge vivaldiPrefs = new VivaldiPreferencesBridge();
                        vivaldiPrefs.SetAddressBarOmniboxBookmarksBoosted((boolean) newValue);
                        return true;
                    });
                }
            }

            // Handle Omnibox Direct Match Toggle
            ChromeSwitchPreference omniboxDirectMatch = findPreference(
                    VivaldiAddressBarPreferences.PREF_ADDRESS_BAR_SEARCH_DIRECT_MATCH);
            if (omniboxDirectMatch != null) {
                if (BuildConfig.IS_VIVALDI) {
                    getPreferenceScreen().removePreference(omniboxDirectMatch);
                } else {
                    omniboxDirectMatch.setOnPreferenceChangeListener((preference, newValue) -> {
                        VivaldiPreferencesBridge vivaldiPrefs = new VivaldiPreferencesBridge();
                        vivaldiPrefs.SetAddressBarSearchDirectMatchEnabled((boolean) newValue);
                        return true;
                    });
                }
            }

            if (ChromeApplicationImpl.isVivaldi()) {
                ChromeSwitchPreference showTopSitesPref =
                        findPreference(VivaldiPreferences.SHOW_TOPSITES_PREF);

                if (showTopSitesPref != null) {
                    boolean showSpeedDial =
                            VivaldiPreferences.getSharedPreferencesManager().readBoolean(
                                    VivaldiPreferences.SHOW_TOPSITES_PREF,
                                    false);

                    showTopSitesPref.setChecked(showSpeedDial);
                }
            }

            ChromeSwitchPreference showSpeedDialPref =
                    findPreference(VivaldiPreferences.SHOW_SPEEDDIAL_PREF);
            if (showSpeedDialPref != null) {
                boolean showSpeedDial =
                        VivaldiPreferences.getSharedPreferencesManager().readBoolean(
                                VivaldiPreferences.SHOW_SPEEDDIAL_PREF,
                                true);

                showSpeedDialPref.setChecked(showSpeedDial);
            }

            if (!RateVivaldiUtils.isValidPlayStoreApp()) {
                removePreferenceIfPresent(VivaldiPreferences.RATE_VIVALDI);
            }

            // Handling set as default browser promo card view
            Preference pref = findPreference(VivaldiPreferences.DEFAULT_BROWSER_PROMO);
            if (pref != null) {
                if (VivaldiDefaultBrowserUtils.checkIfVivaldiDefaultBrowser(getContext())
                        || BuildConfig.IS_OEM_AUTOMOTIVE_BUILD
                        || VivaldiPreferences.getSharedPreferencesManager().readBoolean(
                        VivaldiPreferences.DEFAULT_BROWSER_PROMO_CANCELLED, false))
                    removePreferenceIfPresent(VivaldiPreferences.DEFAULT_BROWSER_PROMO);
            }

            if (BuildConfig.IS_OEM_MERCEDES_BUILD) {
                // NOTE(jarle.vivaldi.com): Excluded in the PreferenceSearchManager as well.
                removePreferenceIfPresent(VivaldiPreferences.SET_AS_DEFAULT_BROWSER);
            }

            if (BuildConfig.IS_OEM_AUTOMOTIVE_BUILD) {
                // Vivaldi AUTO-354: Excluded in the PreferenceSearchManager as well.
                removePreferenceIfPresent(VivaldiPreferences.APP_ICON);
            }
        }
    }

    private static boolean shouldShowSafetyHubPref() {
        return !DeviceInfo.isAutomotive();
    }

    /**
     * Fills in {@code intent} to open the Android notification settings for Chrome, and returns
     * whether that screen can be resolved. Callers that launch the intent must also call {@link
     * #addNotificationIntentFlags}.
     */
    private static boolean shouldShowNotificationPref(Context context, Intent intent) {
        intent.setAction(Settings.ACTION_APP_NOTIFICATION_SETTINGS);
        intent.putExtra(
                Settings.EXTRA_APP_PACKAGE, ContextUtils.getApplicationContext().getPackageName());
        PackageManager pm = context.getPackageManager();
        return intent.resolveActivity(pm) != null;
    }

    /** Adds the launch flags needed to open the Android notification settings from settings. */
    private static void addNotificationIntentFlags(Intent intent, boolean shownInTab) {
        if (shownInTab) {
            // Settings shown in a tab opens the notification UI in a new window.
            intent.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
        }
    }

    /**
     * Stores all preferences in memory so that, if they needed to be added/removed from the
     * PreferenceScreen, there would be no need to reload them from 'main_preferences.xml'.
     */
    private void cachePreferences() {
        int preferenceCount = getPreferenceScreen().getPreferenceCount();
        for (int index = 0; index < preferenceCount; index++) {
            Preference preference = getPreferenceScreen().getPreference(index);
            mAllPreferences.put(preference.getKey(), preference);
        }
    }

    @Override
    public void onTitleUpdated() {
        assert mMultiColumnSettings != null;
        assert mSelectionDecoration != null;

        var titles = mMultiColumnSettings.getTitles();
        String key = titles.isEmpty() ? null : titles.get(0).mainMenuKey;
        mSelectionDecoration.setKey(key);

        // Reflect to the UI.
        var view = getListView();
        if (view != null) {
            view.invalidateItemDecorations();
        }
    }

    public void addObserver(Observer observer) {
        mObserverList.add(observer);
    }

    public void removeObserver(Observer observer) {
        mObserverList.remove(observer);
    }

    void setMultiColumnSettings(
            @Nullable MultiColumnSettings multiColumnSettings,
            @Nullable SelectionDecoration selectionDecoration) {
        assert (multiColumnSettings == null) == (selectionDecoration == null);
        var view = getListView();

        // Only update the observer list if there was a change.
        if (mMultiColumnSettings != multiColumnSettings) {
            if (mMultiColumnSettings != null) {
                mMultiColumnSettings.removeObserver(this);
            }
            mMultiColumnSettings = multiColumnSettings;
            if (mMultiColumnSettings != null) {
                mMultiColumnSettings.addObserver(this);
            }
        }

        // Only update item decorations if there was a change.
        if (mSelectionDecoration != selectionDecoration) {
            if (mSelectionDecoration != null && view != null) {
                view.removeItemDecoration(mSelectionDecoration);
            }
            mSelectionDecoration = selectionDecoration;
            if (mSelectionDecoration != null && view != null) {
                view.addItemDecoration(mSelectionDecoration);
            }
        }

        // Reflect the title update immediately.
        if (mMultiColumnSettings != null) {
            onTitleUpdated();
        }
    }

    private void setManagedPreferenceDelegateForPreference(String key) {
        ChromeBasePreference chromeBasePreference = (ChromeBasePreference) mAllPreferences.get(key);
        assumeNonNull(chromeBasePreference);
        chromeBasePreference.setManagedPreferenceDelegate(mManagedPreferenceDelegate);
    }

    private void maybeUpdatePreferences() {
        // `updatePreferences()` should be called only if the fragment is in the `STARTED` state,
        // otherwise it will be called in `onStart()`.
        if (getLifecycle().getCurrentState().isAtLeast(Lifecycle.State.STARTED)) {
            updatePreferences();
        }
    }

    private void updatePreferences() {
        // Avoids using large numbers of dependencies to simplify testing / mocking.
        if (mSkipUpdatePreferencesForTesting) {
            return;
        }

        if (!BuildConfig.IS_VIVALDI)
        if (ChromeFeatureList.isEnabled(ChromeFeatureList.DEFAULT_BROWSER_PROMO_ANDROID2)) {
            SettingsPromoCardPreference promoCardPreference =
                    (SettingsPromoCardPreference) addPreferenceIfAbsent(PREF_SETTINGS_PROMO_CARD);
            promoCardPreference.updatePreferences();
        }

        if (shouldShowSignInPref(getProfile())) {
            addPreferenceIfAbsent(PREF_SIGN_IN);
        } else {
            removePreferenceIfPresent(PREF_SIGN_IN);
        }

        updateSearchEnginePreference();
        updateAutofillPreferences();
        updateAddressBarPreference();
        updateAppearancePreference();
        if (!ChromeApplicationImpl.isVivaldi()) {
        addPreferenceIfAbsent(PREF_TABS);

        updateHomepagePreference();
        } // End Vivaldi

        if (!ChromeApplicationImpl.isVivaldi() &&
                DeveloperSettings.shouldShowDeveloperSettings()) {
            addPreferenceIfAbsent(PREF_DEVELOPER);
        } else {
            removePreferenceIfPresent(PREF_DEVELOPER);
        }

        // Vivaldi: we have our own set_as_default_browser entry.
        if (!BuildConfig.IS_VIVALDI && shouldShowDefaultBrowserSetting()) {
            Preference pref = addPreferenceIfAbsent(PREF_DEFAULT_BROWSER);
            pref.setOnPreferenceClickListener((p) -> showDefaultBrowserSettings(getActivity()));
        } else {
            removePreferenceIfPresent(PREF_DEFAULT_BROWSER);
        }

        notifyPreferencesUpdated();

        if (ChromeApplicationImpl.isVivaldi()) {
            removePreferenceIfPresent(PREF_TABS);
            boolean isTablet = DeviceFormFactor.isNonMultiDisplayContextOnTablet(getContext());
            if (isTablet) removePreferenceIfPresent(PREF_HOMEPAGE);

            int appIconDrawableId =
                    AppIconPickerPreference
                            .ICONS[VivaldiPreferences.getSharedPreferencesManager().readInt(
                                    VivaldiPreferences.APP_ICON_INDEX, 0)];
            Preference appIconPref = findPreference(VivaldiPreferences.APP_ICON);
            if (appIconPref != null) {
                appIconPref.setIcon(appIconDrawableId);
            }
        }
        // End Vivaldi
    }

    private static boolean showDefaultBrowserSettings(Activity activity) {
        // We decided not to show the Role Model Dialog at all when the menu item in
        // Settings is clicked.
        DefaultBrowserPromoUtils.getInstance()
                .onMenuItemClick(
                        activity,
                        /* windowAndroid= */ null,
                        DefaultBrowserPromoUtils.DefaultBrowserPromoEntryPoint.SETTINGS);
        return true;
    }

    private static boolean shouldShowSignInPref(Profile profile) {
        SigninManager signinManager = IdentityServicesProvider.get().getSigninManager(profile);
        assumeNonNull(signinManager);
        return signinManager.isSigninSupported(/* requireUpdatedPlayServices= */ false);
    }

    private static boolean shouldShowDefaultBrowserSetting() {
        return ChromeFeatureList.sDefaultBrowserPromoEntryPoint.isEnabled();
    }

    private static boolean shouldShowDeveloperSettings() {
        return DeveloperSettings.shouldShowDeveloperSettings();
    }

    private Preference addPreferenceIfAbsent(String key) {
        Preference preference = getPreferenceScreen().findPreference(key);
        Preference preferenceInAllPreferences = mAllPreferences.get(key);
        assumeNonNull(preferenceInAllPreferences);
        if (preference == null) getPreferenceScreen().addPreference(preferenceInAllPreferences);
        return preferenceInAllPreferences;
    }

    private void removePreferenceIfPresent(String key) {
        Preference preference = getPreferenceScreen().findPreference(key);
        if (preference != null) getPreferenceScreen().removePreference(preference);

        //Vivaldi (ref. VAB-10228)
        if (BuildConfig.IS_VIVALDI) {
            if (preference != null && preference.getTitle() != null)
                PreferenceSearchManager.getInstance()
                        .removePreference(preference.getTitle().toString());
        } // End Vivaldi
    }

    private void updateSearchEnginePreference() {
        TemplateUrlService templateUrlService =
                TemplateUrlServiceFactory.getForProfile(getProfile());
        if (!templateUrlService.isLoaded()) {
            ChromeBasePreference searchEnginePref =
                    (ChromeBasePreference) findPreference(PREF_SEARCH_ENGINE);
            searchEnginePref.setEnabled(false);
            return;
        }

        String defaultSearchEngineName = null;
        TemplateUrl dseTemplateUrl = templateUrlService.getDefaultSearchEngineTemplateUrl();
        if (dseTemplateUrl != null) defaultSearchEngineName = dseTemplateUrl.getShortName();

        Preference searchEnginePreference = findPreference(PREF_SEARCH_ENGINE);
        if (BuildConfig.IS_VIVALDI && searchEnginePreference != null) // Vivaldi VAB-11377 Crash Fix
        searchEnginePreference.setEnabled(true);
        if(!BuildConfig.IS_VIVALDI)
        searchEnginePreference.setSummary(defaultSearchEngineName);
    }

    private void updateAutofillPreferences() {
        if (ChromeFeatureList.isEnabled(ChromeFeatureList.YOUR_SAVED_INFO_SETTINGS_PAGE_ANDROID)) {
            updateAutofillAndPasswords();
        } else {
            removePreferenceIfPresent(PREF_AUTOFILL_AND_PASSWORDS);
            updateAutofillPreferencesPreAutofillAndPasswords();
        }

        maybeStartPasswordsExportFlow();
        // Vivaldi AUTO-339: Remove autofill service links on Mercedes (leads to system UI).
        if (BuildConfig.IS_OEM_MERCEDES_BUILD) {
            removePreferenceIfPresent(PREF_AUTOFILL_OPTIONS);
        }
    }

    private void updateAutofillAndPasswords() {
        removePreferenceIfPresent(PREF_AUTOFILL_SECTION);
        removePreferenceIfPresent(PREF_PASSWORDS);
        removePreferenceIfPresent(PREF_AUTOFILL_PAYMENTS);
        removePreferenceIfPresent(PREF_AUTOFILL_ADDRESSES);
        removePreferenceIfPresent(PREF_AUTOFILL_OPTIONS);

        Preference autofillAndPasswordsEntry = addPreferenceIfAbsent(PREF_AUTOFILL_AND_PASSWORDS);
        autofillAndPasswordsEntry.setOnPreferenceClickListener(
                preference -> {
                    onPreferenceSelected(preference);
                    return SettingsNavigationHelper.showAutofillAndPasswordsSettings(getContext());
                });
    }

    // TODO(crbug.com/482988366): Remove this method once the Autofill and passwords feature is
    // launched.
    private void updateAutofillPreferencesPreAutofillAndPasswords() {
        if (!ChromeApplicationImpl.isVivaldi())
        addPreferenceIfAbsent(PREF_AUTOFILL_SECTION);
        addPreferenceIfAbsent(PREF_AUTOFILL_OPTIONS);
        Preference autofillOptionsPreference = findPreference(PREF_AUTOFILL_OPTIONS);
        autofillOptionsPreference.setTitle(AutofillOptionsMediator.getFragmentTitle(getContext()));
        autofillOptionsPreference.setFragment(null);
        autofillOptionsPreference.setOnPreferenceClickListener(
                preference -> {
                    onPreferenceSelected(preference);
                    openAutofillOptions(getContext());
                    return true; // Means event is consumed.
                });
        if (findPreference(PREF_AUTOFILL_PAYMENTS) != null) // Vivaldi
        findPreference(PREF_AUTOFILL_PAYMENTS)
                .setOnPreferenceClickListener(
                        preference -> {
                            onPreferenceSelected(preference);
                            return SettingsNavigationHelper.showAutofillCreditCardSettings(
                                    getActivity());
                        });
        if (findPreference(PREF_AUTOFILL_ADDRESSES) != null) // Vivaldi
        findPreference(PREF_AUTOFILL_ADDRESSES)
                .setOnPreferenceClickListener(
                        preference -> {
                            onPreferenceSelected(preference);
                            return SettingsNavigationHelper.showAutofillProfileSettings(
                                    getActivity());
                        });
        PasswordsPreference passwordsPreference = findPreference(PREF_PASSWORDS);
        if (passwordsPreference == null) return; // Vivaldi
        passwordsPreference.setProfile(getProfile());
        passwordsPreference.setOnPreferenceClickListener(
                preference -> {
                    onPreferenceSelected(preference);
                    showPasswordSettings(
                            getActivity(),
                            getProfile(),
                            mModalDialogManagerSupplier.asNonNull().get());
                    return true;
                });
    }

    private static void openAutofillOptions(Context context) {
        SettingsNavigationFactory.createSettingsNavigation(context)
                .startSettings(
                        context,
                        AutofillOptionsFragment.class,
                        AutofillOptionsFragment.createRequiredArgs(
                                AutofillOptionsReferrer.SETTINGS));
    }

    private void maybeStartPasswordsExportFlow() {
        // This is temporary code needed for migrating people to UPM. With UPM there is no
        // longer passwords setting page in Chrome, so we need to ask users to export their
        // passwords here, in main settings.
        boolean startPasswordsExportFlow =
                getArguments() != null
                        && getArguments().containsKey(PasswordExportLauncher.START_PASSWORDS_EXPORT)
                        && getArguments().getBoolean(PasswordExportLauncher.START_PASSWORDS_EXPORT);
        if (startPasswordsExportFlow) {
            assert mSettingsCustomTabLauncher != null
                    : "The CSV download flow dialog requires a non-null"
                            + " SettingsCustomTabLauncher.";
            PasswordManagerHelper.getForProfile(getProfile())
                    .launchDownloadPasswordsCsvFlow(getContext(), mSettingsCustomTabLauncher);
            getArguments().putBoolean(PasswordExportLauncher.START_PASSWORDS_EXPORT, false);
        }
    }

    /**
     * From search results, open a preference that is not handled via {@code android:fragment}
     * specified in the xml resource, therefore needs manual processing.
     *
     * @param shownInTab Whether settings is being shown in a browser tab.
     * @return Whether the flow should proceed and update the fragment state. For some preferences
     *     that open an external activity, the state should remain as is.
     */
    public static boolean openSearchResult(
            Context context,
            Profile profile,
            String key,
            Bundle extras,
            ModalDialogManager modalDialogManager,
            boolean shownInTab) {
        if (key.equals(PREF_PASSWORDS)) {
            MainSettings.showPasswordSettings(context, profile, modalDialogManager);
            // Open an external activity. Keep the state as is.
            return false;
        } else if (key.equals(PREF_NOTIFICATIONS)) {
            Intent intent = new Intent();
            if (shouldShowNotificationPref(context, intent)) {
                addNotificationIntentFlags(intent, shownInTab);
                context.startActivity(intent);
            }
            return false;
        } else if (key.equals(PREF_DEFAULT_BROWSER)) {
            Activity activity = ActivityUtil.getActivityFromContext(context);
            assumeNonNull(activity);
            showDefaultBrowserSettings(activity);
            return false;
        }
        // TODO(crbug.com/469676538): Handle the rest of preferences.
        return false;
    }

    private static void showPasswordSettings(
            Context context, Profile profile, ModalDialogManager modalDialogManager) {
        PasswordManagerLauncher.showPasswordSettings(
                context,
                profile,
                ManagePasswordsReferrer.CHROME_SETTINGS,
                modalDialogManager,
                /* managePasskeys= */ false);
    }

    @SuppressWarnings("unused") // Vivaldi
    private static boolean shouldShowGlicPreference(Profile profile) {
        return false; /* Vivaldi
        return GlicEnabling.shouldShowSettingsPage(profile);*/
    }

    private void updateGlicPreference() {
        if (BuildConfig.IS_VIVALDI) return;

        if (shouldShowGlicPreference(getProfile())) {
            addPreferenceIfAbsent(PREF_GLIC);
        } else {
            removePreferenceIfPresent(PREF_GLIC);
        }
    }

    private void updateAddressBarPreference() {
        if (shouldShowAddressBarPref(getContext())) {
            Preference addressBarPreference = addPreferenceIfAbsent(PREF_ADDRESS_BAR);
            if (!ChromeApplicationImpl.isVivaldi()) {
            addressBarPreference.setSummary(
                    AddressBarPreference.isToolbarConfiguredToShowOnTop()
                            ? R.string.address_bar_settings_top
                            : R.string.address_bar_settings_bottom);
            } // End Vivaldi
        } else {
            if (!ChromeApplicationImpl.isVivaldi())
            removePreferenceIfPresent(PREF_ADDRESS_BAR);
        }
    }

    private static boolean shouldShowAddressBarPref(Context context) {
        // Similar to ToolbarPositionController#isToolbarPositionCustomizationEnabled(), except
        // - no CCT checks (settings are not accessible from CCTs),
        // - showing on Foldables in unfolded (open) state.
        return !DeviceInfo.isAutomotive()
                && (DeviceInfo.isFoldable()
                        || !DeviceFormFactor.isNonMultiDisplayContextOnTablet(context));
    }

    private void updateAppearancePreference() {
        if (!BuildConfig.IS_VIVALDI) {
        Preference pref = findPreference(PREF_APPEARANCE);
        pref.setTitle(AppearanceSettingsFragment.getTitle(getContext()));
        } // End Vivaldi
    }

    private void updateHomepagePreference() {
        if (!HomepageManager.shouldShowHomepageSettings()) {
            removePreferenceIfPresent(PREF_HOMEPAGE);
        } else {
            Preference homepagePref = addPreferenceIfAbsent(PREF_HOMEPAGE);
            setOnOffSummary(homepagePref, HomepageManager.getInstance().isHomepageEnabled());
        }
    }

    private void setOnOffSummary(Preference pref, boolean isOn) {
        pref.setSummary(isOn ? R.string.text_on : R.string.text_off);
    }

    private void showSignoutSnackbar() {
        assert getLifecycle().getCurrentState().isAtLeast(Lifecycle.State.STARTED);
        Profile profile = getProfile();
        assumeNonNull(profile);
        SyncService syncService = SyncServiceFactory.getForProfile(profile);
        assumeNonNull(syncService);
        SignOutCoordinator.showSnackbar(
                getContext(), SupplierUtils.asNonNull(mSnackbarManagerSupplier).get(), syncService);
    }

    // SigninManager.SignInStateObserver implementation.
    @Override
    public void onSignedIn() {
        // After signing in or out of a managed account, preferences may change or become enabled or
        // disabled.
        new Handler().post(() -> maybeUpdatePreferences());
    }

    @Override
    public void onSignedOut() {
        // TODO(crbug.com/343933167): The snackbar should be shown from
        // SignOutCoordinator.startSignOutFlow(), in other words SignOutCoordinator.showSnackbar()
        // should be private method.
        Profile profile = getProfile();
        assumeNonNull(profile);
        IdentityManager identityManager =
                IdentityServicesProvider.get().getIdentityManager(profile);
        assumeNonNull(identityManager);
        if (identityManager.getPrimaryAccountInfo() == null) {
            // Show the signout snackbar, or wait until `onStart()` if the fragment is not in the
            // `STARTED` state.
            if (getLifecycle().getCurrentState().isAtLeast(Lifecycle.State.STARTED)) {
                showSignoutSnackbar();
            } else {
                mShouldShowSnackbar = true;
            }
        }

        updatePreferences();
    }

    @Override
    public void onSignInAllowedChanged() {
        updatePreferences();
    }

    @Override
    public void onSignOutAllowedChanged() {
        updatePreferences();
    }

    // TemplateUrlService.LoadListener implementation.
    @Override
    public void onTemplateUrlServiceLoaded() {
        TemplateUrlServiceFactory.getForProfile(getProfile()).unregisterLoadListener(this);
        updateSearchEnginePreference();
    }

    @Override
    public void onTemplateURLServiceChanged() {
        updateSearchEnginePreference();
    }

    @Override
    public void onSharedPreferenceChanged(
            SharedPreferences sharedPreferences, @Nullable String key) {
        if (ChromePreferenceKeys.TOOLBAR_TOP_ANCHORED.equals(key)) {
            updateAddressBarPreference();
        }
    }

    @Override
    public void syncStateChanged() {
        updateAutofillPreferences();
    }

    /** HomepageManager.HomepageStateListener implementation. */
    @Override
    public void onHomepageStateUpdated() {
        updateHomepagePreference();
    }

    public ManagedPreferenceDelegate getManagedPreferenceDelegateForTest() {
        return mManagedPreferenceDelegate;
    }

    private ManagedPreferenceDelegate createManagedPreferenceDelegate() {
        return new ChromeManagedPreferenceDelegate(getProfile()) {
            @Override
            public boolean isPreferenceControlledByPolicy(Preference preference) {
                if (PREF_SEARCH_ENGINE.equals(preference.getKey())) {
                    return TemplateUrlServiceFactory.getForProfile(getProfile())
                            .isDefaultSearchManaged();
                }
                if (PREF_PASSWORDS.equals(preference.getKey())) {
                    return UserPrefs.get(getProfile())
                            .isManagedPreference(Pref.CREDENTIALS_ENABLE_SERVICE);
                }
                return false;
            }

            @Override
            public boolean isPreferenceClickDisabled(Preference preference) {
                if (PREF_SEARCH_ENGINE.equals(preference.getKey())) {
                    return TemplateUrlServiceFactory.getForProfile(getProfile())
                            .isDefaultSearchManaged();
                }
                if (PREF_PASSWORDS.equals(preference.getKey())) {
                    return false;
                }
                return isPreferenceControlledByPolicy(preference)
                        || isPreferenceControlledByCustodian(preference);
            }
        };
    }

    @Override
    public @AnimationType int getAnimationType() {
        return AnimationType.PROPERTY;
    }

    public void setSkipUpdatePreferencesForTesting(boolean skip) {
        mSkipUpdatePreferencesForTesting = skip;
    }

    public static final ChromeBaseSearchIndexProvider SEARCH_INDEX_DATA_PROVIDER =
            new ChromeBaseSearchIndexProvider(
                    MainSettings.class.getName(), R.xml.main_preferences) {

                @Override
                public void updateDynamicPreferences(
                        Context context, SettingsIndexData indexData, Profile profile) {
                    indexData.removeEntry(getUniqueId(PREF_SETTINGS_PROMO_CARD));
                    if (!shouldShowAddressBarPref(context)) {
                        indexData.removeEntry(getUniqueId(PREF_ADDRESS_BAR));
                    }
                    if (!shouldShowNotificationPref(context, new Intent())) {
                        indexData.removeEntry(getUniqueId(PREF_NOTIFICATIONS));
                    }

                    if (!shouldShowSafetyHubPref()) {
                        indexData.removeEntry(getUniqueId(PREF_SAFETY_HUB));
                    }
                    if (!shouldShowSignInPref(profile) || !SignInPreference.isSignedIn(profile)) {
                        indexData.removeEntry(getUniqueId(PREF_SIGN_IN));
                    } else {
                        indexData.updateEntryForKey(
                                getPrefFragmentName(),
                                PREF_SIGN_IN,
                                R.string.prefs_section_account_and_google_services,
                                ManageSyncSettings.class.getName());
                    }
                    if (!shouldShowDeveloperSettings()) {
                        indexData.removeEntry(getUniqueId(PREF_DEVELOPER));
                    }
                    if (!shouldShowDefaultBrowserSetting()) {
                        indexData.removeEntry(getUniqueId(PREF_DEFAULT_BROWSER));
                    }
                    if (!shouldShowGlicPreference(profile)) {
                        indexData.removeEntry(getUniqueId(PREF_GLIC));
                    }
                    if (!HomepageManager.shouldShowHomepageSettings()) {
                        indexData.removeEntry(getUniqueId(PREF_HOMEPAGE));
                    }

                    if (ChromeFeatureList.isEnabled(
                            ChromeFeatureList.YOUR_SAVED_INFO_SETTINGS_PAGE_ANDROID)) {
                        indexData.removeEntry(getUniqueId(PREF_AUTOFILL_SECTION));
                        indexData.removeEntry(getUniqueId(PREF_PASSWORDS));
                        indexData.removeEntry(getUniqueId(PREF_AUTOFILL_PAYMENTS));
                        indexData.removeEntry(getUniqueId(PREF_AUTOFILL_ADDRESSES));
                        indexData.removeEntry(getUniqueId(PREF_AUTOFILL_OPTIONS));
                    } else {
                        indexData.removeEntry(getUniqueId(PREF_AUTOFILL_AND_PASSWORDS));

                        String autofillOptionsEntryId = getUniqueId(PREF_AUTOFILL_OPTIONS);
                        SettingsIndexData.Entry autofillOptionsEntry =
                                indexData.getEntry(autofillOptionsEntryId);
                        if (autofillOptionsEntry != null) {
                            indexData.updateEntry(
                                    autofillOptionsEntryId,
                                    new SettingsIndexData.Entry.Builder(autofillOptionsEntry)
                                            // TODO(crbug.com/440022435): Remove the
                                            // PREF_AUTOFILL_OPTIONS title index update
                                            // once Autofill AI is launched.
                                            .setTitle(
                                                    AutofillOptionsMediator.getFragmentTitle(
                                                            context))
                                            .setFragment(AutofillOptionsFragment.class.getName())
                                            .setArguments(
                                                    AutofillOptionsFragment.createRequiredArgs(
                                                            AutofillOptionsReferrer
                                                                    .SETTINGS_SEARCH))
                                            .build());
                        }
                    }
                }
            };
}
