// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#import "ios/chrome/browser/toolbar/legacy/ui_bundled/adaptive_toolbar_view_controller.h"

#import "base/metrics/user_metrics.h"
#import "base/notreached.h"
#import "base/time/time.h"
#import "ios/chrome/browser/fullscreen/public/fullscreen_metrics.h"
#import "ios/chrome/browser/fullscreen/ui_bundled/fullscreen_animator.h"
#import "ios/chrome/browser/intelligence/features/features.h"
#import "ios/chrome/browser/ntp/shared/metrics/home_metrics.h"
#import "ios/chrome/browser/shared/public/commands/browser_coordinator_commands.h"
#import "ios/chrome/browser/shared/public/commands/gemini_commands.h"
#import "ios/chrome/browser/shared/public/commands/omnibox_commands.h"
#import "ios/chrome/browser/shared/public/features/features.h"
#import "ios/chrome/browser/shared/ui/symbols/symbols.h"
#import "ios/chrome/browser/shared/ui/util/animation_util.h"
#import "ios/chrome/browser/shared/ui/util/layout_guide_names.h"
#import "ios/chrome/browser/shared/ui/util/uikit_ui_util.h"
#import "ios/chrome/browser/toolbar/legacy/ui_bundled/adaptive_toolbar_menus_provider.h"
#import "ios/chrome/browser/toolbar/legacy/ui_bundled/adaptive_toolbar_view.h"
#import "ios/chrome/browser/toolbar/legacy/ui_bundled/adaptive_toolbar_view_controller_delegate.h"
#import "ios/chrome/browser/toolbar/legacy/ui_bundled/buttons/legacy_toolbar_button.h"
#import "ios/chrome/browser/toolbar/legacy/ui_bundled/buttons/legacy_toolbar_button_factory.h"
#import "ios/chrome/browser/toolbar/legacy/ui_bundled/buttons/toolbar_configuration.h"
#import "ios/chrome/browser/toolbar/legacy/ui_bundled/buttons/toolbar_tab_grid_button.h"
#import "ios/chrome/browser/toolbar/legacy/ui_bundled/buttons/toolbar_tab_group_state.h"
#import "ios/chrome/browser/toolbar/legacy/ui_bundled/public/toolbar_constants.h"
#import "ios/chrome/browser/toolbar/legacy/ui_bundled/public/toolbar_utils.h"
#import "ios/chrome/browser/toolbar/legacy/ui_bundled/toolbar_progress_bar.h"
#import "ios/chrome/common/material_timing.h"
#import "ios/chrome/common/ui/colors/semantic_color_names.h"
#import "ios/chrome/common/ui/util/ui_util.h"
#import "ui/base/device_form_factor.h"

// Vivaldi
#import "app/vivaldi_apptools.h"
#import "ios/ui/helpers/vivaldi_global_helpers.h"
#import "ios/ui/ntp/vivaldi_ntp_constants.h"

using vivaldi::IsVivaldiRunning;
// End Vivaldi

namespace {
const CGFloat kRotationInRadians = 5.0 / 180 * M_PI;
// Scale factor for the animation, must be < 1.
const CGFloat kScaleFactorDiff = 0.50;
const CGFloat kTabGridAnimationsTotalDuration = 0.5;
// The identifier for the context menu action trigger.
NSString* const kContextMenuActionIdentifier = @"kContextMenuActionIdentifier";
// The duration of the slide in animation.
const base::TimeDelta kToobarSlideInAnimationDuration = base::Milliseconds(500);
// Progress of fullscreen when the toolbars are fully visible.
const CGFloat kFullscreenProgressFullyExpanded = 1.0;
// Timing to finish the animation of the progress bar before hiding it.
const base::TimeDelta kProgressBarEndAnimationDuration =
    base::Milliseconds(250);

}  // namespace

@interface AdaptiveToolbarViewController ()

// Redefined to be an AdaptiveToolbarView.
@property(nonatomic, strong) UIView<AdaptiveToolbarView>* view;
// Whether a page is loading.
@property(nonatomic, assign, getter=isLoading) BOOL loading;
@property(nonatomic, assign) BOOL isNTP;
@property(nonatomic, assign) BOOL isStartSurface;
// The last progress of fullscreen registered. The progress range is between 0
// and 1.
@property(nonatomic, assign) CGFloat previousFullscreenProgress;

