#ifndef CG_ALGORITHMS_HPP
#define CG_ALGORITHMS_HPP

#include "math_types.hpp"
#include <vector>

namespace cg {

struct Pixel {
    int x;
    int y;
};

struct ClipRect {
    float xmin;
    float ymin;
    float xmax;
    float ymax;
};

// Result of Cohen-Sutherland 2D line clipping.
// Also stores any clipped-away sub-segments so the UI can visualize
// accepted (inside) vs. rejected (outside) portions live.
struct ClipResult {
    bool accepted = false;
    Vec2 a;
    Vec2 b;
    bool hasRejectedStart = false;
    Vec2 rejStartA, rejStartB;
    bool hasRejectedEnd = false;
    Vec2 rejEndA, rejEndB;
};

// Cohen-Sutherland 4-bit region outcodes
constexpr int OUTCODE_INSIDE = 0; // 0000
constexpr int OUTCODE_LEFT   = 1; // 0001
constexpr int OUTCODE_RIGHT  = 2; // 0010
constexpr int OUTCODE_BOTTOM = 4; // 0100
constexpr int OUTCODE_TOP    = 8; // 1000

// 1. Scan Conversion: DDA Line Algorithm
std::vector<Pixel> rasterizeLineDDA(int x0, int y0, int x1, int y1);

// 2. Scan Conversion: Bresenham's Line Algorithm (all 8 octants)
std::vector<Pixel> rasterizeLineBresenham(int x0, int y0, int x1, int y1);

// 3. Scan Conversion: Midpoint Circle Algorithm (8-way symmetry)
std::vector<Pixel> rasterizeCircleMidpoint(int cx, int cy, int radius);

// 4. Polygon Filling: Scan-Line Polygon Fill Algorithm (Active Edge intersections)
struct ScanSpan {
    int y;
    int xStart;
    int xEnd;
};
std::vector<ScanSpan> scanlineFillPolygon(const std::vector<Vec2>& vertices);

// 5. 2D Line Clipping: Cohen-Sutherland Algorithm
int computeOutCode(float x, float y, const ClipRect& r);
ClipResult cohenSutherlandClip(Vec2 p0, Vec2 p1, const ClipRect& rect);

// 6. Window-to-Viewport Transformation
Vec2 windowToViewport(Vec2 worldPt, const ClipRect& window, const ClipRect& viewport);

// 7. Parametric Curves: Cubic Bezier Curve & First Derivative (Tangent)
Vec3 evalBezierCubic(const Vec3& p0, const Vec3& p1, const Vec3& p2, const Vec3& p3, float t);
Vec3 evalBezierCubicTangent(const Vec3& p0, const Vec3& p1, const Vec3& p2, const Vec3& p3, float t);

#ifndef CG_ALGORITHMS_NO_GL
// OpenGL GL_POINTS drawing wrappers for the from-scratch rasterizers
void drawLineDDA(int x0, int y0, int x1, int y1, float pointSize = 1.5f);
void drawLineBresenham(int x0, int y0, int x1, int y1, float pointSize = 1.5f);
void drawCircleMidpoint(int cx, int cy, int radius, float pointSize = 1.5f);
void drawFilledPolygonScanline(const std::vector<Vec2>& vertices);
#endif

} // namespace cg

#endif // CG_ALGORITHMS_HPP
