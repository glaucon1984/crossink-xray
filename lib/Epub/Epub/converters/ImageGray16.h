#pragma once

#include <GfxRenderer.h>

// 1 where a book page's pictures are kept in 16 levels instead of four: on
// panels whose frames can go out as 16-level images with every level shown
// (see GfxRenderer::beginGrayFrame). Their grayscale pixel caches then hold
// four bits a pixel.
#if defined(CROSSPOINT_GRAY_UI_FULL_TONE) && CROSSPOINT_GRAY_UI_FULL_TONE
#define CROSSINK_IMAGE_GRAY16 1
#else
#define CROSSINK_IMAGE_GRAY16 0
#endif

// True while pictures drawn now are shown in their 16 levels: a gray frame is
// recording them. Such a frame is complemented whole in Night Mode, so its
// pictures keep their levels there too.
inline bool imageRecordsGray16(const GfxRenderer& renderer) {
#if CROSSINK_IMAGE_GRAY16
  return renderer.gray16InkTarget() != nullptr;
#else
  (void)renderer;
  return false;
#endif
}
