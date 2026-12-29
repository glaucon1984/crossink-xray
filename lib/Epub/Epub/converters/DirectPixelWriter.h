#pragma once

#include <BitmapHelpers.h>
#include <GfxRenderer.h>
#include <HalDisplay.h>
#include <stdint.h>

#include "DitherUtils.h"
#include "ImageGray16.h"

// Direct framebuffer writer that eliminates per-pixel overhead from the image
// rendering hot path.  Pre-computes orientation transform as linear coefficients
// and caches render-mode state so pixel writes avoid renderer method calls.
// The standalone viewer may map shades to B&W; inline pages supply final pixels.
//
// Caller is responsible for ensuring (outX, outY) are within screen bounds.
// ImageBlock::render() already validates this before entering the pixel loop,
// and the JPEG/PNG callbacks pre-clamp destination ranges to screen bounds.
struct DirectPixelWriter {
  uint8_t* fb;
  GfxRenderer::RenderMode mode;
  bool grayscale;
  bool finalMonochrome;
  bool absoluteGray;
  // 16-level pixels (0 black .. 15 white) instead of the four of the planes.
  // ink is where a gray frame takes them (null outside one), a byte per panel
  // pixel; inkComplement stores them complemented, as Night Mode needs.
  bool gray16 = false;
  uint8_t* ink = nullptr;
  int inkStride = 0;
  bool inkComplement = false;
  int logicalRow;
  uint16_t displayWidthBytes;  // Runtime framebuffer stride (X4: 100, X3: 99)
  // Active write target: for tiled grayscale, fb is the band scratch, originY is
  // the band's top physical row, and clipRows is the band height. Off-band
  // pixels are dropped. With no strip active these collapse to the full frame
  // (originY 0, clipRows panelHeight) so the clip doubles as a bounds guard.
  int originY;
  int clipRows;

  // Orientation is collapsed into a linear transform:
  //   phyX = phyXBase + x * phyXStepX + y * phyXStepY
  //   phyY = phyYBase + x * phyYStepX + y * phyYStepY
  int phyXBase, phyYBase;
  int phyXStepX, phyYStepX;  // per logical-X step
  int phyXStepY, phyYStepY;  // per logical-Y step

  // Row-precomputed: the Y-dependent portion of the physical coords
  int rowPhyXBase, rowPhyYBase;

  void init(GfxRenderer& renderer, const bool imageGrayscale = true, const bool monoPixels = false,
            const bool wide = false) {
    fb = renderer.getWriteTarget();
    originY = renderer.getWriteOriginY();
    clipRows = renderer.getWriteRows();
    mode = renderer.getRenderMode();
    absoluteGray = renderer.grayPlanesAreAbsolute();
    // Night Mode suppresses grayscale overlays, so its BW image must retain
    // midtones through dithering instead of leaving an unfinished silhouette.
    grayscale = imageGrayscale && !renderer.isDisplayInverted();
    finalMonochrome = monoPixels;
    displayWidthBytes = renderer.getDisplayWidthBytes();
    gray16 = false;
    ink = nullptr;
#if CROSSINK_IMAGE_GRAY16
    gray16 = wide && !monoPixels;
    if (gray16) {
      ink = renderer.gray16InkTarget();
      inkStride = renderer.getDisplayWidth();
      inkComplement = renderer.isDisplayInverted();
    }
#else
    (void)wide;
#endif

    const int phyW = renderer.getDisplayWidth();
    const int phyH = renderer.getDisplayHeight();

    switch (renderer.getOrientation()) {
      case GfxRenderer::Portrait:
        // phyX = y, phyY = (phyH-1) - x
        phyXBase = 0;
        phyYBase = phyH - 1;
        phyXStepX = 0;
        phyYStepX = -1;
        phyXStepY = 1;
        phyYStepY = 0;
        break;
      case GfxRenderer::LandscapeClockwise:
        // phyX = (phyW-1) - x, phyY = (phyH-1) - y
        phyXBase = phyW - 1;
        phyYBase = phyH - 1;
        phyXStepX = -1;
        phyYStepX = 0;
        phyXStepY = 0;
        phyYStepY = -1;
        break;
      case GfxRenderer::PortraitInverted:
        // phyX = (phyW-1) - y, phyY = x
        phyXBase = phyW - 1;
        phyYBase = 0;
        phyXStepX = 0;
        phyYStepX = 1;
        phyXStepY = -1;
        phyYStepY = 0;
        break;
      case GfxRenderer::LandscapeCounterClockwise:
        // phyX = x, phyY = y
        phyXBase = 0;
        phyYBase = 0;
        phyXStepX = 1;
        phyYStepX = 0;
        phyXStepY = 0;
        phyYStepY = 1;
        break;
      default:
        // Fallback to LandscapeCounterClockwise (identity transform)
        phyXBase = 0;
        phyYBase = 0;
        phyXStepX = 1;
        phyYStepX = 0;
        phyXStepY = 0;
        phyYStepY = 1;
        break;
    }
  }

