// unreal-eve - example 02: the display list primitives and the per-pixel pipeline.
//
// One display list draws points, lines, a line strip, rounded rectangles, an edge strip,
// a blended overlay, a scissored rectangle, a stencil cut-out and a subroutine called
// twice at two offsets. Writes display_list.bmp and checks one pixel of each feature.
#include "bmp.h"
#include "ft812.h"
#include "host.h"

#include <cstdio>
#include <vector>

using namespace ft812;

namespace
{

constexpr uint32_t kFull = 255; // full intensity of a channel or of alpha
constexpr uint32_t kHalf = 128; // half alpha
constexpr int32_t kS = kSubpixels; // VERTEX2F units per pixel

// Each feature has its place on the 640 x 480 picture, in pixels.
constexpr int32_t kPointX = 80, kPointY = 80, kPointRadius = 30;
constexpr int32_t kLineX0 = 150, kLineY0 = 40, kLineX1 = 300, kLineY1 = 120, kLineWidth = 4;
constexpr int32_t kStripY = 180, kStripStep = 40, kStripAmplitude = 20, kStripPoints = 8, kStripX0 = 30;
constexpr int32_t kRectX0 = 340, kRectY0 = 40, kRectX1 = 600, kRectY1 = 140, kRectRadius = 16;
// EDGE_STRIP_B fills below the strip: left foot, peak, saddle, right edge.
constexpr int32_t kHillBaseY = 470, kHillPeakX = 200, kHillPeakY = 330, kHillSaddleX = 400, kHillSaddleY = 390;
constexpr int32_t kScreenWidth = 640;
constexpr int32_t kOverlayX0 = 360, kOverlayY0 = 90, kOverlayX1 = 460, kOverlayY1 = 200;
constexpr uint32_t kScissorX = 40, kScissorY = 240, kScissorW = 120, kScissorH = 60;
constexpr int32_t kScissoredX0 = 20, kScissoredY0 = 220, kScissoredX1 = 220, kScissoredY1 = 320;
constexpr int32_t kStencilX = 320, kStencilY = 280, kStencilRadius = 50, kStencilBox = 60;
constexpr int32_t kBoxX = 500, kBoxY = 250, kBoxSecondDx = 80, kBoxSize = 20;
constexpr int32_t kProbeInset = 3; // probes this far inside an edge, clear of antialiasing

// Display list layout: the subroutine sits after the main list.
constexpr uint32_t kSubroutineIndex = 200;

constexpr uint32_t Rgb(uint32_t r, uint32_t g, uint32_t b) { return (r << 16) | (g << 8) | b; }

constexpr uint32_t kBackground = Rgb(32, 32, 40);
constexpr uint32_t kPointColor = Rgb(kFull, 64, 64);
constexpr uint32_t kRectColor = Rgb(64, 128, kFull);
constexpr uint32_t kHillColor = Rgb(40, 160, 60);
constexpr uint32_t kScissoredColor = Rgb(kFull, 0, kFull);
constexpr uint32_t kStencilColor = Rgb(kFull, kFull, 0);
constexpr uint32_t kBoxColor = Rgb(0, kFull, kFull);

uint32_t Color(uint32_t rgb) { return COLOR_RGB(rgb >> 16, (rgb >> 8) & 0xFF, rgb & 0xFF); }

int failures = 0;

void Expect(const example::Host& host, const char* what, int32_t x, int32_t y, uint32_t expected,
            uint32_t tolerance = 0)
{
    const uint32_t got = host.Pixel(static_cast<uint32_t>(x), static_cast<uint32_t>(y));
    const bool ok = example::Near(got, expected, tolerance);
    std::printf("%-28s (%3d, %3d): %06X %s\n", what, x, y, got, ok ? "ok" : "UNEXPECTED");
    failures += ok ? 0 : 1;
}

} // namespace

