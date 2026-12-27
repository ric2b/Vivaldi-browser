// Copyright (c) 2022 Vivaldi Technologies AS. All rights reserved.

#ifndef UI_VIEWS_VIVALDI_NATIVE_WIDGET_H_
#define UI_VIEWS_VIVALDI_NATIVE_WIDGET_H_

#include <memory>

class VivaldiBrowserWindow;

namespace views {
class NativeWidget;
}

std::unique_ptr<views::NativeWidget> CreateVivaldiNativeWidget(
    VivaldiBrowserWindow* window);

// Used on Windows to reset the window_ pointer when the BrowserWindow is
// destroyed. This is to avoid re-entrant access to window_. (We might get
// called from Windows messages.)
void SetVivaldiBrowserWindow(views::NativeWidget* widget,
                             VivaldiBrowserWindow* window);

#endif  // UI_VIEWS_VIVALDI_NATIVE_WIDGET_H_