// Vivaldi
@property(nonatomic, assign) BOOL isOmniboxFocused;
@property(nonatomic, assign) BOOL isTabBarEnabled;
@property(nonatomic, assign) BOOL isBottomOmniboxEnabled;
@property(nonatomic, assign) BOOL isDynamicAccentColorEnabled;
// The page's theme color.
@property(nonatomic, strong) UIColor* pageThemeColor;
@property(nonatomic, strong) UIColor* customAccentColor;
// End Vivaldi

@end

@implementation AdaptiveToolbarViewController

@dynamic view;
@synthesize buttonFactory = _buttonFactory;
@synthesize loading = _loading;
@synthesize isNTP = _isNTP;
@synthesize isStartSurface = _isStartSurface;

// Vivaldi
@synthesize isOmniboxFocused = _isOmniboxFocused;
@synthesize isTabBarEnabled = _isTabBarEnabled;
@synthesize isBottomOmniboxEnabled = _isBottomOmniboxEnabled;
@synthesize isDynamicAccentColorEnabled = _isDynamicAccentColorEnabled;
// End Vivaldi

#pragma mark - Public

- (LegacyToolbarButton*)tabGridButton {
  return self.view.tabGridButton;
}

- (LegacyToolbarButton*)toolsMenuButton {
  return self.view.toolsMenuButton;
}

- (void)updateForSideSwipeSnapshot:(BOOL)onNonIncognitoNTP {
  self.view.progressBar.hidden = YES;
  self.view.progressBar.alpha = 0;
}

- (void)resetAfterSideSwipeSnapshot {
  self.view.progressBar.alpha = 1;
}

- (void)triggerToolbarSlideInAnimationFromBelow:(BOOL)fromBelow {
  // Toolbar slide-in animations are disabled on iPads.
  if (ui::GetDeviceFormFactor() == ui::DEVICE_FORM_FACTOR_TABLET) {
    return;
  }

  const UIView* view = self.view;
  CGFloat toolbarHeight = view.frame.size.height;
  view.transform = CGAffineTransformMakeTranslation(
      0, fromBelow ? toolbarHeight : -toolbarHeight);
  auto animations = ^{
    [UIView addKeyframeWithRelativeStartTime:0
                            relativeDuration:1
                                  animations:^{
                                    view.transform = CGAffineTransformIdentity;
                                  }];
  };

  [UIView
      animateKeyframesWithDuration:kToobarSlideInAnimationDuration.InSecondsF()
                             delay:0
                           options:UIViewAnimationCurveEaseOut
                        animations:animations
                        completion:nil];
}

- (void)showPrerenderingAnimation {
  __weak __typeof__(self) weakSelf = self;
  [self.view.progressBar setProgress:0 animated:NO];
  if (self.hasOmnibox) {
    [self.view.progressBar setHidden:NO
                            animated:YES
                          completion:^(BOOL finished) {
                            [weakSelf stopProgressBar];
                          }];
  }
}

- (BOOL)hasOmnibox {

  if (IsVivaldiRunning()) {
    return self.locationBarViewController != nil && self.shouldShowProgressBar;
  } // End Vivaldi

  return self.locationBarViewController != nil;
}

- (void)IPHHighlightTabGridButton:(BOOL)highlight {
  self.view.tabGridButton.iphHighlighted = highlight;
  // Needed so spotlightView can have correct frame.
  [self.view.tabGridButton setNeedsLayout];
  [self.view.tabGridButton layoutIfNeeded];
}

- (void)disconnect {
  for (LegacyToolbarButton* button in self.view.allButtons) {
    // Ensures that unrecognized command selectors aren't called and context
    // menu interactions are disabled after disconnecting view controller.
    button.geminiHandler = nil;
    button.contextMenuInteractionEnabled = NO;
  }
  self.browserCoordinatorHandler = nil;
  self.popupMenuCommandsHandler = nil;
}

#pragma mark - UIViewController

- (void)viewDidAppear:(BOOL)animated {
  [super viewDidAppear:animated];
  [self updateAllButtonsVisibility];
}

