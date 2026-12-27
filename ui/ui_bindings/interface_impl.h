// Copyright (c) 2026 Vivaldi Technologies AS. All rights reserved.

#include "base/memory/weak_ptr.h"
#include "chrome/browser/bitmap_fetcher/bitmap_fetcher_service.h"
#include "mojo/public/cpp/bindings/receiver.h"
#include "ui/ui_bindings/vivaldi_ui_bindings.mojom.h"

class Profile;
class SkBitmap;

namespace content {
class RenderFrameHost;
}

namespace vivaldi {

void BindVivaldiWebUIUtilities(
    content::RenderFrameHost* render_frame_host,
    mojo::PendingReceiver<vivaldi::mojom::Utilities> receiver);

class UtilitiesImpl : public mojom::Utilities {
 public:
  explicit UtilitiesImpl(content::RenderFrameHost* render_frame_host);
  UtilitiesImpl(const UtilitiesImpl&) = delete;
  UtilitiesImpl& operator=(const UtilitiesImpl&) = delete;

  ~UtilitiesImpl() override;

  // vivaldi::mojom::Utilities
  void GetPalette(const std::string& image_url,
                  std::optional<uint32_t> resolution,
                  GetPaletteCallback callback) override;

 private:
  class PaletteRequest {
   private:
    BitmapFetcherService::RequestId request_id_;
    GetPaletteCallback pending_getpalette_callback_;

   public:
    PaletteRequest(BitmapFetcherService::RequestId request_id,
                   GetPaletteCallback callback)
        : request_id_(request_id),
          pending_getpalette_callback_(std::move(callback)) {}

    ~PaletteRequest() = default;

    BitmapFetcherService::RequestId request_id() { return request_id_; }

    GetPaletteCallback pending_getpalette_callback() {
      return std::move(pending_getpalette_callback_);
    }
  };

  // Queue lenght of GetPalette calls. Used to index the entries.
  // Since the callback needs the request id we need to make a lookup table.
  uint32_t request_number_ = 0;

  // Cancel all not started requests and call the callbacks.
  void CancelPendingGetPaletteCalls();
  void OnBitmapFetched(uint32_t id, const SkBitmap bitmap);

  std::map<uint32_t, std::unique_ptr<PaletteRequest>> request_entries_;

  Profile* profile_;
  std::optional<uint32_t> resolution_;
  base::WeakPtrFactory<UtilitiesImpl> weak_factory_{this};
};

}  // namespace vivaldi
