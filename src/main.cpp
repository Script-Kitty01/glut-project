#include "game_state.hpp"
#include "renderer.hpp"

#include <GL/glut.h>
#include <cctype>
#include <cstdlib>

namespace {

GameState g_state;
Renderer  g_renderer;
int       g_winW = 1280;
int       g_winH = 760;
int       g_lastTimeMs = 0;

enum MenuAction {
    MENU_CAM_CHASE = 100,
    MENU_CAM_ORBIT,
    MENU_CAM_ORTHO,

    MENU_LINE_BRESENHAM = 200,
    MENU_LINE_DDA,
    MENU_TOGGLE_CLIP_DBG,
    MENU_TOGGLE_SCANLINE,
    MENU_TOGGLE_RADAR,

    MENU_TOGGLE_ZBUFFER = 300,
    MENU_TOGGLE_CULLING,
    MENU_TOGGLE_WIREFRAME,

    MENU_SHADE_GOURAUD = 400,
    MENU_SHADE_FLAT,
    MENU_TOGGLE_LIGHTING,
    MENU_TOGGLE_AMBIENT,
    MENU_TOGGLE_DIFFUSE,
    MENU_TOGGLE_SPECULAR,

    MENU_TOGGLE_BEZIER = 500,
    MENU_TOGGLE_REFLECT_SHEAR,