- (void)viewDidLoad {
  [super viewDidLoad];

  // The first time, the toolbar is fully displayed.
  self.previousFullscreenProgress = kFullscreenProgressFullyExpanded;

  [self addStandardActionsForAllButtons];

  // Add the layout guide names to the buttons.
  self.view.toolsMenuButton.guideName = kToolsMenuGuide;
  self.view.tabGridButton.guideName = kTabSwitcherGuide;
  self.view.forwardButton.guideName = kForwardButtonGuide;
  self.view.backButton.guideName = kBackButtonGuide;
  self.view.shareButton.guideName = kShareButtonGuide;

  [self addLayoutGuideCenterToButtons];

  // Add navigation popup menu triggers.
  [self configureMenuProviderForButton:self.view.backButton
                            buttonType:AdaptiveToolbarButtonTypeBack];
  [self configureMenuProviderForButton:self.view.forwardButton
                            buttonType:AdaptiveToolbarButtonTypeForward];
  [self configureMenuProviderForButton:self.view.openNewTabButton
                            buttonType:AdaptiveToolbarButtonTypeNewTab];
  [self configureMenuProviderForButton:self.view.tabGridButton
                            buttonType:AdaptiveToolbarButtonTypeTabGrid];

  if (IsVivaldiRunning()) {
    [self configureMenuProviderForButton:self.view.searchButton
                              buttonType:AdaptiveToolbarButtonTypeSearch];
  } // End Vivaldi

  // LocationBarContainer initial fullscreen progress.
  [self updateLocationBarHeightForFullscreenProgress:
            kFullscreenProgressFullyExpanded];

  // CollapsedToolbarButton exit fullscreen.
  [self.view.collapsedToolbarButton
             addTarget:self
                action:@selector(collapsedToolbarButtonTapped)
      forControlEvents:UIControlEventTouchUpInside];
  UIHoverGestureRecognizer* hoverGestureRecognizer =
      [[UIHoverGestureRecognizer alloc]
          initWithTarget:self
                  action:@selector(exitFullscreen)];
  [self.view.collapsedToolbarButton
      addGestureRecognizer:hoverGestureRecognizer];

  // Note:(prio@vivaldi.com) - Prevents address bar color glitch for tablets
  // when app opened from killed state. Nil value on this considers the value is
  // false which shows accent color on the address bar even when tab bar is
  // enabled.
  self.isTabBarEnabled = [VivaldiGlobalHelpers isDeviceTablet];
  // End Vivaldi

  [self updateUIOnTraitChange:nil];

  NSArray<UITrait>* traits = @[
    UITraitVerticalSizeClass.class, UITraitHorizontalSizeClass.class,
    UITraitPreferredContentSizeCategory.class
  ];
  __weak __typeof(self) weakSelf = self;
  UITraitChangeHandler handler = ^(id<UITraitEnvironment> traitEnvironment,
                                   UITraitCollection* previousCollection) {
    [weakSelf updateUIOnTraitChange:previousCollection];
  };
  [self registerForTraitChanges:traits withHandler:handler];
}

- (void)viewDidLayoutSubviews {
  [super viewDidLayoutSubviews];
  // TODO(crbug.com/41413004): Remove this call once iPad trait collection
  // override issue is fixed.
  [self updateAllButtonsVisibility];
  if (@available(iOS 26, *)) {
    // There is a bug on iOS 26 when transitioning from windowed to
    // fullscreen where the layout is incorrectly considered as (isCompactWidth
    // && isCompactHeight).
    if (ui::GetDeviceFormFactor() == ui::DEVICE_FORM_FACTOR_TABLET) {
      __weak __typeof(self) weakSelf = self;
      dispatch_after(
          dispatch_time(DISPATCH_TIME_NOW, (int64_t)(0.1 * NSEC_PER_SEC)),
          dispatch_get_main_queue(), ^{
            [weakSelf updateAllButtonsVisibility];
          });
    }
  }
}

- (void)didMoveToParentViewController:(UIViewController*)parent {
  [super didMoveToParentViewController:parent];
  [self updateAllButtonsVisibility];
}

#pragma mark - Public Properties

- (void)setLayoutGuideCenter:(LayoutGuideCenter*)layoutGuideCenter {
  _layoutGuideCenter = layoutGuideCenter;

  if (self.isViewLoaded) {
    [self addLayoutGuideCenterToButtons];
  }
}

