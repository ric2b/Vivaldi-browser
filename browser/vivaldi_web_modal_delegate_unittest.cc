// Copyright (c) 2026 Vivaldi Technologies AS. All rights reserved.

// Run: unit_tests --gtest_filter="VivaldiWebModalDelegateTest.*"

#include "chrome/browser/ui/browser.h"
#include "chrome/browser/ui/browser_window.h"
#include "chrome/browser/ui/browser_window/public/create_browser_window.h"
#include "chrome/browser/ui/tabs/tab_model.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/test/base/browser_with_test_window_test.h"
#include "components/web_modal/web_contents_modal_dialog_manager.h"
#include "components/web_modal/web_contents_modal_dialog_manager_delegate.h"
#include "content/public/browser/web_contents.h"
#include "content/public/test/web_contents_tester.h"

namespace {

using web_modal::WebContentsModalDialogManager;

class StubManagerDelegate
    : public web_modal::WebContentsModalDialogManagerDelegate {};

class VivaldiWebModalDelegateTest : public BrowserWithTestWindowTest {
 public:
  VivaldiWebModalDelegateTest() = default;

  std::unique_ptr<BrowserWindowInterface> CreateBrowser(
      Profile* profile,
      Browser::Type browser_type,
      bool hosted_app,
      BrowserWindow* browser_window) override {
    BrowserWindowCreateParams params(profile, /*user_gesture=*/false);
    params.type = browser_type;
    params.is_vivaldi = true;
    params.window = browser_window;
    // Deprecated, but it is the only way to get a Browser that the test owns.
    return DeprecatedCreateOwnedBrowserWindowForTesting(std::move(params));
  }

  std::unique_ptr<content::WebContents> CreateContents() {
    return content::WebContentsTester::CreateTestWebContents(profile(),
                                                             nullptr);
  }

  StubManagerDelegate& stub_delegate() { return stub_delegate_; }

 private:
  StubManagerDelegate stub_delegate_;
};

// A delegate set by the window the contents came from must not survive the
// move here: when that window closes, the pointer dangles.
TEST_F(VivaldiWebModalDelegateTest,
       InsertOverwritesADelegateFromAnotherWindow) {
  ASSERT_TRUE(browser()->is_vivaldi());

  std::unique_ptr<content::WebContents> contents = CreateContents();
  content::WebContents* raw_contents = contents.get();

  WebContentsModalDialogManager::CreateForWebContents(raw_contents);
  WebContentsModalDialogManager* manager =
      WebContentsModalDialogManager::FromWebContents(raw_contents);
  ASSERT_TRUE(manager);
  manager->SetDelegate(&stub_delegate());

  browser()->tab_strip_model()->AppendWebContents(std::move(contents),
                                                  /*foreground=*/false);

  EXPECT_NE(manager->delegate(), &stub_delegate());
}

// The delegate is owned by the window, so it has to go when the tab leaves.
TEST_F(VivaldiWebModalDelegateTest, DetachingTabClearsTheWindowOwnedDelegate) {
  ASSERT_TRUE(browser()->is_vivaldi());

  std::unique_ptr<content::WebContents> contents = CreateContents();
  content::WebContents* raw_contents = contents.get();
  browser()->tab_strip_model()->AppendWebContents(std::move(contents),
                                                  /*foreground=*/false);

  WebContentsModalDialogManager* manager =
      WebContentsModalDialogManager::FromWebContents(raw_contents);
  ASSERT_TRUE(manager);
  manager->SetDelegate(&stub_delegate());

  // Detach instead of close, so the contents survive the removal and the
  // manager can still be inspected.
  std::unique_ptr<tabs::TabModel> tab =
      browser()->tab_strip_model()->DetachTabAtForInsertion(0);
  ASSERT_TRUE(tab);

  EXPECT_EQ(manager->delegate(), nullptr);
}

}  // namespace
