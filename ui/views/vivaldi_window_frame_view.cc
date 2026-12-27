// Copyright (c) 2025 Vivaldi Technologies AS. All rights reserved.

#include "ui/views/vivaldi_window_frame_view.h"

#include "build/build_config.h"
#include "ui/display/screen.h"
#include "ui/views/event_monitor.h"
#include "ui/views/widget/widget.h"
#include "ui/vivaldi_browser_window.h"

VivaldiWindowFrameEventObserver::VivaldiWindowFrameEventObserver(
    VivaldiBrowserWindow* window)
    : window_(window) {
  event_monitor_ = views::EventMonitor::CreateWindowMonitor(
      this, window_->GetNativeWindow(),
      {ui::EventType::kMouseMoved, ui::EventType::kMouseDragged});
}

VivaldiWindowFrameEventObserver::~VivaldiWindowFrameEventObserver() {
  event_monitor_.reset();
}

void VivaldiWindowFrameEventObserver::OnEvent(const ui::Event& event) {
  if (event.IsMouseEvent()) {
    OnMouseEvent(*event.AsMouseEvent());
  }
}

void VivaldiWindowFrameEventObserver::OnMouseEvent(
    const ui::MouseEvent& event) {
  if (event.type() != ui::EventType::kMouseMoved &&
      event.type() != ui::EventType::kMouseDragged) {
    return;
  }

#if BUILDFLAG(IS_MAC)
  // macOS coalesces mouse-moved events, so the location carried by an event can
  // lag behind the pointer by a frame or more - on a fast flick out of the
  // window that looks like a position from somewhere else entirely. Asking for
  // the live cursor position is in-process on macOS (no IPC), and it is already
  // in screen coordinates.
  gfx::Point point = display::Screen::Get()->GetCursorScreenPoint();
#else
  // |event.x()|/|event.y()| are relative to the deepest window under the
  // pointer, not to this window: web contents, tooltips, menus and any other
  // child window have their own origin, which would report the mouse somewhere
  // it never was. Aura resolves |root_location| to real screen coordinates for
  // the event target, the space ReportMousePosition() works in.
  gfx::Point point = event.root_location();
#endif

  window_->ReportMousePosition(point,
                               event.type() == ui::EventType::kMouseDragged);
}

VivaldiNativeFrameView::VivaldiNativeFrameView(VivaldiBrowserWindow* window)
    : NativeFrameView(window->GetWidget()),
      window_(window),
      window_frame_event_observer_(
          std::make_unique<VivaldiWindowFrameEventObserver>(window_)) {}

VivaldiNativeFrameView::~VivaldiNativeFrameView() = default;
