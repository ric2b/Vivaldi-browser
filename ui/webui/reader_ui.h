// Copyright (c) 2026 Vivaldi Technologies AS. All rights reserved

#ifndef UI_WEBUI_READER_UI_H_
#define UI_WEBUI_READER_UI_H_

#include "content/public/browser/web_ui.h"
#include "content/public/browser/web_ui_controller.h"

namespace vivaldi {

extern const char kVivaldiReaderHost[];

class ReaderUI : public content::WebUIController {
 public:
  explicit ReaderUI(content::WebUI* web_ui);
  ReaderUI(const ReaderUI&) = delete;
  ReaderUI& operator=(const ReaderUI&) = delete;
  ~ReaderUI() override;
};

}  // namespace vivaldi

#endif  // UI_WEBUI_READER_UI_H_
