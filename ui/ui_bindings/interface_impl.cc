// Copyright (c) 2026 Vivaldi Technologies AS. All rights reserved.

#include "ui/ui_bindings/interface_impl.h"

#include "app/vivaldi_constants.h"
#include "base/containers/fixed_flat_map.h"
#include "chrome/browser/bitmap_fetcher/bitmap_fetcher_service.h"
#include "chrome/browser/bitmap_fetcher/bitmap_fetcher_service_factory.h"
#include "chrome/browser/profiles/profile.h"
#include "content/browser/site_instance_impl.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/site_instance.h"
#include "extensions/common/constants.h"
#include "mojo/public/cpp/bindings/receiver.h"
#include "mojo/public/cpp/bindings/self_owned_receiver.h"
#include "third_party/skia/include/core/SkBitmap.h"
#include "ui/gfx/favicon_size.h"
#include "ui/gfx/geometry/rect.h"
#include "ui/gfx/geometry/skia_conversions.h"
#include "ui/gfx/image/image.h"

namespace vivaldi {

UtilitiesImpl::UtilitiesImpl(content::RenderFrameHost* render_frame_host) {
  profile_ =
      Profile::FromBrowserContext(render_frame_host->GetBrowserContext());
}

UtilitiesImpl::~UtilitiesImpl() {
  std::vector<vivaldi::mojom::RGBPtr> empty_result;
  for (auto& pair : request_entries_) {
    std::unique_ptr<PaletteRequest> entry = std::move(pair.second);
    std::move(entry->pending_getpalette_callback())
        .Run(std::move(empty_result));
  }
  request_entries_.clear();
}

void UtilitiesImpl::CancelPendingGetPaletteCalls() {
  BitmapFetcherService* bitmap_fetcher_service =
      BitmapFetcherServiceFactory::GetForBrowserContext(profile_);
  if (bitmap_fetcher_service) {
    std::vector<vivaldi::mojom::RGBPtr> empty_result;
    for (auto& pair : request_entries_) {
      std::unique_ptr<PaletteRequest> entry = std::move(pair.second);
      bitmap_fetcher_service->CancelRequest(entry->request_id());
      std::move(entry->pending_getpalette_callback())
          .Run(std::move(empty_result));
    }
    request_entries_.clear();
    request_number_ = 0;
  }
}

void UtilitiesImpl::GetPalette(const std::string& image_url,
                               std::optional<uint32_t> resolution,
                               GetPaletteCallback callback) {

  // Cancel any pending calls since there cannot be more than one result.
  CancelPendingGetPaletteCalls();
  GURL url = GURL(image_url);
  if (!url.is_valid()) {
    std::vector<vivaldi::mojom::RGBPtr> result;
    std::move(callback).Run(std::move(result));
    return;
  }

  resolution_ = std::move(resolution);
  BitmapFetcherService* bitmap_fetcher_service =
      BitmapFetcherServiceFactory::GetForBrowserContext(profile_);

  BitmapFetcherService::RequestId request_id =
      bitmap_fetcher_service->RequestImage(
      url,
      base::BindOnce(&UtilitiesImpl::OnBitmapFetched,
                                weak_factory_.GetWeakPtr(), request_number_));

  std::unique_ptr<PaletteRequest> entry =
      std::make_unique<PaletteRequest>(
      request_id, std::move(callback));

  request_entries_[request_number_++] = std::move(entry);

}

#define BRIGHT_COLOR_THRESHOLD 240
std::map<SkColor, unsigned int> GetTopColors(SkBitmap& image) {
  // The unique colors found with occurence.
  std::map<SkColor, unsigned int> color_map;

  SkColor color;
  for (int y = 0; y < image.height(); ++y) {
    for (int x = 0; x < image.width(); ++x) {
      color = image.getColor(x, y);

      bool is_alphatransparent = SkColorGetA(color) < SK_AlphaOPAQUE;
      bool is_bright = (SkColorGetR(color) > BRIGHT_COLOR_THRESHOLD &&
                        SkColorGetG(color) > BRIGHT_COLOR_THRESHOLD &&
                        SkColorGetB(color) > BRIGHT_COLOR_THRESHOLD);

      if (is_alphatransparent || is_bright) {
        continue;
      }

      // Check if the color already was recorded, and update frequency.
      auto color_it = color_map.find(color);
      if (color_it == color_map.end()) {
        color_map.insert(std::make_pair(color, 1));
      } else {
        color_it->second++;
      }
    }
  }
  return color_map;
}

void UtilitiesImpl::OnBitmapFetched(uint32_t result_id,
                                    const SkBitmap bitmap) {

  auto it = request_entries_.find(result_id);
  if (it == request_entries_.end()) {
    // Gets here if a new GetPalette call is done before a response has arrived from an old call.
    //DCHECK(false);
    return;
  }

  std::unique_ptr<PaletteRequest> entry = std::move(it->second);
  request_entries_.erase(it);

  GetPaletteCallback callback = entry->pending_getpalette_callback();

  if (bitmap.empty()) {
    std::vector<vivaldi::mojom::RGBPtr> failed_result;
    std::move(callback)
        .Run(std::move(failed_result));
    return;
  }

  // Resize the image.
  uint32_t resolution = resolution_.value_or(gfx::kFaviconSize);

  // Only do this once.
  resolution_.reset();

  gfx::Rect resized_rect(resolution, resolution);

  // How exact is this resize compared to:
  //  canvas.width = size;
  //  canvas.height = size;
  //  context.imageSmoothingEnabled = false;
  //  context.drawImage(image, 0, 0, size, size);

  SkBitmap resized_image;
  if (!bitmap.extractSubset(&resized_image, gfx::RectToSkIRect(resized_rect))) {
    // Failed return blank.
    std::vector<vivaldi::mojom::RGBPtr> failed_result;
    std::move(callback).Run(std::move(failed_result));
    return;
  }

  // Maximum amount of colors.
  const int maxPaletteSize = 10;

  // The unique colors found with occurence.
  std::map<SkColor, unsigned int> color_map = GetTopColors(resized_image);

  // We could use a vector from the start, but we need |find|.
  std::vector<std::pair<SkColor, unsigned int>> sorted_colors(color_map.begin(),
                                                              color_map.end());

  std::sort(sorted_colors.begin(), sorted_colors.end(),
            [](const std::pair<SkColor, unsigned int>& a,
               const std::pair<SkColor, unsigned int>& b) {
              // If occurrence is bigger.
              return a.second > b.second;
            });

  std::vector<vivaldi::mojom::RGBPtr> result;

  int colors_sampled = 0;
  for (const auto& color_it : sorted_colors) {
    if (++colors_sampled > maxPaletteSize) {
      // Enough samples are made, bail.
      break;
    }

    SkColor skColor = color_it.first;

    vivaldi::mojom::RGBPtr rgb_color = vivaldi::mojom::RGB::New(
        SkColorGetR(skColor), SkColorGetG(skColor), SkColorGetB(skColor));

    result.push_back(std::move(rgb_color));

  }

  std::move(callback).Run(std::move(result));
}

}  // namespace vivaldi
