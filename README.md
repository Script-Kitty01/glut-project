# AstroGuard 3D — VTU 5th-Sem Computer Graphics GLUT Project

An interactive 3D space-arena defense game built in **C++17 with OpenGL, GLU, and FreeGLUT**, designed to showcase and interactively demonstrate core **VTU 5th-Semester Fundamentals of Computer Graphics** syllabus concepts.

## Build & Run (Linux)

### Prerequisites
- `g++` (C++17), `make`
- OpenGL, GLU, and FreeGLUT development libraries (`-lGL -lGLU -lglut -lm`)

### Commands
```bash
# Build the game
make

# Run the game
./astroguard

# Run automated unit tests for the from-scratch CG algorithms
make test

# Clean build artifacts
make clean
```

---

## Controls

| Input | Action |
|---|---|
| `W A S D` or Arrow Keys | Pilot the starfighter across the arena |
| Mouse Move + Left-Click (or `Space`) | Aim dorsal turret and fire twin plasma bolts |
| `E` | Launch **Cubic Bézier Homing Missile** (splash damage) |
| `Q` | Turbo Boost + **3D Shear Matrix** shield distortion |
| **Right-Click** | Open hierarchical **VTU CG Showcase GLUT Menu** |
| Middle-Click Drag (or `[` / `]`, `-` / `=`) | Orbit & zoom camera in Orbit Perspective mode |
| `P` / `R` / `H` / `ESC` | Pause / Restart / Toggle Help Overlay / Quit |

### Live VTU CG Demo Hotkeys
| Key | Computer Graphics Feature Toggled |
|---|---|
| `V` | Cycle Camera & Projection (`gluPerspective` Chase -> Orbit -> `glOrtho` Top-Down) |
| `L` | Switch Radar Line Rasterizer: **Bresenham's Algorithm** vs. **DDA** (`GL_POINTS`) |
| `C` | Toggle **Cohen-Sutherland Clipping** debug (Green = Clipped Inside, Red = Rejected Outside) |
| `K` | Toggle **Scan-Line Polygon Fill** on the 2D tactical radar |
| `B` | Toggle **Cubic Bézier Curves**, Control Points (`P0..P3`), and Control Polygons |
| `G` | Toggle Shading Model: **Gouraud (`GL_SMOOTH`)** vs. **Flat (`GL_FLAT`)** |
| `Z` | Toggle Hidden Surface Removal: **Z-Buffer Depth Test (`GL_DEPTH_TEST`)** |
| `F` | Toggle **Back-Face Culling (`GL_CULL_FACE`)** |
| `M` | Toggle **Solid (`GL_FILL`)** vs. **Wireframe (`GL_LINE`)** rasterization |
| `T` | Toggle **3D Reflection** (under-core mirror) & **3D Shear Matrix** (shield dome) |
| `7` / `8` / `9` | Individually toggle **Phong Ambient / Diffuse / Specular** lighting components |

---

## VTU 5th-Sem Syllabus-to-Code Mapping (Viva Reference)

| Syllabus Topic | Implementation Location |
|---|---|
| **DDA Line Algorithm** | `cg::rasterizeLineDDA` / `cg::drawLineDDA` in `src/cg_algorithms.cpp` |
| **Bresenham's Line Algorithm (8 octants)** | `cg::rasterizeLineBresenham` / `cg::drawLineBresenham` in `src/cg_algorithms.cpp` |
| **Midpoint Circle Algorithm (8-way symmetry)** | `cg::rasterizeCircleMidpoint` / `cg::drawCircleMidpoint` in `src/cg_algorithms.cpp` |
| **Scan-Line Polygon Fill** | `cg::scanlineFillPolygon` / `cg::drawFilledPolygonScanline` in `src/cg_algorithms.cpp` |
| **Cohen-Sutherland 2D Line Clipping** | `cg::computeOutCode`, `cg::cohenSutherlandClip` in `src/cg_algorithms.cpp` |
| **Window-to-Viewport Transformation** | `cg::windowToViewport` + secondary `glViewport` in `Renderer::drawTacticalRadar` (`src/renderer.cpp`) |
| **2D/3D Transformations, Reflection, Shear & Hierarchical Modeling** | `buildShearMatrix` (`src/math_types.hpp`), `Renderer::drawPlayer`, `Renderer::drawEnergyCore`, `Renderer::drawEnemies` (`src/renderer.cpp`) |
| **3D Viewing & Projections (Perspective vs. Orthographic)** | `Renderer::applyCameraAndProjection` (`gluPerspective`, `glOrtho`, `gluLookAt`) in `src/renderer.cpp` |
| **Hidden Surface Removal (Z-Buffer & Back-Face Culling)** | `Renderer::render` (`GL_DEPTH_TEST`, `GL_CULL_FACE`, `glPolygonMode`) in `src/renderer.cpp` |
| **Phong Illumination & Flat/Gouraud Shading** | `Renderer::configureLighting`, `setMaterial`, `glShadeModel` in `src/renderer.cpp` |
| **Parametric Cubic Bézier Curves** | `cg::evalBezierCubic`, `cg::evalBezierCubicTangent` (`src/cg_algorithms.cpp`) + `Renderer::drawBezierVisuals` (`src/renderer.cpp`) |
| **GLUT Interaction, Animation & Menus** | Double buffering, `glutTimerFunc`, keyboard/mouse callbacks, and right-click submenu in `src/main.cpp` |
# glut-project
# glut-project
# glut-project
