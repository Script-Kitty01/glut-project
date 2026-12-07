#include "cg_algorithms.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>

#ifndef CG_ALGORITHMS_NO_GL
#include <GL/gl.h>
#endif

namespace cg {

// ============================================================================
// 1. DDA (Digital Differential Analyzer) Line Rasterization
// ============================================================================
std::vector<Pixel> rasterizeLineDDA(int x0, int y0, int x1, int y1) {
    std::vector<Pixel> pixels;
    int dx = x1 - x0;
    int dy = y1 - y0;
    int steps = std::max(std::abs(dx), std::abs(dy));

    if (steps == 0) {
        pixels.push_back({x0, y0});
        return pixels;
    }

    float xInc = static_cast<float>(dx) / static_cast<float>(steps);
    float yInc = static_cast<float>(dy) / static_cast<float>(steps);

    float x = static_cast<float>(x0);
    float y = static_cast<float>(y0);
    pixels.reserve(static_cast<size_t>(steps) + 1);

    for (int i = 0; i <= steps; ++i) {
        pixels.push_back({static_cast<int>(std::lround(x)),
                          static_cast<int>(std::lround(y))});
        x += xInc;
        y += yInc;
    }
    return pixels;
}

// ============================================================================
// 2. Bresenham's Generalized Integer Line Algorithm (All 8 Octants)
// ============================================================================
std::vector<Pixel> rasterizeLineBresenham(int x0, int y0, int x1, int y1) {
    std::vector<Pixel> pixels;
    int dx = std::abs(x1 - x0);
    int dy = std::abs(y1 - y0);
    int sx = (x0 < x1) ? 1 : -1;
    int sy = (y0 < y1) ? 1 : -1;

    pixels.reserve(static_cast<size_t>(std::max(dx, dy)) + 1);

    if (dx >= dy) {
        int p = 2 * dy - dx; // initial decision parameter
        int x = x0;
        int y = y0;
        for (int i = 0; i <= dx; ++i) {
            pixels.push_back({x, y});
            if (p >= 0) {
                y += sy;
                p -= 2 * dx;
            }
            p += 2 * dy;
            x += sx;
        }
    } else {
        int p = 2 * dx - dy;
        int x = x0;
        int y = y0;
        for (int i = 0; i <= dy; ++i) {
            pixels.push_back({x, y});
            if (p >= 0) {
                x += sx;
                p -= 2 * dy;
            }
            p += 2 * dx;
            y += sy;
        }
    }
    return pixels;
}

// ============================================================================
// 3. Midpoint Circle Scan-Conversion Algorithm (8-Way Symmetry)
// ============================================================================
std::vector<Pixel> rasterizeCircleMidpoint(int cx, int cy, int radius) {
    std::vector<Pixel> pixels;
    if (radius < 0) return pixels;
    if (radius == 0) {
        pixels.push_back({cx, cy});
        return pixels;
    }

    int x = 0;
    int y = radius;
    int d = 1 - radius; // initial decision parameter: p0 = 5/4 - r -> 1 - r

    auto plot8 = [&](int px, int py) {
        pixels.push_back({cx + px, cy + py});
        pixels.push_back({cx - px, cy + py});
        pixels.push_back({cx + px, cy - py});
        pixels.push_back({cx - px, cy - py});
        pixels.push_back({cx + py, cy + px});
        pixels.push_back({cx - py, cy + px});
        pixels.push_back({cx + py, cy - px});
        pixels.push_back({cx - py, cy - px});
    };

    while (x <= y) {
        plot8(x, y);
        if (d < 0) {
            d += 2 * x + 3;
        } else {
            d += 2 * (x - y) + 5;
            --y;
        }
        ++x;
    }
    return pixels;
}

// ============================================================================
// 4. Scan-Line Polygon Fill Algorithm (Even-Odd Edge Intersection Rule)
// ============================================================================
std::vector<ScanSpan> scanlineFillPolygon(const std::vector<Vec2>& vertices) {
    std::vector<ScanSpan> spans;
    const size_t n = vertices.size();
    if (n < 3) return spans;

    float minYf = vertices[0].y;
    float maxYf = vertices[0].y;
    for (const auto& v : vertices) {
        minYf = std::min(minYf, v.y);
        maxYf = std::max(maxYf, v.y);
    }

    int yMin = static_cast<int>(std::ceil(minYf));
    int yMax = static_cast<int>(std::floor(maxYf));
    std::vector<float> intersections;

    for (int y = yMin; y <= yMax; ++y) {
        intersections.clear();
        float scanY = static_cast<float>(y) + 0.001f; // slight offset avoids vertex double-counting

        for (size_t i = 0; i < n; ++i) {
            const Vec2& p1 = vertices[i];
            const Vec2& p2 = vertices[(i + 1) % n];

            // Skip horizontal edges
            if (std::fabs(p2.y - p1.y) < 1e-6f) continue;

            // Half-open interval [ymin, ymax) handles shared vertices cleanly
            bool crosses = ((p1.y <= scanY && p2.y > scanY) ||
                            (p2.y <= scanY && p1.y > scanY));
            if (crosses) {
                float t = (scanY - p1.y) / (p2.y - p1.y);
                float xInt = p1.x + t * (p2.x - p1.x);
                intersections.push_back(xInt);
            }
        }

        std::sort(intersections.begin(), intersections.end());
        for (size_t i = 0; i + 1 < intersections.size(); i += 2) {
            int xStart = static_cast<int>(std::ceil(intersections[i]));
            int xEnd   = static_cast<int>(std::floor(intersections[i + 1]));
            if (xStart <= xEnd) {
                spans.push_back({y, xStart, xEnd});
            }
        }
    }
    return spans;
}

// ============================================================================
// 5. Cohen-Sutherland 2D Line Clipping Algorithm
// ============================================================================
int computeOutCode(float x, float y, const ClipRect& r) {
    int code = OUTCODE_INSIDE;
    if (x < r.xmin)      code |= OUTCODE_LEFT;
    else if (x > r.xmax) code |= OUTCODE_RIGHT;

    if (y < r.ymin)      code |= OUTCODE_BOTTOM;
    else if (y > r.ymax) code |= OUTCODE_TOP;
    return code;
}

ClipResult cohenSutherlandClip(Vec2 p0, Vec2 p1, const ClipRect& rect) {
    ClipResult res;
    Vec2 orig0 = p0;
    Vec2 orig1 = p1;

    float x0 = p0.x, y0 = p0.y;
    float x1 = p1.x, y1 = p1.y;

    int code0 = computeOutCode(x0, y0, rect);
    int code1 = computeOutCode(x1, y1, rect);

    while (true) {
        if ((code0 | code1) == 0) {
            // Trivial accept: both endpoints inside
            res.accepted = true;
            res.a = {x0, y0};
            res.b = {x1, y1};
            break;
        } else if (code0 & code1) {
            // Trivial reject: both endpoints share an outside region
            res.accepted = false;
            res.hasRejectedStart = true;
            res.rejStartA = orig0;
            res.rejStartB = orig1;
            return res;
        } else {
            // Line needs clipping against at least one clip boundary
            int outCode = code0 ? code0 : code1;
            float x = 0.0f, y = 0.0f;

            if (outCode & OUTCODE_TOP) {
                x = x0 + (x1 - x0) * (rect.ymax - y0) / (y1 - y0);
                y = rect.ymax;
            } else if (outCode & OUTCODE_BOTTOM) {
                x = x0 + (x1 - x0) * (rect.ymin - y0) / (y1 - y0);
                y = rect.ymin;
            } else if (outCode & OUTCODE_RIGHT) {
                y = y0 + (y1 - y0) * (rect.xmax - x0) / (x1 - x0);
                x = rect.xmax;
            } else if (outCode & OUTCODE_LEFT) {
                y = y0 + (y1 - y0) * (rect.xmin - x0) / (x1 - x0);
                x = rect.xmin;
            }

            if (outCode == code0) {
                x0 = x;
                y0 = y;
                code0 = computeOutCode(x0, y0, rect);
            } else {
                x1 = x;
                y1 = y;
                code1 = computeOutCode(x1, y1, rect);
            }
        }
    }

    // Record clipped-away outer segments for visual demonstration
    auto distSq = [](Vec2 u, Vec2 v) {
        float dx = u.x - v.x;
        float dy = u.y - v.y;
        return dx * dx + dy * dy;
    };
    if (distSq(orig0, res.a) > 0.25f) {
        res.hasRejectedStart = true;
        res.rejStartA = orig0;
        res.rejStartB = res.a;
    }
    if (distSq(orig1, res.b) > 0.25f) {
        res.hasRejectedEnd = true;
        res.rejEndA = res.b;
        res.rejEndB = orig1;
    }
    return res;
}

// ============================================================================
// 6. Window-to-Viewport Transformation
// ============================================================================
Vec2 windowToViewport(Vec2 worldPt, const ClipRect& window, const ClipRect& viewport) {
    float sx = (viewport.xmax - viewport.xmin) / (window.xmax - window.xmin);
    float sy = (viewport.ymax - viewport.ymin) / (window.ymax - window.ymin);
    return {
        viewport.xmin + (worldPt.x - window.xmin) * sx,
        viewport.ymin + (worldPt.y - window.ymin) * sy
    };
}

// ============================================================================
// 7. Parametric Cubic Bezier Curve (Bernstein Polynomial Basis)
//    B(t) = (1-t)^3 P0 + 3t(1-t)^2 P1 + 3t^2(1-t) P2 + t^3 P3
// ============================================================================
Vec3 evalBezierCubic(const Vec3& p0, const Vec3& p1, const Vec3& p2, const Vec3& p3, float t) {
    float u = 1.0f - t;
    float b0 = u * u * u;
    float b1 = 3.0f * t * u * u;
    float b2 = 3.0f * t * t * u;
    float b3 = t * t * t;
    return p0 * b0 + p1 * b1 + p2 * b2 + p3 * b3;
}

Vec3 evalBezierCubicTangent(const Vec3& p0, const Vec3& p1, const Vec3& p2, const Vec3& p3, float t) {
    float u = 1.0f - t;
    return (p1 - p0) * (3.0f * u * u)
         + (p2 - p1) * (6.0f * u * t)
         + (p3 - p2) * (3.0f * t * t);
}

#ifndef CG_ALGORITHMS_NO_GL
void drawLineDDA(int x0, int y0, int x1, int y1, float pointSize) {
    auto pixels = rasterizeLineDDA(x0, y0, x1, y1);
    glPointSize(pointSize);
    glBegin(GL_POINTS);
    for (const auto& px : pixels) {
        glVertex2i(px.x, px.y);
    }
    glEnd();
}

void drawLineBresenham(int x0, int y0, int x1, int y1, float pointSize) {
    auto pixels = rasterizeLineBresenham(x0, y0, x1, y1);
    glPointSize(pointSize);
    glBegin(GL_POINTS);
    for (const auto& px : pixels) {
        glVertex2i(px.x, px.y);
    }
    glEnd();
}

void drawCircleMidpoint(int cx, int cy, int radius, float pointSize) {
    auto pixels = rasterizeCircleMidpoint(cx, cy, radius);
    glPointSize(pointSize);
    glBegin(GL_POINTS);
    for (const auto& px : pixels) {
        glVertex2i(px.x, px.y);
    }
    glEnd();
}

void drawFilledPolygonScanline(const std::vector<Vec2>& vertices) {
    auto spans = scanlineFillPolygon(vertices);
    glPointSize(1.5f);
    glBegin(GL_POINTS);
    for (const auto& span : spans) {
        for (int x = span.xStart; x <= span.xEnd; ++x) {
            glVertex2i(x, span.y);
        }
    }
    glEnd();
}
#endif

} // namespace cg
