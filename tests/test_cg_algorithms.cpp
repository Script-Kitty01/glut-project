#include "cg_algorithms.hpp"

#include <cassert>
#include <cmath>
#include <iostream>
#include <set>
#include <utility>

static bool nearf(float a, float b, float eps = 1e-3f) {
    return std::fabs(a - b) <= eps;
}

static void testLineAlgorithms() {
    // Test all 8 octants + horizontal/vertical/single-point
    const int cases[][4] = {
        {0, 0, 10, 4},   // octant 1 (0 < m < 1)
        {0, 0, 4, 10},   // octant 2 (m > 1)
        {0, 0, -4, 10},  // octant 3
        {0, 0, -10, 4},  // octant 4
        {0, 0, -10, -4}, // octant 5
        {0, 0, -4, -10}, // octant 6
        {0, 0, 4, -10},  // octant 7
        {0, 0, 10, -4},  // octant 8
        {2, 5, 12, 5},   // horizontal
        {5, 2, 5, 12},   // vertical
        {7, 7, 7, 7}     // degenerate single pixel
    };

    for (const auto& c : cases) {
        auto dda = cg::rasterizeLineDDA(c[0], c[1], c[2], c[3]);
        auto bres = cg::rasterizeLineBresenham(c[0], c[1], c[2], c[3]);

        int expectedLen = std::max(std::abs(c[2] - c[0]), std::abs(c[3] - c[1])) + 1;
        assert(static_cast<int>(dda.size()) == expectedLen);
        assert(static_cast<int>(bres.size()) == expectedLen);

        // Both must start and end at exact endpoints
        assert(dda.front().x == c[0] && dda.front().y == c[1]);
        assert(dda.back().x == c[2] && dda.back().y == c[3]);
        assert(bres.front().x == c[0] && bres.front().y == c[1]);
        assert(bres.back().x == c[2] && bres.back().y == c[3]);
    }
    std::cout << "[PASS] DDA & Bresenham Line Algorithms (all 8 octants)\n";
}

static void testMidpointCircle() {
    auto pts = cg::rasterizeCircleMidpoint(50, 60, 20);
    assert(!pts.empty());

    std::set<std::pair<int, int>> uniquePts;
    for (const auto& p : pts) {
        uniquePts.insert({p.x, p.y});
        float dx = static_cast<float>(p.x - 50);
        float dy = static_cast<float>(p.y - 60);
        float dist = std::sqrt(dx * dx + dy * dy);
        // Every rasterized pixel must lie within ~0.75 px of the ideal radius
        assert(std::fabs(dist - 20.0f) < 0.75f);
    }

    // Verify 4 cardinal poles are present (8-way symmetry)
    assert(uniquePts.count({70, 60}) == 1);
    assert(uniquePts.count({30, 60}) == 1);
    assert(uniquePts.count({50, 80}) == 1);
    assert(uniquePts.count({50, 40}) == 1);
    std::cout << "[PASS] Midpoint Circle Algorithm (8-way symmetry & accuracy)\n";
}

static void testCohenSutherlandClipping() {
    cg::ClipRect r{10.0f, 10.0f, 90.0f, 90.0f};

    // 1. Trivial accept (fully inside)
    auto r1 = cg::cohenSutherlandClip({20, 20}, {80, 70}, r);
    assert(r1.accepted);
    assert(nearf(r1.a.x, 20) && nearf(r1.a.y, 20));
    assert(nearf(r1.b.x, 80) && nearf(r1.b.y, 70));
    assert(!r1.hasRejectedStart && !r1.hasRejectedEnd);

    // 2. Trivial reject (completely left of window)
    auto r2 = cg::cohenSutherlandClip({-10, 20}, {5, 80}, r);
    assert(!r2.accepted);
    assert(r2.hasRejectedStart);

    // 3. Partial clip across both left and right edges (y = 50)
    auto r3 = cg::cohenSutherlandClip({0, 50}, {100, 50}, r);
    assert(r3.accepted);
    assert(nearf(r3.a.x, 10) && nearf(r3.a.y, 50));
    assert(nearf(r3.b.x, 90) && nearf(r3.b.y, 50));
    assert(r3.hasRejectedStart && r3.hasRejectedEnd);

    // 4. Diagonal clip from bottom-left outside to top-right outside
    auto r4 = cg::cohenSutherlandClip({0, 0}, {100, 100}, r);
    assert(r4.accepted);
    assert(nearf(r4.a.x, 10) && nearf(r4.a.y, 10));
    assert(nearf(r4.b.x, 90) && nearf(r4.b.y, 90));
    std::cout << "[PASS] Cohen-Sutherland 2D Line Clipping\n";
}

static void testScanlineFill() {
    // 10x10 square from (10,10) to (20,20)
    std::vector<Vec2> sq = {{10, 10}, {20, 10}, {20, 20}, {10, 20}};
    auto spans = cg::scanlineFillPolygon(sq);
    assert(spans.size() == 10);
    for (const auto& s : spans) {
        assert(s.xStart == 10 && s.xEnd == 20);
    }
    std::cout << "[PASS] Scan-Line Polygon Fill Algorithm\n";
}

static void testWindowToViewport() {
    cg::ClipRect world{-30.0f, -30.0f, 30.0f, 30.0f};
    cg::ClipRect vp{20.0f, 20.0f, 220.0f, 220.0f};

    Vec2 center = cg::windowToViewport({0.0f, 0.0f}, world, vp);
    assert(nearf(center.x, 120.0f) && nearf(center.y, 120.0f));

    Vec2 minCorner = cg::windowToViewport({-30.0f, -30.0f}, world, vp);
    assert(nearf(minCorner.x, 20.0f) && nearf(minCorner.y, 20.0f));

    Vec2 maxCorner = cg::windowToViewport({30.0f, 30.0f}, world, vp);
    assert(nearf(maxCorner.x, 220.0f) && nearf(maxCorner.y, 220.0f));
    std::cout << "[PASS] Window-to-Viewport Transformation\n";
}

static void testBezierCubic() {
    Vec3 p0{0, 0, 0}, p1{0, 10, 0}, p2{10, 10, 0}, p3{10, 0, 0};

    Vec3 start = cg::evalBezierCubic(p0, p1, p2, p3, 0.0f);
    Vec3 end   = cg::evalBezierCubic(p0, p1, p2, p3, 1.0f);
    Vec3 mid   = cg::evalBezierCubic(p0, p1, p2, p3, 0.5f);

    assert(nearf(start.x, 0) && nearf(start.y, 0));
    assert(nearf(end.x, 10) && nearf(end.y, 0));
    // At t=0.5: 0.125*P0 + 0.375*P1 + 0.375*P2 + 0.125*P3 = (5, 7.5, 0)
    assert(nearf(mid.x, 5.0f) && nearf(mid.y, 7.5f));

    // Tangent at t=0 is 3*(P1 - P0) = (0, 30, 0)
    Vec3 t0 = cg::evalBezierCubicTangent(p0, p1, p2, p3, 0.0f);
    assert(nearf(t0.x, 0.0f) && nearf(t0.y, 30.0f));
    std::cout << "[PASS] Cubic Bezier Curve & Tangent\n";
}

int main() {
    testLineAlgorithms();
    testMidpointCircle();
    testCohenSutherlandClipping();
    testScanlineFill();
    testWindowToViewport();
    testBezierCubic();
    std::cout << "All VTU CG algorithm tests passed!\n";
    return 0;
}
