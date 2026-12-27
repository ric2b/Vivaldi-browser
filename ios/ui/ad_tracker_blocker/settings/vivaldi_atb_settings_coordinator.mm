// Copyright 2026 Vivaldi Technologies. All rights reserved.

#import "ios/ui/ad_tracker_blocker/settings/vivaldi_atb_settings_coordinator.h"

#import <UIKit/UIKit.h>

#import "ios/chrome/browser/shared/model/browser/browser.h"
#import "ios/chrome/browser/shared/public/commands/command_dispatcher.h"
#import "ios/chrome/browser/shared/public/commands/open_new_tab_command.h"
#import "ios/chrome/browser/shared/public/commands/scene_commands.h"
#import "ios/ui/ad_tracker_blocker/settings/settings_view_swift.h"
#import "ios/ui/ad_tracker_blocker/settings/vivaldi_atb_settings_mediator.h"
#import "ios/ui/helpers/helpers_swift.h"
#import "net/base/apple/url_conversions.h"
#import "url/gurl.h"

@interface VivaldiATBSettingsCoordinator () <
    VivaldiHostingControllerPresentationDelegate>
@property(nonatomic, strong) VivaldiATBSettingsMediator* mediator;
@property(nonatomic, strong) VivaldiATBSettingsViewProvider* viewProvider;
@property(nonatomic, weak) UINavigationController* navigationController;
@property(nonatomic, weak) UIViewController* settingsViewController;
@end

@implementation VivaldiATBSettingsCoordinator

- (void)start {
  [super start];

  UINavigationController* navigationController =
      [self.baseViewController isKindOfClass:[UINavigationController class]]
          ? (UINavigationController*)self.baseViewController
          : self.baseViewController.navigationController;
  if (!navigationController) {
    return;
  }
  self.navigationController = navigationController;

  self.viewProvider = [[VivaldiATBSettingsViewProvider alloc] init];
  self.mediator =
      [[VivaldiATBSettingsMediator alloc] initWithBrowser:self.browser];
  self.viewProvider.settingsStateConsumer = self.mediator;
  self.mediator.consumer = self.viewProvider;

  [self observeViewEvents];
  UIViewController* settingsViewController = [self.viewProvider
      makeSettingsViewControllerWithPresentationDelegate:self];
  self.settingsViewController = settingsViewController;
  [navigationController pushViewController:settingsViewController animated:YES];
}

- (void)stop {
  [super stop];
  [self.mediator disconnect];
  self.mediator = nil;
  self.viewProvider = nil;
  self.navigationController = nil;
  self.settingsViewController = nil;
}

- (void)observeViewEvents {
  __weak __typeof(self) weakSelf = self;

  [self.viewProvider observeAddLevelTap:^{
    [weakSelf.navigationController
        pushViewController:[weakSelf.viewProvider makeAddLevelViewController]
                  animated:YES];
  }];
  [self.viewProvider observeEditLevelTap:^(NSNumber* categoryID) {
    UIViewController* viewController = [weakSelf.viewProvider
        makeEditLevelViewControllerWithCategoryID:categoryID];
    if (viewController) {
      [weakSelf.navigationController pushViewController:viewController
                                               animated:YES];
    }
  }];
  [self.viewProvider observeLevelEditingFinished:^{
    [weakSelf.navigationController popViewControllerAnimated:YES];
  }];

  [self.viewProvider observeAddSourceTap:^{
    [weakSelf.navigationController
        pushViewController:[weakSelf.viewProvider makeAddSourceViewController]
                  animated:YES];
  }];

  [self.viewProvider observeAddExceptionTap:^{
    [weakSelf.navigationController
        pushViewController:[weakSelf
                                   .viewProvider makeAddExceptionViewController]
                  animated:YES];
  }];

  [self.viewProvider observeManageExceptionsTap:^{
    [weakSelf.navigationController
        pushViewController:[weakSelf.viewProvider
                                   makeManageExceptionsViewController]
                  animated:YES];
  }];

  [self.viewProvider observeMoreSettingsTap:^{
    [weakSelf.navigationController
        pushViewController:[weakSelf
                                   .viewProvider makeMoreSettingsViewController]
                  animated:YES];
  }];

  [self.viewProvider observeEditExceptionTap:^(NSString* domain) {
    [weakSelf.navigationController
        pushViewController:[weakSelf.viewProvider
                               makeEditExceptionViewControllerWithDomain:domain]
                  animated:YES];
  }];

  [self.viewProvider observeExceptionEditingFinished:^{
    if (weakSelf.settingsViewController) {
      [weakSelf.navigationController
          popToViewController:weakSelf.settingsViewController
                     animated:YES];
    }
  }];

  [self.viewProvider observeAllExceptionsRemoved:^{
    if (weakSelf.settingsViewController) {
      [weakSelf.navigationController
          popToViewController:weakSelf.settingsViewController
                     animated:YES];
    }
  }];

  [self.viewProvider observeSourceAdded:^{
    [weakSelf.navigationController popViewControllerAnimated:YES];
  }];

  [self.viewProvider observeEditSourceTap:^(uint32_t sourceID) {
    [weakSelf.navigationController
        pushViewController:
            [weakSelf.viewProvider
                makeEditSourceViewControllerWithSourceID:sourceID]
                  animated:YES];
  }];

  [self.viewProvider observeSourceEditingFinished:^{
    [weakSelf.navigationController popViewControllerAnimated:YES];
  }];

  [self.viewProvider observeHomepageTap:^(NSURL* URL) {
    __strong __typeof(weakSelf) strongSelf = weakSelf;
    if (!strongSelf) {
      return;
    }

    const GURL homepageURL = net::GURLWithNSURL(URL);
    if (!homepageURL.is_valid()) {
      return;
    }

    OpenNewTabCommand* command =
        [OpenNewTabCommand commandWithURLFromChrome:homepageURL];
    id<SceneCommands> applicationHandler = HandlerForProtocol(
        strongSelf.browser->GetCommandDispatcher(), SceneCommands);
    [applicationHandler closePresentedViewsAndOpenURL:command];
  }];

  [self.viewProvider observeDoneTap:^{
    [weakSelf.delegate vivaldiATBSettingsCoordinatorDidFinish:weakSelf];
  }];
}

#pragma mark - VivaldiHostingControllerPresentationDelegate

- (void)hostingController:(UIViewController*)hostingController
                didMoveTo:(UIViewController*)parent {
  DCHECK_EQ(self.settingsViewController, hostingController);
  [self.delegate vivaldiATBSettingsCoordinatorWasRemoved:self];
}

@end
