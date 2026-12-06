#pragma once
#include <Memory.h>

#include <cstddef>
#include <cstdint>

namespace ReaderUtils {

// The next page of the open book, drawn while the reader is on the current
// one, so a forward turn has no drawing to wait for: the black-and-white frame
// and the two anti-aliasing planes, each a whole panel buffer in PSRAM.
//
// It holds the page's text, ruled lines and publisher page marks. What depends
// on the moment of the turn (the status bar, clipping marks, toasts) is drawn
// over it when it is used.
//
// Once the three buffers are drawn they go to the panel driver, which works
// out its own frame from them ahead of the turn as well (frameAhead).
struct PreparedPage {
  HeapByteBuffer bw;
  HeapByteBuffer lsb;
  HeapByteBuffer msb;
  size_t bytes = 0;
  // The buffers hold the page named below, drawn with the font and margins below.
  bool ready = false;
  int spine = -1;
  int page = -1;
  // The chapter's layout when the page was drawn (Section::layoutSignature()).
  uint32_t layoutSignature = 0;
  int fontId = 0;
  int marginTop = 0;
  int marginRight = 0;
  int marginBottom = 0;
  int marginLeft = 0;
  // A page that was looked at and cannot be prepared (it has pictures or no
  // text), so the idle step does not load it again on every tick.
  int skipSpine = -1;
  int skipPage = -1;
  // The panel driver holds a frame worked out from these buffers as they are
  // (GfxRenderer::prepareNextFrame), so showing the page has only the status
  // bar's pixels left to work out. False again as soon as the buffers may
  // change.
  bool frameAhead = false;
  // The driver was asked for that and said no, for a reason that will not go
  // away while this page waits: it is not asked on every idle tick.
  bool frameAheadRefused = false;

  // Three buffers of `planeBytes`, kept from then on. False without room for them.
  bool allocate(const size_t planeBytes) {
    if (bytes == planeBytes && bw && lsb && msb) return true;
    release();
    if (!psramHeapAvailable()) return false;
    constexpr size_t PSRAM_RESERVE = 512 * 1024;
    const auto psram = byteHeapSnapshot(MemoryPool::Psram);
    if (psram.free < 3 * planeBytes + PSRAM_RESERVE || psram.largest < planeBytes) return false;
    bw = makePsramByteBufferNoThrow(planeBytes);
    if (bw) lsb = makePsramByteBufferNoThrow(planeBytes);
    if (lsb) msb = makePsramByteBufferNoThrow(planeBytes);
    if (!bw || !lsb || !msb) {
      release();
      return false;
    }
    bytes = planeBytes;
    return true;
  }

  void discard() {
    ready = false;
    frameAhead = false;
    frameAheadRefused = false;
  }

  void release() {
    bw.reset();
    lsb.reset();
    msb.reset();
    bytes = 0;
    discard();
  }

  bool holds(const int wantedSpine, const int wantedPage) const {
    return ready && spine == wantedSpine && page == wantedPage;
  }
};

}  // namespace ReaderUtils
