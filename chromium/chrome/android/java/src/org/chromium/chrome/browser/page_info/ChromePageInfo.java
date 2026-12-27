// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

package org.chromium.chrome.browser.page_info;

import android.annotation.SuppressLint;
import android.app.Activity;
import android.view.Gravity;

import androidx.annotation.GravityInt;

import org.chromium.base.supplier.MonotonicObservableSupplier;
import org.chromium.build.annotations.NullMarked;
import org.chromium.build.annotations.Nullable;
import org.chromium.chrome.browser.browser_controls.BrowserControlsStateProvider;
import org.chromium.chrome.browser.browser_controls.BrowserControlsStateProvider.ControlsPosition;
import org.chromium.chrome.browser.ephemeraltab.EphemeralTabCoordinator;
import org.chromium.chrome.browser.fullscreen.BrowserControlsManagerSupplier;
import org.chromium.chrome.browser.merchant_viewer.PageInfoStoreInfoController.StoreInfoActionHandler;
import org.chromium.chrome.browser.offlinepages.OfflinePageUtils;
import org.chromium.chrome.browser.profiles.ProfileManager;
import org.chromium.chrome.browser.tab.Tab;
import org.chromium.chrome.browser.tab.TabUtils;
import org.chromium.chrome.browser.tabmodel.TabCreator;
import org.chromium.components.page_info.PageInfoController;
import org.chromium.components.page_info.PageInfoController.OpenedFromSource;
import org.chromium.content_public.browser.WebContents;
import org.chromium.ui.modaldialog.ModalDialogManager;

import java.util.Objects;
import java.util.function.Supplier;

// Vivaldi
import androidx.appcompat.app.AppCompatActivity;
import org.chromium.build.BuildConfig;
import org.chromium.components.dom_distiller.core.DomDistillerUrlUtils;
import org.chromium.components.page_info.PageInfoContainer;
import org.vivaldi.browser.adblock.VivaldiTrackerBlockerPopup;
import org.vivaldi.browser.reader_view.ReaderViewPageInfoDialog;

/** Helper class showing page info dialog for Clank. */
@NullMarked
public class ChromePageInfo {
    private final Supplier<@Nullable ModalDialogManager> mModalDialogManagerSupplier;
    private final @Nullable String mPublisher;
    private final @OpenedFromSource int mSource;
    private final @Nullable MonotonicObservableSupplier<StoreInfoActionHandler>
            mStoreInfoActionHandlerSupplier;
    private final @Nullable Supplier<@Nullable EphemeralTabCoordinator>
            mEphemeralTabCoordinatorSupplier;
    private final @Nullable TabCreator mTabCreator;

    // Vivaldi
    @SuppressLint("StaticFieldLeak")
    private static @Nullable VivaldiTrackerBlockerPopup mTrackerBlockerPopup;

    /**
     * @param modalDialogManagerSupplier Supplier of modal dialog manager.
     * @param publisher The name of the publisher of the content.
     * @param source the source that triggered the popup.
     * @param storeInfoActionHandlerSupplier Supplier of {@link StoreInfoActionHandler}.
     * @param ephemeralTabCoordinatorSupplier Supplier of {@link EphemeralTabCoordinator}.
     * @param tabCreator {@link TabCreator} to handle a new tab creation.
     */
    public ChromePageInfo(
            Supplier<@Nullable ModalDialogManager> modalDialogManagerSupplier,
            @Nullable String publisher,
            @OpenedFromSource int source,
            @Nullable MonotonicObservableSupplier<StoreInfoActionHandler>
                    storeInfoActionHandlerSupplier,
            @Nullable Supplier<@Nullable EphemeralTabCoordinator> ephemeralTabCoordinatorSupplier,
            @Nullable TabCreator tabCreator) {
        mModalDialogManagerSupplier = modalDialogManagerSupplier;
        mPublisher = publisher;
        mSource = source;
        mStoreInfoActionHandlerSupplier = storeInfoActionHandlerSupplier;
        mEphemeralTabCoordinatorSupplier = ephemeralTabCoordinatorSupplier;
        mTabCreator = tabCreator;
    }

    /**
     * Show page info dialog.
     *
     * @param tab Tab object containing the page whose information to be displayed.
     * @param pageInfoHighlight Providing the highlight row info related to this dialog.
     */
    public void show(Tab tab, ChromePageInfoHighlight pageInfoHighlight) {
        show(tab, pageInfoHighlight, null);
    }

    /**
     * Show page info dialog.
     *
     * @param tab Tab object containing the page whose information to be displayed.
     * @param pageInfoHighlight Providing the highlight row info related to this dialog.
     * @param packageName The package name of the web app to show page info of.
     */
    public void show(
            Tab tab, ChromePageInfoHighlight pageInfoHighlight, @Nullable String packageName) {
        WebContents webContents = tab.getWebContents();
        if (webContents == null || !ProfileManager.isInitialized()) return;

        // Vivaldi VAB-13280
        if (BuildConfig.IS_VIVALDI
                && DomDistillerUrlUtils.isDistilledPage(tab.getUrl())) {
            ReaderViewPageInfoDialog.show(
                    TabUtils.getActivity(tab), mModalDialogManagerSupplier.get());
            return;
        }

        BrowserControlsStateProvider stateProvider =
                BrowserControlsManagerSupplier.getValueOrNullFrom(
                        webContents.getTopLevelNativeWindow());
        @GravityInt int dialogPosition = Gravity.TOP;
        if (stateProvider != null) {
            dialogPosition =
                    stateProvider.getControlsPosition() == ControlsPosition.BOTTOM
                            ? Gravity.BOTTOM
                            : Gravity.TOP;
        }

        Activity activity = TabUtils.getActivity(tab);
        assert activity != null;
        PageInfoController.show(
                activity,
                webContents,
                mPublisher,
                mSource,
                new ChromePageInfoControllerDelegate(
                        activity,
                        webContents,
                        mModalDialogManagerSupplier,
                        new OfflinePageUtils.TabOfflinePageLoadUrlDelegate(tab),
                        mStoreInfoActionHandlerSupplier,
                        mEphemeralTabCoordinatorSupplier,
                        pageInfoHighlight,
                        mTabCreator,
                        packageName),
                pageInfoHighlight,
                dialogPosition,
                ChromePageInfo::dismissPopup); // Vivaldi

        // Vivaldi - Combined Site prefs and Tracker blocker popup
        PageInfoContainer pageInfoContainer =
                Objects.requireNonNull(PageInfoController.getLastPageInfoController())
                        .getPageInfoContainer();
        if (mTrackerBlockerPopup == null) mTrackerBlockerPopup = new VivaldiTrackerBlockerPopup();
        mTrackerBlockerPopup.setCurrentTab(tab);
        mTrackerBlockerPopup.setSitePrefsContainer(pageInfoContainer);
        if (activity instanceof AppCompatActivity
                && ((AppCompatActivity) activity)
                                .getSupportFragmentManager()
                                .findFragmentByTag("TrackerBlocker")
                        == null) // Vivaldi VAB-11227
            mTrackerBlockerPopup.show(
                    ((AppCompatActivity) activity).getSupportFragmentManager(), "TrackerBlocker");
        // End Vivaldi
    }

    // Vivaldi
    private static void dismissPopup() {
        if (mTrackerBlockerPopup != null && mTrackerBlockerPopup.isVisible())
            mTrackerBlockerPopup.dismiss();
    }

    // Vivaldi
    public static @Nullable VivaldiTrackerBlockerPopup getPopupInstance() {
        return mTrackerBlockerPopup;
    }
    // End Vivaldi
}