    MENU_PAUSE_RESUME = 600,
    MENU_RESTART,
    MENU_TOGGLE_HELP,
    MENU_QUIT
};

void onDisplay() {
    g_renderer.render(g_state, g_winW, g_winH);
    glutSwapBuffers();
}

void onReshape(int w, int h) {
    g_winW = (w > 1) ? w : 1;
    g_winH = (h > 1) ? h : 1;
    glViewport(0, 0, g_winW, g_winH);
}

void onTimer(int /*value*/) {
    int nowMs = glutGet(GLUT_ELAPSED_TIME);
    float dt = (g_lastTimeMs == 0) ? 0.016f : static_cast<float>(nowMs - g_lastTimeMs) * 0.001f;
    g_lastTimeMs = nowMs;

    g_state.update(dt);
    glutPostRedisplay();
    glutTimerFunc(16, onTimer, 0);
}

void onKeyboard(unsigned char key, int /*x*/, int /*y*/) {
    unsigned char k = static_cast<unsigned char>(std::tolower(key));

    if (key == 27) { // ESC
        if (g_state.cg.showHelpOverlay) {
            g_state.cg.showHelpOverlay = false;
            return;
        }
        std::exit(0);
    }

    if (g_state.phase == GamePhase::TITLE) {
        if (key == '\r' || key == '\n' || key == ' ') {
            g_state.startNewGame();
            return;
        }
    } else if (g_state.phase == GamePhase::GAME_OVER) {
        if (key == '\r' || key == '\n' || k == 'r') {
            g_state.startNewGame();
            return;
        }
    }

    switch (k) {
        // Movement & Actions
        case 'w': g_state.input.moveForward  = true; break;
        case 's': g_state.input.moveBackward = true; break;
        case 'a': g_state.input.moveLeft     = true; break;
        case 'd': g_state.input.moveRight    = true; break;
        case ' ': g_state.input.fireHeld     = true; break;
        case 'q': g_state.input.boostHeld    = true; g_state.triggerBoost(); break;
        case 'e': g_state.fireBezierMissile(); break;

        // Game Flow
        case 'p':
            if (g_state.phase == GamePhase::PLAYING) g_state.phase = GamePhase::PAUSED;
            else if (g_state.phase == GamePhase::PAUSED) g_state.phase = GamePhase::PLAYING;
            break;
        case 'r':
            g_state.startNewGame();
            break;
        case 'h':
            g_state.cg.showHelpOverlay = !g_state.cg.showHelpOverlay;
            break;

        // VTU Computer Graphics Live Toggles
        case 'v': {
            int next = (static_cast<int>(g_state.cg.cameraMode) + 1) % 3;
            g_state.cg.cameraMode = static_cast<CameraMode>(next);
            const char* names[] = {
                "CAMERA: PERSPECTIVE CHASE (gluPerspective)",
                "CAMERA: PERSPECTIVE ORBIT (Drag Middle Mouse or [ / ])",
                "CAMERA: ORTHOGRAPHIC TOP-DOWN (glOrtho)"
            };
            g_state.setBanner(names[next], 2.0f);
            break;
        }
        case 'l':
            g_state.cg.lineAlgo = (g_state.cg.lineAlgo == LineAlgorithm::BRESENHAM)
                                      ? LineAlgorithm::DDA
                                      : LineAlgorithm::BRESENHAM;
            g_state.setBanner(g_state.cg.lineAlgo == LineAlgorithm::BRESENHAM
                                  ? "LINE RASTERIZER: BRESENHAM (INTEGER)"
                                  : "LINE RASTERIZER: DDA", 1.8f);
            break;
        case 'c':
            g_state.cg.showClippingDebug = !g_state.cg.showClippingDebug;
            g_state.setBanner(g_state.cg.showClippingDebug
                                  ? "COHEN-SUTHERLAND CLIP DEBUG: ON"
                                  : "COHEN-SUTHERLAND CLIP DEBUG: OFF", 1.8f);
            break;
        case 'k':
            g_state.cg.showScanlineFill = !g_state.cg.showScanlineFill;
            g_state.setBanner(g_state.cg.showScanlineFill
                                  ? "SCAN-LINE POLYGON FILL: ON"
                                  : "SCAN-LINE POLYGON FILL: OFF", 1.8f);
            break;
        case 'b':
            g_state.cg.showBezierPaths = !g_state.cg.showBezierPaths;
            g_state.setBanner(g_state.cg.showBezierPaths
                                  ? "CUBIC BEZIER PATHS & HULLS: ON"
                                  : "CUBIC BEZIER PATHS & HULLS: OFF", 1.8f);
            break;
        case 'g':
            g_state.cg.smoothShading = !g_state.cg.smoothShading;
            g_state.setBanner(g_state.cg.smoothShading
                                  ? "SHADING: GOURAUD (GL_SMOOTH)"
                                  : "SHADING: FLAT (GL_FLAT)", 1.8f);
            break;
        case 'z':
            g_state.cg.depthTestEnabled = !g_state.cg.depthTestEnabled;
            g_state.setBanner(g_state.cg.depthTestEnabled
                                  ? "Z-BUFFER DEPTH TEST: ENABLED"
                                  : "Z-BUFFER DEPTH TEST: DISABLED", 1.8f);
            break;
        case 'f':
            g_state.cg.backfaceCulling = !g_state.cg.backfaceCulling;
            g_state.setBanner(g_state.cg.backfaceCulling
                                  ? "BACK-FACE CULLING: ENABLED"
                                  : "BACK-FACE CULLING: DISABLED", 1.8f);
            break;
        case 'm':
            g_state.cg.wireframeMode = !g_state.cg.wireframeMode;
            g_state.setBanner(g_state.cg.wireframeMode
                                  ? "POLYGON MODE: WIREFRAME (GL_LINE)"
                                  : "POLYGON MODE: SOLID (GL_FILL)", 1.8f);
            break;
        case 't':
            g_state.cg.showReflectionAndShear = !g_state.cg.showReflectionAndShear;
            g_state.setBanner(g_state.cg.showReflectionAndShear
                                  ? "3D REFLECTION & SHEAR MATRIX: ON"
                                  : "3D REFLECTION & SHEAR MATRIX: OFF", 1.8f);
            break;
        case '7':
            g_state.cg.lightAmbient = !g_state.cg.lightAmbient;
            g_state.setBanner(g_state.cg.lightAmbient ? "PHONG AMBIENT: ON" : "PHONG AMBIENT: OFF", 1.5f);
            break;
        case '8':
            g_state.cg.lightDiffuse = !g_state.cg.lightDiffuse;
            g_state.setBanner(g_state.cg.lightDiffuse ? "PHONG DIFFUSE: ON" : "PHONG DIFFUSE: OFF", 1.5f);
            break;
        case '9':
            g_state.cg.lightSpecular = !g_state.cg.lightSpecular;
            g_state.setBanner(g_state.cg.lightSpecular ? "PHONG SPECULAR: ON" : "PHONG SPECULAR: OFF", 1.5f);
            break;
        case '[':
            g_state.orbitYaw -= 8.0f;
            break;
        case ']':
            g_state.orbitYaw += 8.0f;
            break;
        case '-':
            g_state.orbitDist = clampf(g_state.orbitDist + 3.0f, 22.0f, 78.0f);
            break;
        case '=':
            g_state.orbitDist = clampf(g_state.orbitDist - 3.0f, 22.0f, 78.0f);
            break;
        default:
            break;
    }
}

void onKeyboardUp(unsigned char key, int /*x*/, int /*y*/) {
    unsigned char k = static_cast<unsigned char>(std::tolower(key));
    switch (k) {
        case 'w': g_state.input.moveForward  = false; break;
        case 's': g_state.input.moveBackward = false; break;
        case 'a': g_state.input.moveLeft     = false; break;
        case 'd': g_state.input.moveRight    = false; break;
        case ' ': g_state.input.fireHeld     = false; break;
        case 'q': g_state.input.boostHeld    = false; break;
        default: break;
    }
}

void onSpecial(int key, int /*x*/, int /*y*/) {
    switch (key) {
        case GLUT_KEY_UP:    g_state.input.moveForward  = true; break;
        case GLUT_KEY_DOWN:  g_state.input.moveBackward = true; break;
        case GLUT_KEY_LEFT:  g_state.input.moveLeft     = true; break;
        case GLUT_KEY_RIGHT: g_state.input.moveRight    = true; break;
        default: break;
    }
}

void onSpecialUp(int key, int /*x*/, int /*y*/) {
    switch (key) {
        case GLUT_KEY_UP:    g_state.input.moveForward  = false; break;
        case GLUT_KEY_DOWN:  g_state.input.moveBackward = false; break;
        case GLUT_KEY_LEFT:  g_state.input.moveLeft     = false; break;
        case GLUT_KEY_RIGHT: g_state.input.moveRight    = false; break;
        default: break;
    }
}

void updateMouseAim(int x, int y) {
    Vec3 worldPt;
    if (g_renderer.screenToArenaPlane(x, y, g_winW, g_winH, g_state, worldPt)) {
        g_state.input.mouseAimWorld = worldPt;
        g_state.input.hasMouseAim = true;
    }
}

void onMouse(int button, int state, int x, int y) {
    if (button == GLUT_LEFT_BUTTON) {
        if (state == GLUT_DOWN) {
            if (g_state.phase == GamePhase::TITLE) {
                g_state.startNewGame();
                return;
            }
            updateMouseAim(x, y);
            g_state.input.fireHeld = true;
        } else {
            g_state.input.fireHeld = false;
        }
    } else if (button == GLUT_MIDDLE_BUTTON) {
        g_state.input.orbitDragging = (state == GLUT_DOWN);
        g_state.input.lastMouseX = x;
        g_state.input.lastMouseY = y;
    }
}

void onMotion(int x, int y) {
    if (g_state.input.orbitDragging) {
        int dx = x - g_state.input.lastMouseX;
        int dy = y - g_state.input.lastMouseY;
        g_state.orbitYaw += dx * 0.45f;
        g_state.orbitPitch = clampf(g_state.orbitPitch + dy * 0.35f, 12.0f, 80.0f);
        g_state.input.lastMouseX = x;
        g_state.input.lastMouseY = y;
    } else {
        updateMouseAim(x, y);
    }
}

void onPassiveMotion(int x, int y) {
    updateMouseAim(x, y);
}

void onMenu(int action) {
    switch (action) {
        case MENU_CAM_CHASE:
            g_state.cg.cameraMode = CameraMode::CHASE_PERSPECTIVE;
            g_state.setBanner("CAMERA: PERSPECTIVE CHASE", 1.8f);
            break;
        case MENU_CAM_ORBIT:
            g_state.cg.cameraMode = CameraMode::ORBIT_PERSPECTIVE;
            g_state.setBanner("CAMERA: PERSPECTIVE ORBIT", 1.8f);
            break;
        case MENU_CAM_ORTHO:
            g_state.cg.cameraMode = CameraMode::ORTHO_TOPDOWN;
            g_state.setBanner("CAMERA: ORTHOGRAPHIC TOP-DOWN (glOrtho)", 1.8f);
            break;
        case MENU_LINE_BRESENHAM:
            g_state.cg.lineAlgo = LineAlgorithm::BRESENHAM;
            g_state.setBanner("RADAR LINE ALGO: BRESENHAM", 1.8f);
            break;
        case MENU_LINE_DDA:
            g_state.cg.lineAlgo = LineAlgorithm::DDA;
            g_state.setBanner("RADAR LINE ALGO: DDA", 1.8f);
            break;
        case MENU_TOGGLE_CLIP_DBG:
            g_state.cg.showClippingDebug = !g_state.cg.showClippingDebug;
            break;
        case MENU_TOGGLE_SCANLINE:
            g_state.cg.showScanlineFill = !g_state.cg.showScanlineFill;
            break;
        case MENU_TOGGLE_RADAR:
            g_state.cg.showRadar = !g_state.cg.showRadar;
            break;
        case MENU_TOGGLE_ZBUFFER:
            g_state.cg.depthTestEnabled = !g_state.cg.depthTestEnabled;
            break;
        case MENU_TOGGLE_CULLING:
            g_state.cg.backfaceCulling = !g_state.cg.backfaceCulling;
            break;
        case MENU_TOGGLE_WIREFRAME:
            g_state.cg.wireframeMode = !g_state.cg.wireframeMode;
            break;
        case MENU_SHADE_GOURAUD:
            g_state.cg.smoothShading = true;
            g_state.setBanner("SHADING: GOURAUD (GL_SMOOTH)", 1.8f);
            break;
        case MENU_SHADE_FLAT:
            g_state.cg.smoothShading = false;
            g_state.setBanner("SHADING: FLAT (GL_FLAT)", 1.8f);
            break;
        case MENU_TOGGLE_LIGHTING:
            g_state.cg.lightingEnabled = !g_state.cg.lightingEnabled;
            break;
        case MENU_TOGGLE_AMBIENT:
            g_state.cg.lightAmbient = !g_state.cg.lightAmbient;
            break;
        case MENU_TOGGLE_DIFFUSE:
            g_state.cg.lightDiffuse = !g_state.cg.lightDiffuse;
            break;
        case MENU_TOGGLE_SPECULAR:
            g_state.cg.lightSpecular = !g_state.cg.lightSpecular;
            break;
        case MENU_TOGGLE_BEZIER:
            g_state.cg.showBezierPaths = !g_state.cg.showBezierPaths;
            break;
        case MENU_TOGGLE_REFLECT_SHEAR:
            g_state.cg.showReflectionAndShear = !g_state.cg.showReflectionAndShear;
            break;
        case MENU_PAUSE_RESUME:
            if (g_state.phase == GamePhase::PLAYING) g_state.phase = GamePhase::PAUSED;
            else if (g_state.phase == GamePhase::PAUSED) g_state.phase = GamePhase::PLAYING;
            break;
        case MENU_RESTART:
            g_state.startNewGame();
            break;
        case MENU_TOGGLE_HELP:
            g_state.cg.showHelpOverlay = !g_state.cg.showHelpOverlay;
            break;
        case MENU_QUIT:
            std::exit(0);
            break;
        default:
            break;
    }
    glutPostRedisplay();
}

void buildGlutMenu() {
    int camMenu = glutCreateMenu(onMenu);
    glutAddMenuEntry("Perspective Chase (gluPerspective)", MENU_CAM_CHASE);
    glutAddMenuEntry("Perspective Orbit (Middle-Drag / [ ])", MENU_CAM_ORBIT);
    glutAddMenuEntry("Orthographic Top-Down (glOrtho)", MENU_CAM_ORTHO);

    int rasterMenu = glutCreateMenu(onMenu);
    glutAddMenuEntry("Bresenham Line Algorithm", MENU_LINE_BRESENHAM);
    glutAddMenuEntry("DDA Line Algorithm", MENU_LINE_DDA);
    glutAddMenuEntry("Toggle Cohen-Sutherland Clip Debug", MENU_TOGGLE_CLIP_DBG);
    glutAddMenuEntry("Toggle Scan-Line Polygon Fill", MENU_TOGGLE_SCANLINE);
    glutAddMenuEntry("Toggle Secondary Radar Viewport", MENU_TOGGLE_RADAR);

    int hsrMenu = glutCreateMenu(onMenu);
    glutAddMenuEntry("Toggle Z-Buffer Depth Test [Z]", MENU_TOGGLE_ZBUFFER);
    glutAddMenuEntry("Toggle Back-Face Culling [F]", MENU_TOGGLE_CULLING);
    glutAddMenuEntry("Toggle Wireframe / Solid [M]", MENU_TOGGLE_WIREFRAME);

    int lightMenu = glutCreateMenu(onMenu);
    glutAddMenuEntry("Gouraud Smooth Shading (GL_SMOOTH)", MENU_SHADE_GOURAUD);
    glutAddMenuEntry("Flat Shading (GL_FLAT)", MENU_SHADE_FLAT);
    glutAddMenuEntry("Toggle Lighting On/Off", MENU_TOGGLE_LIGHTING);
    glutAddMenuEntry("Toggle Ambient Component [7]", MENU_TOGGLE_AMBIENT);
    glutAddMenuEntry("Toggle Diffuse Component [8]", MENU_TOGGLE_DIFFUSE);
    glutAddMenuEntry("Toggle Specular Component [9]", MENU_TOGGLE_SPECULAR);

    int curvesMenu = glutCreateMenu(onMenu);
    glutAddMenuEntry("Toggle Cubic Bezier Paths & Hulls [B]", MENU_TOGGLE_BEZIER);
    glutAddMenuEntry("Toggle 3D Reflection & Shear Matrix [T]", MENU_TOGGLE_REFLECT_SHEAR);

    glutCreateMenu(onMenu);
    glutAddSubMenu("Viewing & Projections", camMenu);
    glutAddSubMenu("2D Rasterization & Clipping", rasterMenu);
    glutAddSubMenu("Hidden Surface Removal", hsrMenu);
    glutAddSubMenu("Illumination & Shading", lightMenu);
    glutAddSubMenu("Curves & 3D Transforms", curvesMenu);
    glutAddMenuEntry("Pause / Resume [P]", MENU_PAUSE_RESUME);
    glutAddMenuEntry("Restart Game [R]", MENU_RESTART);
    glutAddMenuEntry("Show / Hide Help [H]", MENU_TOGGLE_HELP);
    glutAddMenuEntry("Quit [ESC]", MENU_QUIT);

    glutAttachMenu(GLUT_RIGHT_BUTTON);
}

} // namespace

int main(int argc, char** argv) {
    glutInit(&argc, argv);
    glutInitDisplayMode(GLUT_DOUBLE | GLUT_RGB | GLUT_DEPTH);
    glutInitWindowSize(g_winW, g_winH);
    glutInitWindowPosition(80, 60);
    glutCreateWindow("AstroGuard 3D - VTU 5th-Sem Computer Graphics GLUT Project");

    glutIgnoreKeyRepeat(1);
    g_state.init();
    buildGlutMenu();

    glutDisplayFunc(onDisplay);
    glutReshapeFunc(onReshape);
    glutKeyboardFunc(onKeyboard);
    glutKeyboardUpFunc(onKeyboardUp);
    glutSpecialFunc(onSpecial);
    glutSpecialUpFunc(onSpecialUp);
    glutMouseFunc(onMouse);
    glutMotionFunc(onMotion);
    glutPassiveMotionFunc(onPassiveMotion);
    glutTimerFunc(16, onTimer, 0);

    glutMainLoop();
    return 0;
}