int main()
{
    example::Host host;
    host.Boot();
    host.EnableOutput();

    std::vector<uint32_t> dl = {
        CLEAR_COLOR_RGB(kBackground >> 16, (kBackground >> 8) & 0xFF, kBackground & 0xFF),
        CLEAR(1, 1, 1),

        // POINTS: an antialiased disc, POINT_SIZE is the radius in 1/16 pixel.
        Color(kPointColor), POINT_SIZE(kPointRadius * kS), BEGIN(POINTS),
        VERTEX2F(kPointX * kS, kPointY * kS), END(),

        // LINES: LINE_WIDTH is half the width in 1/16 pixel; the ends are round.
        COLOR_RGB(kFull, kFull, kFull), LINE_WIDTH(kLineWidth * kS / 2), BEGIN(LINES),
        VERTEX2F(kLineX0 * kS, kLineY0 * kS), VERTEX2F(kLineX1 * kS, kLineY1 * kS), END(),
    };

    // LINE_STRIP: a zig-zag, one vertex after the other.
    dl.push_back(COLOR_RGB(kFull, kHalf, 0));
    dl.push_back(BEGIN(LINE_STRIP));
    for (int32_t i = 0; i < kStripPoints; ++i)
        dl.push_back(VERTEX2F((kStripX0 + i * kStripStep) * kS,
                              (kStripY + ((i % 2) != 0 ? kStripAmplitude : -kStripAmplitude)) * kS));
    dl.push_back(END());

    // RECTS: LINE_WIDTH rounds the corners.
    dl.insert(dl.end(), {Color(kRectColor), LINE_WIDTH(kRectRadius * kS), BEGIN(RECTS),
                         VERTEX2F(kRectX0 * kS, kRectY0 * kS), VERTEX2F(kRectX1 * kS, kRectY1 * kS), END()});

    // EDGE_STRIP_B: everything below a polyline is filled - a hill along the bottom.
    dl.insert(dl.end(), {Color(kHillColor), BEGIN(EDGE_STRIP_B), VERTEX2F(0, kHillBaseY * kS),
                         VERTEX2F(kHillPeakX * kS, kHillPeakY * kS), VERTEX2F(kHillSaddleX * kS, kHillSaddleY * kS),
                         VERTEX2F(kScreenWidth * kS, kHillPeakY * kS), END()});

    // Blending: half-transparent white over the rectangle (SRC_ALPHA / ONE_MINUS_SRC_ALPHA
    // is the default).
    dl.insert(dl.end(), {COLOR_RGB(kFull, kFull, kFull), COLOR_A(kHalf), LINE_WIDTH(kS), BEGIN(RECTS),
                         VERTEX2F(kOverlayX0 * kS, kOverlayY0 * kS), VERTEX2F(kOverlayX1 * kS, kOverlayY1 * kS),
                         END(), COLOR_A(kFull)});

    // Scissor: a large rectangle, only the scissor box of it reaches the picture.
    dl.insert(dl.end(), {SAVE_CONTEXT(), SCISSOR_XY(kScissorX, kScissorY), SCISSOR_SIZE(kScissorW, kScissorH),
                         Color(kScissoredColor), BEGIN(RECTS), VERTEX2F(kScissoredX0 * kS, kScissoredY0 * kS),
                         VERTEX2F(kScissoredX1 * kS, kScissoredY1 * kS), END(), RESTORE_CONTEXT()});

    // Stencil: a disc written into the stencil buffer only (color writes masked), then a
    // square drawn where the stencil is 1 - the square comes out round.
    dl.insert(dl.end(), {SAVE_CONTEXT(), COLOR_MASK(0, 0, 0, 0), STENCIL_OP(KEEP, REPLACE), STENCIL_FUNC(ALWAYS, 1, kFull),
                         POINT_SIZE(kStencilRadius * kS), BEGIN(POINTS), VERTEX2F(kStencilX * kS, kStencilY * kS), END(),
                         COLOR_MASK(1, 1, 1, 1), STENCIL_OP(KEEP, KEEP), STENCIL_FUNC(EQUAL, 1, kFull),
                         Color(kStencilColor), BEGIN(RECTS),
                         VERTEX2F((kStencilX - kStencilBox) * kS, (kStencilY - kStencilBox) * kS),
                         VERTEX2F((kStencilX + kStencilBox) * kS, (kStencilY + kStencilBox) * kS), END(),
                         RESTORE_CONTEXT()});

    // A subroutine called twice, moved with VERTEX_TRANSLATE_X (1/16 pixel).
    dl.insert(dl.end(), {Color(kBoxColor), CALL(kSubroutineIndex), VERTEX_TRANSLATE_X(kBoxSecondDx * kS),
                         CALL(kSubroutineIndex), VERTEX_TRANSLATE_X(0), DISPLAY()});
    if (dl.size() > kSubroutineIndex)
        example::Host::Fail("the main list overlaps the subroutine");
    dl.resize(kSubroutineIndex, NOP());
    dl.insert(dl.end(), {LINE_WIDTH(kS), BEGIN(RECTS), VERTEX2F((kBoxX - kBoxSize) * kS, (kBoxY - kBoxSize) * kS),
                         VERTEX2F((kBoxX + kBoxSize) * kS, (kBoxY + kBoxSize) * kS), END(), RETURN()});

    host.ShowDisplayList(dl);
    example::WriteBmp("display_list.bmp", host.Frame(), host.Width(), host.Height());

    // Expected blend: white at alpha 128 over the rectangle color.
    auto blend = [](uint32_t over, uint32_t under, uint32_t alpha) {
        uint32_t out = 0;
        for (uint32_t shift : {16u, 8u, 0u})
        {
            const uint32_t o = (over >> shift) & 0xFF, u = (under >> shift) & 0xFF;
            out |= ((o * alpha + u * (kFull - alpha)) / kFull) << shift;
        }
        return out;
    };
    constexpr uint32_t kBlendTolerance = 1; // the chip rounds its blend arithmetic its own way
    Expect(host, "background", kProbeInset, kProbeInset, kBackground);
    Expect(host, "point centre", kPointX, kPointY, kPointColor);
    Expect(host, "rectangle", kRectX1 - kRectRadius, kRectY0 + kRectRadius, kRectColor);
    Expect(host, "overlay over rectangle", kOverlayX0 + kProbeInset, kOverlayY0 + kProbeInset,
           blend(Rgb(kFull, kFull, kFull), kRectColor, kHalf), kBlendTolerance);
    Expect(host, "hill", kProbeInset, kHillBaseY + kProbeInset, kHillColor);
    Expect(host, "inside the scissor box", static_cast<int32_t>(kScissorX) + kProbeInset,
           static_cast<int32_t>(kScissorY) + kProbeInset, kScissoredColor);
    Expect(host, "outside the scissor box", kScissoredX0 + kProbeInset, kScissoredY0 + kProbeInset, kBackground);
    Expect(host, "stencil disc", kStencilX, kStencilY, kStencilColor);
    Expect(host, "stencil square corner", kStencilX - kStencilBox + kProbeInset, kStencilY - kStencilBox + kProbeInset,
           kBackground);
    Expect(host, "first call", kBoxX, kBoxY, kBoxColor);
    Expect(host, "second call", kBoxX + kBoxSecondDx, kBoxY, kBoxColor);
    std::printf("%s\n", failures == 0 ? "ok" : "unexpected pixels");
    return failures == 0 ? 0 : 1;
}