  // Call once per row before the column loop.
  // Pre-computes the Y-dependent portion so writePixel() only needs the X part.
  inline void beginRow(int logicalY) {
    logicalRow = logicalY;
    rowPhyXBase = phyXBase + logicalY * phyXStepY;
    rowPhyYBase = phyYBase + logicalY * phyYStepY;
  }

  // Write a single 2-bit dithered pixel value to the framebuffer.
  // Must be called after beginRow() for the current row.
  // No bounds checking — caller guarantees coordinates are valid.
  inline void writePixel(int logicalX, uint8_t pixelValue) const {
    if (gray16) {
      writeGray16(logicalX, pixelValue);
      return;
    }
    // Determine whether to draw based on render mode
    bool draw;
    bool state;
    switch (mode) {
      case GfxRenderer::BW:
        // For inline monochrome use the final black/white pixel unchanged.
        // Keep the standalone viewer's existing four-level fallback.
        draw = finalMonochrome ? pixelValue == 0
               : grayscale
                   ? pixelValue < 3
                   : pixelValue * 85 <
                         bayer4x4[(logicalRow + (logicalX >> 2)) & 3][(logicalX + (logicalRow >> 2)) & 3] * 16 + 8;
        // Replace white pixels too: a redraw can start from an image whose
        // polarity was already preserved, rather than a cleared background.
        state = draw;
        draw = true;
        break;
      case GfxRenderer::GRAYSCALE_MSB:
      case GfxRenderer::GRAYSCALE_LSB: {
        if (finalMonochrome) return;
        const auto pixel = grayPlanePixel(pixelValue, mode == GfxRenderer::GRAYSCALE_MSB, absoluteGray);
        draw = pixel.write;
        state = pixel.black;
        break;
      }
      default:
        return;
    }

    if (!draw) return;

    const int phyX = rowPhyXBase + logicalX * phyXStepX;
    const int phyY = rowPhyYBase + logicalX * phyYStepX;

    // Band-local row. The unsigned compare drops both off-band pixels (strip
    // mode) and any out-of-frame row (full-frame mode) in one branch.
    const int sy = phyY - originY;
    if (static_cast<unsigned>(sy) >= static_cast<unsigned>(clipRows)) return;

    const uint32_t byteIndex = static_cast<uint32_t>(sy) * displayWidthBytes + (phyX >> 3);
    const uint8_t bitMask = 1 << (7 - (phyX & 7));

    if (state) {
      fb[byteIndex] &= ~bitMask;  // Clear bit (draw black)
    } else {
      fb[byteIndex] |= bitMask;  // Set bit (draw white)
    }
  }