- (void)setLocationBarViewController:
    (UIViewController*)locationBarViewController {
  _locationBarViewController = locationBarViewController;
  if (locationBarViewController) {
    [self addChildViewController:locationBarViewController];
    [self.view setLocationBarView:locationBarViewController.view];
    [locationBarViewController didMoveToParentViewController:self];
    self.view.locationBarContainer.hidden = NO;
    // Update the constraint of the location bar view to make sure the text is
    // centered.
    [locationBarViewController.view updateConstraintsIfNeeded];
  } else {
    [self.view setLocationBarView:nil];
    self.view.locationBarContainer.hidden = YES;
  }
  [self updateProgressBarVisibility];
}

#pragma mark - LegacyToolbarConsumer

- (void)setCanGoForward:(BOOL)canGoForward {
  self.view.forwardButton.enabled = canGoForward;

  // Vivaldi
  self.view.canShowForward = canGoForward;
  // End Vivaldi

}

- (void)setCanGoBack:(BOOL)canGoBack {
  self.view.backButton.enabled = canGoBack;

  // Vivaldi
  self.view.canShowBack = canGoBack;
  // End Vivaldi

}

- (void)setLoadingState:(BOOL)loading {
  if (self.loading == loading) {
    return;
  }

  self.loading = loading;
  self.view.reloadButton.hiddenInCurrentState = loading;
  self.view.stopButton.hiddenInCurrentState = !loading;
  [self.view layoutIfNeeded];

  if (!loading) {
    [self stopProgressBar];
  } else if (self.view.progressBar.hidden && !CanShowTabStrip(self) &&
             !self.isNTP) {
    [self.view.progressBar setProgress:0 animated:NO];
    [self updateProgressBarVisibility];
  }
}

- (void)setLoadingProgressFraction:(double)progress {
  BOOL isGoingBackward = self.view.progressBar.progress > progress;
  [self.view.progressBar
      setProgress:progress
         animated:!self.view.progressBar.hidden && !isGoingBackward];
}

- (void)setTabCount:(int)tabCount addedInBackground:(BOOL)inBackground {
  if (self.view.tabGridButton.tabCount == tabCount) {
    return;
  }

  CGFloat scaleSign = tabCount > self.view.tabGridButton.tabCount ? 1 : -1;
  self.view.tabGridButton.tabCount = tabCount;

  if (CanShowTabStrip(self)) {
    // No animation on iPad.
    return;
  }

  CGFloat scaleFactor = 1 + scaleSign * kScaleFactorDiff;

  CGAffineTransform baseTransform =
      inBackground ? CGAffineTransformMakeRotation(kRotationInRadians)
                   : CGAffineTransformIdentity;

  auto animations = ^{
    [UIView addKeyframeWithRelativeStartTime:0
                            relativeDuration:0.5
                                  animations:^{
                                    self.view.tabGridButton.transform =
                                        CGAffineTransformScale(baseTransform,
                                                               scaleFactor,
                                                               scaleFactor);
                                  }];
    [UIView addKeyframeWithRelativeStartTime:0.5
                            relativeDuration:0.5
                                  animations:^{
                                    self.view.tabGridButton.transform =
                                        CGAffineTransformIdentity;
                                  }];
  };

  [UIView animateKeyframesWithDuration:kTabGridAnimationsTotalDuration
                                 delay:0
                               options:UIViewAnimationCurveEaseInOut
                            animations:animations
                            completion:nil];
}

- (void)setVoiceSearchEnabled:(BOOL)enabled {
  // No-op, should be handled by the location bar.
}

- (void)setShareMenuEnabled:(BOOL)enabled {
  self.view.shareButton.enabled = enabled;

  // Vivaldi
  self.view.canShowAdTrackerBlocker = enabled;
  // End Vivaldi

}

- (void)setIsNTP:(BOOL)isNTP {
  _isNTP = isNTP;
}

- (void)setIsStartSurface:(BOOL)isStartSurface {
  _isStartSurface = isStartSurface;
}

- (void)updateTabGroupState:(ToolbarTabGroupState)tabGroupState {
  [self.view updateTabGroupState:tabGroupState];
}