  // Write a 16-level pixel (0 black .. 15 white). In a gray frame the level is
  // recorded beside the framebuffer, which gets the picture dithered to black
  // and white for whatever falls back to it. Outside one the pixel is reduced
  // to the four levels of the grayscale planes and their B/W base.
  inline void writeGray16(int logicalX, uint8_t level) const {
    bool state;
    switch (mode) {
      case GfxRenderer::BW:
        state = ink ? level * 17 < bayer4x4[logicalRow & 3][logicalX & 3] * 16 + 8 : (level >> 2) < 3;
        break;
      case GfxRenderer::GRAYSCALE_MSB:
      case GfxRenderer::GRAYSCALE_LSB: {
        const auto pixel = grayPlanePixel(level >> 2, mode == GfxRenderer::GRAYSCALE_MSB, absoluteGray);
        if (!pixel.write) return;
        state = pixel.black;
        break;
      }
      default:
        return;
    }

    const int phyX = rowPhyXBase + logicalX * phyXStepX;
    const int phyY = rowPhyYBase + logicalX * phyYStepX;
    const int sy = phyY - originY;
    if (static_cast<unsigned>(sy) >= static_cast<unsigned>(clipRows)) return;

    const uint32_t byteIndex = static_cast<uint32_t>(sy) * displayWidthBytes + (phyX >> 3);
    const uint8_t bitMask = 1 << (7 - (phyX & 7));
    if (state) {
      fb[byteIndex] &= ~bitMask;
    } else {
      fb[byteIndex] |= bitMask;
    }
    if (ink && mode == GfxRenderer::BW) {
      ink[static_cast<size_t>(phyY) * inkStride + phyX] = inkComplement ? level : static_cast<uint8_t>(15 - level);
    }
  }
};

// Direct cache writer that eliminates per-pixel overhead from PixelCache::setPixel().
// Pre-computes row pointer so the inner loop is just byte index + bit manipulation.
//
// The cache buffer is a small streaming band (e.g. 16 rows), not the full image,
// so a band-relative row/column that lands outside it would corrupt adjacent
// heap. This writer therefore bounds-checks every access: beginRow() invalidates
// the row when it falls outside the band, and writePixel() drops out-of-range
// columns. This path only runs during the single decode that populates the
// cache, never on the screen render hot path, so the checks are cheap.
struct DirectCacheWriter {
  uint8_t* buffer;
  int bytesPerRow;
  int bandRows;
  int originX;
  bool wide = false;  // four bits a pixel (16 levels) instead of two
  uint8_t* rowPtr;    // Pre-computed for current row; nullptr if row is out of band

  void init(uint8_t* cacheBuffer, int cacheBytesPerRow, int cacheBandRows, int cacheOriginX,
            const bool widePixels = false) {
    wide = widePixels;
    buffer = cacheBuffer;
    bytesPerRow = cacheBytesPerRow;
    bandRows = cacheBandRows;
    originX = cacheOriginX;
    rowPtr = nullptr;
  }

  // Call once per row before the column loop. Drops rows outside the band.
  inline void beginRow(int screenY, int cacheOriginY) {
    const int localRow = screenY - cacheOriginY;
    rowPtr = (static_cast<unsigned>(localRow) < static_cast<unsigned>(bandRows))
                 ? buffer + (size_t)localRow * bytesPerRow
                 : nullptr;
  }

  // Write a 2-bit pixel value. Drops the write if the row is out of band or the
  // column is out of range.
  inline void writePixel(int screenX, uint8_t value) const {
    if (!rowPtr) return;
    const int localX = screenX - originX;
    if (wide) {
      // Two pixels per byte, the left one in the high nibble.
      const int wideIdx = localX >> 1;
      if (static_cast<unsigned>(wideIdx) >= static_cast<unsigned>(bytesPerRow)) return;
      const int wideShift = (localX & 1) ? 0 : 4;
      rowPtr[wideIdx] = (rowPtr[wideIdx] & ~(0x0F << wideShift)) | ((value & 0x0F) << wideShift);
      return;
    }
    const int byteIdx = localX >> 2;  // localX / 4
    if (static_cast<unsigned>(byteIdx) >= static_cast<unsigned>(bytesPerRow)) return;
    const int bitShift = 6 - (localX & 3) * 2;  // MSB first: pixel 0 at bits 6-7
    rowPtr[byteIdx] = (rowPtr[byteIdx] & ~(0x03 << bitShift)) | ((value & 0x03) << bitShift);
  }
};