- (void)setTabGridButtonBlueDot:(BOOL)hasBlueDot {
  self.view.tabGridButton.hasBlueDot = hasBlueDot;
}

#pragma mark - NewTabPageControllerDelegate

- (void)setScrollProgressForTabletOmnibox:(CGFloat)progress {
  // No-op, should be handled by the primary toolbar.
}

#pragma mark - FullscreenBrowserAgentObserving

- (void)fullscreenDidUpdateObscuredInsetRange:(FullscreenBrowserAgent*)agent {
  [self updateAllButtonsVisibility];
}

#pragma mark - FullscreenUIElement

- (void)updateForFullscreenProgress:(CGFloat)progress {
  self.previousFullscreenProgress = progress;

  const CGFloat alphaValue = fmax(progress * 2 - 1, 0);

  [self updateLocationBarHeightForFullscreenProgress:progress];

  if (IsVivaldiRunning()) {
    // Note: (prio@vivaldi.com): We will use the same alpha computation for tab
    // strip and toolbar from BVC so that at the time of scrolling
    // all the related views fade in sync.
    const CGFloat alpha = fmax((progress - 0.85) / 0.15, 0);
    self.view.locationBarContainer.alpha = alpha;
  } else {
  self.view.locationBarContainer.backgroundColor =
      [self.buttonFactory.toolbarConfiguration
          locationBarBackgroundColorWithVisibility:alphaValue];
  } // End Vivaldi

  self.view.collapsedToolbarButton.hidden = progress > 0.05;
}

- (void)updateForFullscreenEnabled:(BOOL)enabled {
  if (!enabled) {
    [self updateForFullscreenProgress:kFullscreenProgressFullyExpanded];
  }
}

- (void)animateFullscreenWithAnimator:(FullscreenAnimator*)animator {
  CGFloat finalProgress = animator.finalProgress;
  // Using the animator doesn't work as the animation doesn't trigger a relayout
  // of the constraints (see crbug.com/978462, crbug.com/950994).
  [UIView animateWithDuration:animator.duration
                   animations:^{
                     [self updateForFullscreenProgress:finalProgress];
                     [self.view layoutIfNeeded];
                   }];
}

#pragma mark - Protected

- (void)stopProgressBar {
  [self.view.progressBar setProgress:1 animated:YES];
  dispatch_after(
      dispatch_time(DISPATCH_TIME_NOW,
                    kProgressBarEndAnimationDuration.InNanoseconds()),
      dispatch_get_main_queue(), ^{
        [self updateProgressBarVisibility];
      });
}

- (void)collapsedToolbarButtonTapped {
  [self exitFullscreen];
}

- (void)updateBackgroundColor {
  // Implemented in subclass.
}

#pragma mark - PopupMenuUIUpdating

- (void)updateUIForOverflowMenuIPHDisplayed {
  self.view.toolsMenuButton.iphHighlighted = YES;
}

- (void)updateUIForIPHDismissed {
  self.view.backButton.iphHighlighted = NO;
  self.view.forwardButton.iphHighlighted = NO;
  self.view.openNewTabButton.iphHighlighted = NO;
  self.view.tabGridButton.iphHighlighted = NO;
  self.view.toolsMenuButton.iphHighlighted = NO;
}

- (void)setOverflowMenuBlueDot:(BOOL)hasBlueDot {
  // Blue dot should also use the highlighted icon.
  self.view.toolsMenuButton.iphHighlighted = hasBlueDot;

  self.view.toolsMenuButton.hasBlueDot = hasBlueDot;
}

#pragma mark - Private

// Updates `locationBarContainer` height and adjusts its corner radius for the
// fullscreen `progress`
- (void)updateLocationBarHeightForFullscreenProgress:(CGFloat)progress {
  const CGFloat expandedHeight =
      LocationBarHeight(self.traitCollection.preferredContentSizeCategory);
  const CGFloat collapsedHeight =
      ToolbarCollapsedHeight(self.traitCollection.preferredContentSizeCategory);
  const CGFloat expandedCollapsedDelta = expandedHeight - collapsedHeight;

  const CGFloat height = AlignValueToLowerPixel(
      collapsedHeight + expandedCollapsedDelta * progress);

  self.view.locationBarContainerHeight.constant = height;

  if (IsVivaldiRunning()) {
    self.view.locationBarContainer.layer.cornerRadius =
        vNTPSearchBarCornerRadius;
  } else {
  self.view.locationBarContainer.layer.cornerRadius = height / 2;
  } // End Vivaldi

}

// Makes sure that the visibility of the progress bar is matching the one which
// is expected.
- (void)updateProgressBarVisibility {
  __weak __typeof(self) weakSelf = self;

  BOOL hasOmnibox = self.locationBarViewController != nil;

  if (IsVivaldiRunning()) {
    hasOmnibox = [self hasOmnibox];
  } // End Vivaldi

  if (!hasOmnibox) {
    self.view.progressBar.hidden = YES;
    return;
  }

  if (self.loading && self.view.progressBar.hidden) {
    [self.view.progressBar setHidden:NO
                            animated:YES
                          completion:^(BOOL finished) {
                            [weakSelf updateProgressBarVisibility];
                          }];
  } else if (!self.loading && !self.view.progressBar.hidden) {
    [self.view.progressBar setHidden:YES
                            animated:YES
                          completion:^(BOOL finished) {
                            [weakSelf updateProgressBarVisibility];
                          }];
  }
}

// Updates all buttons visibility to match any recent WebState or SizeClass
// change.
- (void)updateAllButtonsVisibility {
  for (LegacyToolbarButton* button in self.view.allButtons) {
    [button updateHiddenInCurrentSizeClass];
  }
}

// Registers the actions which will be triggered when tapping a button.
- (void)addStandardActionsForAllButtons {
  for (LegacyToolbarButton* button in self.view.allButtons) {
    if (button != self.view.toolsMenuButton &&
        button != self.view.openNewTabButton) {
      [button addTarget:self
                    action:@selector(hideComposebox)
          forControlEvents:UIControlEventTouchUpInside];
    }
    [button addTarget:self
                  action:@selector(recordUserMetrics:)
        forControlEvents:UIControlEventTouchUpInside];
  }
}

- (void)hideComposebox {
  [self.browserCoordinatorHandler hideComposebox];
}

// Records the use of a button.
- (IBAction)recordUserMetrics:(id)sender {

  if (vivaldi::IsVivaldiRunning()) {
    return;
  } // End Vivaldi

  if (!sender) {
    return;
  }

  if (sender == self.view.backButton) {
    if (self.isNTP) {
      base::RecordAction(base::UserMetricsAction("MobileToolbarBackOnNTP"));
    }
    base::RecordAction(base::UserMetricsAction("MobileToolbarBack"));
  } else if (sender == self.view.forwardButton) {
    if (self.isNTP) {
      base::RecordAction(base::UserMetricsAction("MobileToolbarForwardOnNTP"));
    }
    base::RecordAction(base::UserMetricsAction("MobileToolbarForward"));
  } else if (sender == self.view.reloadButton) {
    if (self.isNTP) {
      base::RecordAction(base::UserMetricsAction("MobileToolbarReloadOnNTP"));
    }
    base::RecordAction(base::UserMetricsAction("MobileToolbarReload"));
  } else if (sender == self.view.stopButton) {
    if (self.isNTP) {
      base::RecordAction(base::UserMetricsAction("MobileToolbarStopOnNTP"));
    }
    base::RecordAction(base::UserMetricsAction("MobileToolbarStop"));
  } else if (sender == self.view.toolsMenuButton) {
    if (self.isNTP) {
      base::RecordAction(base::UserMetricsAction("MobileToolbarShowMenuOnNTP"));
    }
    base::RecordAction(base::UserMetricsAction("MobileToolbarShowMenu"));
    if (self.adaptiveDelegate.isReaderModeActive) {
      base::RecordAction(
          base::UserMetricsAction("MobileToolbarShowMenuFromReaderMode"));
    }
  } else if (sender == self.view.tabGridButton) {
    if (self.isNTP) {
      base::RecordAction(
          base::UserMetricsAction("MobileToolbarShowStackViewOnNTP"));
      RecordHomeAction(IOSHomeActionType::kTabSwitcher, self.isStartSurface);
    }
    base::RecordAction(base::UserMetricsAction("MobileToolbarShowStackView"));
  } else if (sender == self.view.shareButton) {
    if (self.isNTP) {
      base::RecordAction(
          base::UserMetricsAction("MobileToolbarShareMenuOnNTP"));
    }
    base::RecordAction(base::UserMetricsAction("MobileToolbarShareMenu"));
  } else if (sender == self.view.openNewTabButton) {
    if (self.isNTP) {
      base::RecordAction(
          base::UserMetricsAction("MobileToolbarNewTabShortcutOnNTP"));
    }
    if (self.buttonFactory.style == ToolbarStyle::kIncognito) {
      base::RecordAction(
          base::UserMetricsAction("MobileToolbarNewIncognitoTabShortcut"));
    } else {
      base::RecordAction(
          base::UserMetricsAction("MobileToolbarNewTabShortcut"));
    }
    base::RecordAction(base::UserMetricsAction("MobileTabNewTab"));
  } else {
    NOTREACHED();
  }
}

// Configures `button` with the menu provider, making sure that the items are
// updated when the menu is presented. The `buttonType` is passed to the menu
// provider.
- (void)configureMenuProviderForButton:(UIButton*)button
                            buttonType:(AdaptiveToolbarButtonType)buttonType {
  // Adds an empty menu so the event triggers the first time.
  UIMenu* emptyMenu = [UIMenu menuWithChildren:@[]];
  button.menu = emptyMenu;

  [button removeActionForIdentifier:kContextMenuActionIdentifier
                   forControlEvents:UIControlEventMenuActionTriggered];

  __weak UIButton* weakButton = button;
  __weak __typeof(self) weakSelf = self;
  UIAction* action = [UIAction
      actionWithTitle:@""
                image:nil
           identifier:kContextMenuActionIdentifier
              handler:^(UIAction* uiAction) {
                base::RecordAction(
                    base::UserMetricsAction("MobileMenuToolbarMenuTriggered"));
                TriggerHapticFeedbackForImpact(UIImpactFeedbackStyleHeavy);
                weakButton.menu =
                    [weakSelf.menuProvider menuForButtonOfType:buttonType];
              }];
  [button addAction:action forControlEvents:UIControlEventMenuActionTriggered];
}

- (void)addLayoutGuideCenterToButtons {
  self.view.toolsMenuButton.layoutGuideCenter = self.layoutGuideCenter;
  self.view.tabGridButton.layoutGuideCenter = self.layoutGuideCenter;
  self.view.openNewTabButton.layoutGuideCenter = self.layoutGuideCenter;
  self.view.forwardButton.layoutGuideCenter = self.layoutGuideCenter;
  self.view.backButton.layoutGuideCenter = self.layoutGuideCenter;
  self.view.shareButton.layoutGuideCenter = self.layoutGuideCenter;
}

// Exits fullscreen.
- (void)exitFullscreen {
  [self.adaptiveDelegate
      exitFullscreen:FullscreenModeTransitionTrigger::kForcedByUser];
}

// Modifies the UI based on the UITraits that changed on the device.
- (void)updateUIOnTraitChange:(UITraitCollection*)previousTraitCollection {
  // Progress bar and buttons visibility.
  [self updateAllButtonsVisibility];
  if (CanShowTabStrip(self)) {
    [self.view.progressBar setHidden:YES animated:NO completion:nil];
  } else if (self.loading && self.hasOmnibox) {

    if (IsVivaldiRunning() && self.shouldShowProgressBar) {
    [self.view.progressBar setHidden:NO animated:NO completion:nil];
    } // End Vivaldi

  }

  // Restore locationBarContainer height with previous fullscreen progress.
  if (previousTraitCollection.preferredContentSizeCategory !=
      self.traitCollection.preferredContentSizeCategory) {
    [self updateLocationBarHeightForFullscreenProgress:
              self.previousFullscreenProgress];
  }
}

- (UIView*)locationBarContainer {
  return self.view.locationBarContainer;
}


#pragma mark - VIVALDI
// Returns the appropriate background color for toolbar. Important piece or code
// for non tab bar state.
- (UIColor*)toolbarBackgroundColorForType:(ToolbarType)type {

  // Default toolbar background
  UIColor *backgroundColor =
      self.buttonFactory.toolbarConfiguration.backgroundColor;

  // When omnibox is at the bottom primary toolbar should use clear color as
  // the accent color applied to the bottom toolbar.
  BOOL shouldUseClearBackground = type == ToolbarType::kPrimary &&
      self.isBottomOmniboxEnabled && !self.isTabBarEnabled;

  // Check if toolbar background with accent color should be used.
  BOOL shouldUseToolbarAccentColor = NO;

  // Common conditions applies to both primary and secondary toolbar.
  BOOL commonConditionsMet = !self.isIncognito && !self.isOmniboxFocused &&
      !self.isTabBarEnabled;
  if (type == ToolbarType::kSecondary) {
    shouldUseToolbarAccentColor =
        commonConditionsMet && self.isBottomOmniboxEnabled;
  } else {
    shouldUseToolbarAccentColor = commonConditionsMet;
  }

  if (shouldUseClearBackground) {
    backgroundColor = UIColor.clearColor;
  } else if (shouldUseToolbarAccentColor) {
    backgroundColor =
        self.buttonFactory.toolbarConfiguration.primaryToolbarAccentColor;

    // Dynamically adjust background color based on the page theme or custom
    // accent color
    if (self.isDynamicAccentColorEnabled) {
      // Use page theme color if not on a new tab page and the theme color
      // is available
      if (!self.isNTP && self.pageThemeColor) {
        BOOL shouldUseDefaultThemeColor =
            [VivaldiGlobalHelpers
                shouldUseDefaultThemeColor:self.pageThemeColor];
        if (!shouldUseDefaultThemeColor) {
          backgroundColor = self.pageThemeColor;
        }
      }
    } else {
      // For primary toolbar always show custom accent color. But, for secondary
      // toolbar show the accent color only when omnibox is at the bottom.
      if ((self.isBottomOmniboxEnabled && type == ToolbarType::kSecondary) ||
          type == ToolbarType::kPrimary) {
        backgroundColor = self.customAccentColor;
      }
    }
  }

  return backgroundColor;
}

#pragma mark - Setters
- (void)setIsOmniboxFocused:(BOOL)focused {
  if (_isOmniboxFocused == focused) {
    return;
  }
  _isOmniboxFocused = focused;
  [self updateBackgroundColor];
}

#pragma mark - ToolbarConsumer (Vivaldi)
- (void)reloadButtonsWithNewTabPage:(BOOL)isNewTabPage
                  desktopTabEnabled:(BOOL)desktopTabEnabled {
  [self.view reloadButtonsWithNewTabPage:isNewTabPage
                       desktopTabEnabled:desktopTabEnabled];
}

- (void)setIsTabBarEnabled:(BOOL)enabled {
  if (_isTabBarEnabled == enabled) {
    return;
  }
  _isTabBarEnabled = enabled;
  [self updateBackgroundColor];
}

- (void)setIsBottomOmniboxEnabled:(BOOL)enabled {
  if (_isBottomOmniboxEnabled == enabled) {
    return;
  }
  _isBottomOmniboxEnabled = enabled;
  [self updateBackgroundColor];
}

- (void)setIsDynamicAccentColorEnabled:(BOOL)enabled {
  if (_isDynamicAccentColorEnabled == enabled) {
    return;
  }
  _isDynamicAccentColorEnabled = enabled;
  [self updateBackgroundColor];
}

- (void)setPageThemeColor:(UIColor*)pageThemeColor {
  if ([_pageThemeColor isEqual:pageThemeColor]) {
    return;
  }
  _pageThemeColor = pageThemeColor;
  [self updateBackgroundColor];
}

- (void)setCustomAccentColor:(UIColor*)accentColor {
  if ([_customAccentColor isEqual:accentColor]) {
    return;
  }
  _customAccentColor = accentColor;
  [self updateBackgroundColor];
}

- (void)setIsHomepageEnabled:(BOOL)enabled {
  self.view.homePageEnabled = enabled;
}

#pragma mark - Private
- (void)refreshToolbarButtonsGuide {
  [self updateAllButtonsVisibility];
}

- (BOOL)isIncognito {
  return self.buttonFactory.toolbarConfiguration.style ==
              ToolbarStyle::kIncognito;
}
// End Vivaldi

@end
