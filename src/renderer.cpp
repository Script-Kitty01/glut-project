#include "renderer.hpp"
#include "cg_algorithms.hpp"

#include <GL/glut.h>
#include <cmath>
#include <cstdio>
#include <sstream>

namespace {

void setMaterial(float ar, float ag, float ab,
                 float dr, float dg, float db,
                 float sr, float sg, float sb,
                 float shininess,
                 float er = 0.0f, float eg = 0.0f, float eb = 0.0f,
                 float alpha = 1.0f) {
    GLfloat amb[4]  = {ar, ag, ab, alpha};
    GLfloat diff[4] = {dr, dg, db, alpha};
    GLfloat spec[4] = {sr, sg, sb, alpha};
    GLfloat emit[4] = {er, eg, eb, alpha};
    glMaterialfv(GL_FRONT_AND_BACK, GL_AMBIENT, amb);
    glMaterialfv(GL_FRONT_AND_BACK, GL_DIFFUSE, diff);
    glMaterialfv(GL_FRONT_AND_BACK, GL_SPECULAR, spec);
    glMaterialfv(GL_FRONT_AND_BACK, GL_EMISSION, emit);
    glMaterialf(GL_FRONT_AND_BACK, GL_SHININESS, shininess);
    glColor4f(dr, dg, db, alpha);
}

void drawRasterLine(LineAlgorithm algo, int x0, int y0, int x1, int y1, float ptSize = 1.6f) {
    if (algo == LineAlgorithm::BRESENHAM) {
        cg::drawLineBresenham(x0, y0, x1, y1, ptSize);
    } else {
        cg::drawLineDDA(x0, y0, x1, y1, ptSize);
    }
}

} // namespace

void Renderer::render(const GameState& state, int winW, int winH) {
    if (winW <= 0 || winH <= 0) return;

    glViewport(0, 0, winW, winH);
    glClearColor(0.025f, 0.035f, 0.075f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    // Hidden Surface Removal & Rendering Mode controls
    if (state.cg.depthTestEnabled) {
        glEnable(GL_DEPTH_TEST);
    } else {
        glDisable(GL_DEPTH_TEST);
    }

    if (state.cg.backfaceCulling) {
        glEnable(GL_CULL_FACE);
        glCullFace(GL_BACK);
        glFrontFace(GL_CCW);
    } else {
        glDisable(GL_CULL_FACE);
    }

    glPolygonMode(GL_FRONT_AND_BACK, state.cg.wireframeMode ? GL_LINE : GL_FILL);
    glShadeModel(state.cg.smoothShading ? GL_SMOOTH : GL_FLAT);
    glEnable(GL_NORMALIZE);

    applyCameraAndProjection(state, winW, winH);
    configureLighting(state);

    // 3D Scene
    drawStarfield(state);
    drawArenaFloor(state);
    drawEnergyCore(state);
    drawPlayer(state);
    drawEnemies(state);
    drawProjectiles(state);
    drawOrbs(state);
    if (state.cg.showBezierPaths) {
        drawBezierVisuals(state);
    }
    drawParticles(state);

    // Reset state for clean 2D overlays & secondary radar viewport
    glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
    glDisable(GL_LIGHTING);
    glDisable(GL_CULL_FACE);
    glDisable(GL_DEPTH_TEST);

    drawHUD(state, winW, winH);
    if (state.cg.showRadar) {
        drawTacticalRadar(state, winW, winH);
    }

    if (state.phase == GamePhase::TITLE) {
        drawTitleOverlay(state, winW, winH);
    } else if (state.phase == GamePhase::PAUSED) {
        drawPauseOverlay(winW, winH);
    } else if (state.phase == GamePhase::GAME_OVER) {
        drawGameOverOverlay(state, winW, winH);
    }

    if (state.cg.showHelpOverlay) {
        drawHelpOverlay(state, winW, winH);
    }
}

void Renderer::applyCameraAndProjection(const GameState& state, int winW, int winH) {
    float aspect = static_cast<float>(winW) / static_cast<float>(std::max(1, winH));

    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();

    CameraMode mode = (state.phase == GamePhase::TITLE)
                          ? CameraMode::ORBIT_PERSPECTIVE
                          : state.cg.cameraMode;

    if (mode == CameraMode::ORTHO_TOPDOWN) {
        // Pure Parallel Orthographic Projection
        float span = GameState::ARENA_RADIUS + 4.5f;
        glOrtho(-span * aspect, span * aspect, -span, span, 1.0, 200.0);
    } else {
        // Perspective Projection
        gluPerspective(50.0, aspect, 0.5, 280.0);
    }

    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();

    if (mode == CameraMode::CHASE_PERSPECTIVE) {
        // Smooth elevated chase view centered between player & core
        Vec3 focus = lerp({0.0f, 1.0f, 0.0f}, state.player.pos, 0.55f);
        Vec3 eye   = focus + Vec3{0.0f, 24.0f, 27.0f};
        gluLookAt(eye.x, eye.y, eye.z,
                  focus.x, focus.y, focus.z,
                  0.0, 1.0, 0.0);
    } else if (mode == CameraMode::ORBIT_PERSPECTIVE) {
        float yawRad   = state.orbitYaw * DEG2RAD;
        float pitchRad = clampf(state.orbitPitch, 10.0f, 80.0f) * DEG2RAD;
        float dist     = state.orbitDist;
        float ex = dist * std::cos(pitchRad) * std::sin(yawRad);
        float ey = dist * std::sin(pitchRad);
        float ez = dist * std::cos(pitchRad) * std::cos(yawRad);
        gluLookAt(ex, ey, ez, 0.0, 1.2, 0.0, 0.0, 1.0, 0.0);
    } else {
        // Top-down orthographic camera
        gluLookAt(0.0, 62.0, 0.01,
                  0.0, 0.0, 0.0,
                  0.0, 0.0, -1.0);
    }
}

bool Renderer::screenToArenaPlane(int mouseX, int mouseY, int winW, int winH,
                                  const GameState& state, Vec3& outWorld) {
    if (winW <= 0 || winH <= 0) return false;

    glViewport(0, 0, winW, winH);
    applyCameraAndProjection(state, winW, winH);

    GLdouble modelview[16], projection[16];
    GLint viewport[4];
    glGetDoublev(GL_MODELVIEW_MATRIX, modelview);
    glGetDoublev(GL_PROJECTION_MATRIX, projection);
    glGetIntegerv(GL_VIEWPORT, viewport);

    GLdouble winX = static_cast<GLdouble>(mouseX);
    GLdouble winY = static_cast<GLdouble>(viewport[3] - mouseY);

    GLdouble nx, ny, nz, fx, fy, fz;
    if (!gluUnProject(winX, winY, 0.0, modelview, projection, viewport, &nx, &ny, &nz)) return false;
    if (!gluUnProject(winX, winY, 1.0, modelview, projection, viewport, &fx, &fy, &fz)) return false;

    double dy = fy - ny;
    if (std::fabs(dy) < 1e-6) return false;
    double targetY = 1.6;
    double t = (targetY - ny) / dy;
    outWorld = {
        static_cast<float>(nx + t * (fx - nx)),
        static_cast<float>(targetY),
        static_cast<float>(nz + t * (fz - nz))
    };
    return true;
}

void Renderer::configureLighting(const GameState& state) {
    if (!state.cg.lightingEnabled) {
        glDisable(GL_LIGHTING);
        return;
    }

    glEnable(GL_LIGHTING);
    glEnable(GL_LIGHT0);
    glEnable(GL_LIGHT1);

    GLfloat globalAmb[4] = {
        state.cg.lightAmbient ? 0.14f : 0.0f,
        state.cg.lightAmbient ? 0.16f : 0.0f,
        state.cg.lightAmbient ? 0.22f : 0.0f,
        1.0f
    };
    glLightModelfv(GL_LIGHT_MODEL_AMBIENT, globalAmb);

    // LIGHT0: Directional Starlight (Phong Ambient + Diffuse + Specular)
    GLfloat l0Pos[4]  = {0.45f, 0.85f, 0.55f, 0.0f}; // w=0 -> directional
    GLfloat l0Amb[4]  = {state.cg.lightAmbient ? 0.24f : 0.0f,
                         state.cg.lightAmbient ? 0.26f : 0.0f,
                         state.cg.lightAmbient ? 0.34f : 0.0f, 1.0f};
    GLfloat l0Diff[4] = {state.cg.lightDiffuse ? 0.92f : 0.0f,
                         state.cg.lightDiffuse ? 0.94f : 0.0f,
                         state.cg.lightDiffuse ? 1.00f : 0.0f, 1.0f};
    GLfloat l0Spec[4] = {state.cg.lightSpecular ? 1.0f : 0.0f,
                         state.cg.lightSpecular ? 1.0f : 0.0f,
                         state.cg.lightSpecular ? 1.0f : 0.0f, 1.0f};
    glLightfv(GL_LIGHT0, GL_POSITION, l0Pos);
    glLightfv(GL_LIGHT0, GL_AMBIENT,  l0Amb);
    glLightfv(GL_LIGHT0, GL_DIFFUSE,  l0Diff);
    glLightfv(GL_LIGHT0, GL_SPECULAR, l0Spec);

    // LIGHT1: Positional Point Light inside the Central Energy Core
    float flash = state.coreHitFlash;
    GLfloat l1Pos[4]  = {0.0f, 3.2f, 0.0f, 1.0f}; // w=1 -> point light
    GLfloat l1Amb[4]  = {0.0f, 0.0f, 0.0f, 1.0f};
    GLfloat l1Diff[4] = {state.cg.lightDiffuse ? (0.20f + 0.80f * flash) : 0.0f,
                         state.cg.lightDiffuse ? (0.85f * (1.0f - flash * 0.7f)) : 0.0f,
                         state.cg.lightDiffuse ? (1.00f * (1.0f - flash * 0.8f)) : 0.0f, 1.0f};
    GLfloat l1Spec[4] = {state.cg.lightSpecular ? 0.5f : 0.0f,
                         state.cg.lightSpecular ? 0.8f : 0.0f,
                         state.cg.lightSpecular ? 1.0f : 0.0f, 1.0f};
    glLightfv(GL_LIGHT1, GL_POSITION, l1Pos);
    glLightfv(GL_LIGHT1, GL_AMBIENT,  l1Amb);
    glLightfv(GL_LIGHT1, GL_DIFFUSE,  l1Diff);
    glLightfv(GL_LIGHT1, GL_SPECULAR, l1Spec);
    glLightf(GL_LIGHT1, GL_CONSTANT_ATTENUATION, 1.0f);
    glLightf(GL_LIGHT1, GL_LINEAR_ATTENUATION, 0.035f);
    glLightf(GL_LIGHT1, GL_QUADRATIC_ATTENUATION, 0.002f);
}

void Renderer::drawStarfield(const GameState& state) {
    glDisable(GL_LIGHTING);
    for (const auto& s : state.stars) {
        float twinkle = 0.75f + 0.25f * std::sin(state.elapsedTime * 2.5f + s.pos.x);
        float b = s.brightness * twinkle;
        glPointSize(s.size);
        glBegin(GL_POINTS);
        glColor3f(b * 0.85f, b * 0.92f, b);
        glVertex3f(s.pos.x, s.pos.y, s.pos.z);
        glEnd();
    }
    if (state.cg.lightingEnabled) glEnable(GL_LIGHTING);
}

void Renderer::drawArenaFloor(const GameState& state) {
    glDisable(GL_LIGHTING);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    // Subtle translucent arena disc so the reflected core rings below y=0 show through
    glColor4f(0.05f, 0.09f, 0.18f, 0.42f);
    glBegin(GL_TRIANGLE_FAN);
    glVertex3f(0.0f, 0.0f, 0.0f);
    const int segs = 64;
    for (int i = 0; i <= segs; ++i) {
        float a = (static_cast<float>(i) / segs) * 2.0f * PI_F;
        glVertex3f(std::cos(a) * GameState::ARENA_RADIUS, 0.0f,
                   std::sin(a) * GameState::ARENA_RADIUS);
    }
    glEnd();

    // Concentric rings and radial grid lines
    glLineWidth(1.0f);
    glColor4f(0.14f, 0.36f, 0.58f, 0.45f);
    for (float r = 6.0f; r <= GameState::ARENA_RADIUS; r += 6.0f) {
        glBegin(GL_LINE_LOOP);
        for (int i = 0; i < segs; ++i) {
            float a = (static_cast<float>(i) / segs) * 2.0f * PI_F;
            glVertex3f(std::cos(a) * r, 0.02f, std::sin(a) * r);
        }
        glEnd();
    }

    glBegin(GL_LINES);
    for (int i = 0; i < 12; ++i) {
        float a = (static_cast<float>(i) / 12.0f) * 2.0f * PI_F;
        glVertex3f(std::cos(a) * GameState::CORE_RADIUS, 0.02f,
                   std::sin(a) * GameState::CORE_RADIUS);
        glVertex3f(std::cos(a) * GameState::ARENA_RADIUS, 0.02f,
                   std::sin(a) * GameState::ARENA_RADIUS);
    }
    glEnd();

    // Glowing outer perimeter ring
    glLineWidth(2.4f);
    glColor4f(0.22f, 0.78f, 0.96f, 0.85f);
    glBegin(GL_LINE_LOOP);
    for (int i = 0; i < segs; ++i) {
        float a = (static_cast<float>(i) / segs) * 2.0f * PI_F;
        glVertex3f(std::cos(a) * GameState::ARENA_RADIUS, 0.05f,
                   std::sin(a) * GameState::ARENA_RADIUS);
    }
    glEnd();
    glLineWidth(1.0f);

    glDisable(GL_BLEND);
    if (state.cg.lightingEnabled) glEnable(GL_LIGHTING);
}

void Renderer::drawCoreRings(float t) {
    // Hierarchical gimbal rings around the central energy crystal
    glPushMatrix();
        glTranslatef(0.0f, 2.2f, 0.0f);

        // Outer gimbal ring
        glPushMatrix();
            glRotatef(t * 42.0f, 0.0f, 1.0f, 0.0f);
            glRotatef(35.0f, 1.0f, 0.0f, 0.0f);
            setMaterial(0.10f, 0.35f, 0.50f,
                        0.20f, 0.72f, 0.95f,
                        0.85f, 0.95f, 1.00f, 64.0f,
                        0.05f, 0.18f, 0.28f);
            glutSolidTorus(0.15, 2.35, 14, 36);

            // Inner gimbal ring nested inside outer ring hierarchy
            glPushMatrix();
                glRotatef(-t * 78.0f, 1.0f, 0.4f, 0.0f);
                setMaterial(0.18f, 0.25f, 0.45f,
                            0.45f, 0.78f, 1.00f,
                            1.00f, 1.00f, 1.00f, 80.0f,
                            0.10f, 0.25f, 0.40f);
                glutSolidTorus(0.12, 1.75, 12, 30);
            glPopMatrix();
        glPopMatrix();

        // Pulsing faceted crystal core
        float pulse = 1.0f + 0.08f * std::sin(t * 4.5f);
        glPushMatrix();
            glRotatef(t * 55.0f, 0.3f, 1.0f, 0.2f);
            glScalef(pulse, pulse * 1.25f, pulse);
            setMaterial(0.15f, 0.40f, 0.55f,
                        0.25f, 0.90f, 1.00f,
                        1.00f, 1.00f, 1.00f, 96.0f,
                        0.15f, 0.50f, 0.65f);
            glutSolidOctahedron();
        glPopMatrix();
    glPopMatrix();
}

void Renderer::drawEnergyCore(const GameState& state) {
    float hpFrac = state.coreHp / state.coreMaxHp;
    float flash = state.coreHitFlash;

    // 3D Reflection Demonstration: Reflect the core assembly across the XZ plane (y -> -y)
    if (state.cg.showReflectionAndShear) {
        glPushMatrix();
        glScalef(1.0f, -0.75f, 1.0f); // 3D Reflection across XZ plane
        if (state.cg.backfaceCulling) {
            glFrontFace(GL_CW); // Negative scale reverses winding
        }
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        drawCoreRings(state.elapsedTime);
        glDisable(GL_BLEND);
        if (state.cg.backfaceCulling) {
            glFrontFace(GL_CCW);
        }
        glPopMatrix();
    }

    // Reactor pedestal
    glPushMatrix();
        setMaterial(0.16f, 0.18f, 0.24f,
                    0.32f + 0.5f * flash, 0.38f * (1.0f - flash * 0.6f), 0.48f * (1.0f - flash * 0.6f),
                    0.7f, 0.75f, 0.85f, 48.0f);
        glRotatef(-90.0f, 1.0f, 0.0f, 0.0f);
        glutSolidCone(GameState::CORE_RADIUS * 0.85, 0.85, 24, 4);
    glPopMatrix();

    // Primary Energy Core & Gimbal Rings
    drawCoreRings(state.elapsedTime);

    // Health halo ring hovering above core
    glDisable(GL_LIGHTING);
    glPushMatrix();
        glTranslatef(0.0f, 0.2f, 0.0f);
        glLineWidth(3.0f);
        glColor3f(1.0f - hpFrac, hpFrac * 0.95f, 0.45f + 0.5f * hpFrac);
        glBegin(GL_LINE_STRIP);
        int arcSteps = static_cast<int>(48 * hpFrac);
        for (int i = 0; i <= arcSteps; ++i) {
            float a = (static_cast<float>(i) / 48.0f) * 2.0f * PI_F;
            glVertex3f(std::cos(a) * (GameState::CORE_RADIUS + 0.35f), 0.0f,
                       std::sin(a) * (GameState::CORE_RADIUS + 0.35f));
        }
        glEnd();
        glLineWidth(1.0f);
    glPopMatrix();
    if (state.cg.lightingEnabled) glEnable(GL_LIGHTING);
}

void Renderer::drawPlayer(const GameState& state) {
    const Player& p = state.player;
    float hit = p.hitFlashTimer;

    // Hierarchical Model Root: Starfighter Hull
    glPushMatrix();
        glTranslatef(p.pos.x, p.pos.y, p.pos.z);
        glRotatef(p.hullYaw, 0.0f, 1.0f, 0.0f);
        glRotatef(p.pitchTilt, 1.0f, 0.0f, 0.0f);
        glRotatef(p.bankRoll, 0.0f, 0.0f, 1.0f);

        // 1. Main Fuselage (Pointing along +Z in local ship space)
        glPushMatrix();
            setMaterial(0.14f, 0.22f, 0.32f,
                        0.28f + 0.65f * hit, 0.68f * (1.0f - 0.5f * hit), 0.95f * (1.0f - 0.6f * hit),
                        0.90f, 0.95f, 1.00f, 72.0f,
                        0.05f * hit, 0.08f, 0.14f);
            glTranslatef(0.0f, 0.0f, -0.85f);
            glutSolidCone(0.62, 2.45, 16, 6);
        glPopMatrix();

        // 2. Cockpit Canopy (Child of Fuselage)
        glPushMatrix();
            setMaterial(0.10f, 0.25f, 0.35f,
                        0.15f, 0.92f, 1.00f,
                        1.00f, 1.00f, 1.00f, 110.0f,
                        0.05f, 0.25f, 0.35f);
            glTranslatef(0.0f, 0.32f, 0.10f);
            glScalef(0.45f, 0.30f, 0.78f);
            glutSolidSphere(1.0, 16, 12);
        glPopMatrix();

        // 3. Left & Right Swept Wings (Children of Fuselage)
        for (int side : {-1, 1}) {
            glPushMatrix();
                setMaterial(0.12f, 0.18f, 0.26f,
                            0.22f, 0.52f, 0.80f,
                            0.80f, 0.85f, 0.95f, 52.0f);
                glTranslatef(side * 1.05f, -0.04f, -0.35f);
                glRotatef(side * -18.0f, 0.0f, 1.0f, 0.0f);
                glScalef(1.55f, 0.12f, 0.75f);
                glutSolidCube(1.0);
            glPopMatrix();

            // Wingtip glow pod
            glPushMatrix();
                setMaterial(0.1f, 0.3f, 0.35f,
                            0.2f, 0.95f, 1.0f,
                            1.0f, 1.0f, 1.0f, 96.0f,
                            0.1f, 0.55f, 0.75f);
                glTranslatef(side * 1.72f, -0.02f, -0.52f);
                glutSolidSphere(0.16, 10, 8);
            glPopMatrix();

            // 4. Twin Rotating Engine Turbines (Children of Fuselage)
            glPushMatrix();
                glTranslatef(side * 0.42f, -0.06f, -1.0f);
                glRotatef(p.turbineSpin * side, 0.0f, 0.0f, 1.0f);
                setMaterial(0.25f, 0.15f, 0.10f,
                            0.95f, 0.50f, 0.15f,
                            0.90f, 0.80f, 0.65f, 64.0f,
                            p.boostTimer > 0.0f ? 0.15f : 0.45f,
                            p.boostTimer > 0.0f ? 0.75f : 0.22f,
                            p.boostTimer > 0.0f ? 0.95f : 0.05f);
                glutSolidTorus(0.08, 0.20, 8, 12);
            glPopMatrix();
        }

        // 5. Independently Aiming Dorsal Plasma Turret (Nested Child Transform)
        glPushMatrix();
            glTranslatef(0.0f, 0.48f, -0.25f);
            glRotatef(p.turretYaw - p.hullYaw, 0.0f, 1.0f, 0.0f);

            glPushMatrix();
                setMaterial(0.20f, 0.22f, 0.28f,
                            0.72f, 0.78f, 0.88f,
                            1.00f, 1.00f, 1.00f, 90.0f);
                glScalef(0.45f, 0.24f, 0.52f);
                glutSolidCube(1.0);
            glPopMatrix();

            // Twin laser barrels
            for (int side : {-1, 1}) {
                glPushMatrix();
                    glTranslatef(side * 0.22f, 0.02f, 0.25f);
                    setMaterial(0.18f, 0.28f, 0.35f,
                                0.35f, 0.90f, 1.00f,
                                1.00f, 1.00f, 1.00f, 96.0f,
                                0.08f, 0.28f, 0.40f);
                    glutSolidCone(0.07, 0.95, 8, 2);
                glPopMatrix();
            }

            // Laser aiming sightline
            glDisable(GL_LIGHTING);
            glEnable(GL_BLEND);
            glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
            glColor4f(0.25f, 0.95f, 1.0f, 0.38f);
            glBegin(GL_LINES);
            glVertex3f(0.0f, 0.02f, 0.8f);
            glVertex3f(0.0f, 0.02f, 12.0f);
            glEnd();
            glDisable(GL_BLEND);
            if (state.cg.lightingEnabled) glEnable(GL_LIGHTING);
        glPopMatrix();

        // 6. Energy Shield Dome with Custom 3D Shear Matrix (glMultMatrixf)
        if (state.cg.showReflectionAndShear) {
            glPushMatrix();
                float shearAmp = (p.boostTimer > 0.0f || p.hitFlashTimer > 0.0f) ? 0.34f : 0.11f;
                float shXY = shearAmp * std::sin(p.shearPhase);
                float shZY = shearAmp * std::cos(p.shearPhase * 1.3f);
                float shearMat[16];
                buildShearMatrix(shearMat, shXY, 0.0f, 0.0f, 0.0f, 0.0f, shZY);
                glMultMatrixf(shearMat);

                glDisable(GL_LIGHTING);
                glEnable(GL_BLEND);
                glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
                float a = (p.boostTimer > 0.0f) ? 0.38f : 0.16f;
                glColor4f(0.20f + 0.7f * hit, 0.88f * (1.0f - 0.5f * hit), 1.0f, a);
                glutWireSphere(1.95, 14, 10);
                glDisable(GL_BLEND);
                if (state.cg.lightingEnabled) glEnable(GL_LIGHTING);
            glPopMatrix();
        }
    glPopMatrix();
}

void Renderer::drawEnemies(const GameState& state) {
    for (const auto& e : state.enemies) {
        float fl = e.hitFlash;
        glPushMatrix();
        glTranslatef(e.pos.x, e.pos.y, e.pos.z);

        if (e.type == EnemyType::RAIDER) {
            // Swept-wing Crimson Bezier Raider
            glRotatef(e.yaw, 0.0f, 1.0f, 0.0f);
            glRotatef(std::sin(state.elapsedTime * 5.0f + e.id) * 18.0f, 0.0f, 0.0f, 1.0f);

            setMaterial(0.28f, 0.06f, 0.12f,
                        0.92f, 0.20f + 0.7f * fl, 0.36f + 0.5f * fl,
                        1.00f, 0.80f, 0.85f, 70.0f,
                        0.28f * fl, 0.04f, 0.08f);
            glPushMatrix();
                glTranslatef(0.0f, 0.0f, -0.7f);
                glutSolidCone(0.55, 1.9, 12, 4);
            glPopMatrix();

            // Forward-swept wings
            for (int side : {-1, 1}) {
                glPushMatrix();
                    glTranslatef(side * 0.85f, 0.0f, -0.15f);
                    glRotatef(side * 28.0f, 0.0f, 1.0f, 0.0f);
                    glScalef(1.15f, 0.10f, 0.48f);
                    glutSolidCube(1.0);
                glPopMatrix();
            }
        } else if (e.type == EnemyType::ASTEROID) {
            // Tumbling Faceted Asteroid (highlights Flat vs Gouraud & Culling)
            glRotatef(e.spinAngle, 0.7f, 1.0f, 0.4f);
            glScalef(e.radius * 0.78f, e.radius * 0.68f, e.radius * 0.82f);
            setMaterial(0.22f, 0.18f, 0.15f,
                        0.66f + 0.34f * fl, 0.56f + 0.30f * fl, 0.44f + 0.30f * fl,
                        0.32f, 0.28f, 0.24f, 18.0f,
                        0.25f * fl, 0.15f * fl, 0.05f * fl);
            glutSolidIcosahedron();
        } else {
            // Heavy Hierarchical Armored Charger
            glRotatef(e.yaw, 0.0f, 1.0f, 0.0f);

            // Inner glowing core
            setMaterial(0.32f, 0.14f, 0.04f,
                        1.00f, 0.48f + 0.4f * fl, 0.12f + 0.4f * fl,
                        1.00f, 0.90f, 0.70f, 88.0f,
                        0.35f, 0.14f, 0.03f);
            glutSolidSphere(0.75, 16, 12);

            // Rotating armored outer torus ring
            glPushMatrix();
                glRotatef(e.spinAngle * 1.4f, 0.3f, 1.0f, 0.6f);
                setMaterial(0.18f, 0.16f, 0.22f,
                            0.55f + 0.4f * fl, 0.35f, 0.75f,
                            0.95f, 0.85f, 1.00f, 76.0f);
                glutSolidTorus(0.18, 1.25, 10, 22);

                // Orbiting spike nodes (nested hierarchy)
                for (int k = 0; k < 4; ++k) {
                    glPushMatrix();
                        glRotatef(k * 90.0f, 0.0f, 0.0f, 1.0f);
                        glTranslatef(1.32f, 0.0f, 0.0f);
                        glRotatef(90.0f, 0.0f, 1.0f, 0.0f);
                        glutSolidCone(0.18, 0.48, 8, 2);
                    glPopMatrix();
                }
            glPopMatrix();
        }

        glPopMatrix();
    }
}

void Renderer::drawProjectiles(const GameState& state) {
    for (const auto& p : state.projectiles) {
        glPushMatrix();
        glTranslatef(p.pos.x, p.pos.y, p.pos.z);

        if (p.isBezierMissile) {
            setMaterial(0.3f, 0.25f, 0.05f,
                        1.0f, 0.88f, 0.18f,
                        1.0f, 1.0f, 1.0f, 96.0f,
                        0.65f, 0.48f, 0.08f);
            glutSolidSphere(0.42, 12, 10);
        } else {
            float yaw = std::atan2(p.vel.x, p.vel.z) * RAD2DEG;
            glRotatef(yaw, 0.0f, 1.0f, 0.0f);
            setMaterial(0.1f, 0.3f, 0.35f,
                        0.25f, 0.96f, 1.0f,
                        1.0f, 1.0f, 1.0f, 96.0f,
                        0.20f, 0.78f, 0.95f);
            glScalef(0.18f, 0.18f, 0.85f);
            glutSolidSphere(1.0, 8, 8);
        }
        glPopMatrix();
    }
}

void Renderer::drawOrbs(const GameState& state) {
    for (const auto& o : state.orbs) {
        glPushMatrix();
        glTranslatef(o.pos.x, o.pos.y, o.pos.z);
        glRotatef(state.elapsedTime * 110.0f, 0.4f, 1.0f, 0.3f);

        if (o.type == OrbType::SHIELD_RECHARGE) {
            setMaterial(0.08f, 0.30f, 0.35f,
                        0.15f, 0.92f, 1.00f,
                        1.00f, 1.00f, 1.00f, 100.0f,
                        0.12f, 0.55f, 0.68f);
        } else {
            setMaterial(0.32f, 0.25f, 0.06f,
                        1.00f, 0.84f, 0.18f,
                        1.00f, 1.00f, 0.90f, 100.0f,
                        0.50f, 0.38f, 0.05f);
        }
        glScalef(0.62f, 0.62f, 0.62f);
        glutSolidOctahedron();
        glPopMatrix();
    }
}

void Renderer::drawBezierVisuals(const GameState& state) {
    glDisable(GL_LIGHTING);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    auto drawCubicCurveAndHull = [](const Vec3& p0, const Vec3& p1,
                                    const Vec3& p2, const Vec3& p3,
                                    float cr, float cg_, float cb) {
        // Sampled Cubic Bezier Curve
        glLineWidth(2.2f);
        glColor4f(cr, cg_, cb, 0.85f);
        glBegin(GL_LINE_STRIP);
        const int steps = 28;
        for (int i = 0; i <= steps; ++i) {
            float t = static_cast<float>(i) / static_cast<float>(steps);
            Vec3 pt = cg::evalBezierCubic(p0, p1, p2, p3, t);
            glVertex3f(pt.x, pt.y, pt.z);
        }
        glEnd();

        // Dashed Control Polygon (P0 -> P1 -> P2 -> P3)
        glLineWidth(1.0f);
        glEnable(GL_LINE_STIPPLE);
        glLineStipple(2, 0xAAAA);
        glColor4f(1.0f, 0.92f, 0.40f, 0.45f);
        glBegin(GL_LINE_STRIP);
        glVertex3f(p0.x, p0.y, p0.z);
        glVertex3f(p1.x, p1.y, p1.z);
        glVertex3f(p2.x, p2.y, p2.z);
        glVertex3f(p3.x, p3.y, p3.z);
        glEnd();
        glDisable(GL_LINE_STIPPLE);

        // Control Points P0..P3
        glPointSize(6.5f);
        glColor4f(1.0f, 0.95f, 0.25f, 0.95f);
        glBegin(GL_POINTS);
        glVertex3f(p0.x, p0.y, p0.z);
        glVertex3f(p1.x, p1.y, p1.z);
        glVertex3f(p2.x, p2.y, p2.z);
        glVertex3f(p3.x, p3.y, p3.z);
        glEnd();
    };

    for (const auto& e : state.enemies) {
        if (e.usesBezier) {
            drawCubicCurveAndHull(e.bp0, e.bp1, e.bp2, e.bp3, 1.0f, 0.32f, 0.62f);
        }
    }
    for (const auto& p : state.projectiles) {
        if (p.isBezierMissile) {
            drawCubicCurveAndHull(p.bp0, p.bp1, p.bp2, p.bp3, 1.0f, 0.88f, 0.22f);
        }
    }

    glLineWidth(1.0f);
    glDisable(GL_BLEND);
    if (state.cg.lightingEnabled) glEnable(GL_LIGHTING);
}

void Renderer::drawParticles(const GameState& state) {
    glDisable(GL_LIGHTING);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE);

    for (const auto& pt : state.particles) {
        float alpha = clampf(pt.life / pt.maxLife, 0.0f, 1.0f);
        glColor4f(pt.color.x, pt.color.y, pt.color.z, alpha);
        glPushMatrix();
        glTranslatef(pt.pos.x, pt.pos.y, pt.pos.z);
        glutSolidCube(pt.size * (0.4f + 0.6f * alpha));
        glPopMatrix();
    }

    glDisable(GL_BLEND);
    if (state.cg.lightingEnabled) glEnable(GL_LIGHTING);
}

// ============================================================================
// Secondary 2D Viewport: Tactical Radar
// Showcases:
//  - glViewport & Window-to-Viewport Transformation
//  - Midpoint Circle Scan Conversion (range rings & lock-on reticles)
//  - Bresenham / DDA Line Scan Conversion (sweep beam & trajectory lines)
//  - Cohen-Sutherland 2D Line Clipping (green inside vs red clipped-away)
//  - Scan-Line Polygon Fill (player chevron & radar sector)
// ============================================================================
void Renderer::drawTacticalRadar(const GameState& state, int winW, int winH) {
    int radarSize = std::min(230, std::min(winW, winH) / 3);
    if (radarSize < 120) return;

    int margin = 16;
    int vx = winW - radarSize - margin;
    int vy = margin;

    // Activate secondary glViewport
    glViewport(vx, vy, radarSize, radarSize);

    glMatrixMode(GL_PROJECTION);
    glPushMatrix();
    glLoadIdentity();
    gluOrtho2D(0.0, static_cast<double>(radarSize), 0.0, static_cast<double>(radarSize));

    glMatrixMode(GL_MODELVIEW);
    glPushMatrix();
    glLoadIdentity();

    // Radar background panel
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glColor4f(0.02f, 0.06f, 0.11f, 0.86f);
    glBegin(GL_QUADS);
        glVertex2i(0, 0);
        glVertex2i(radarSize, 0);
        glVertex2i(radarSize, radarSize);
        glVertex2i(0, radarSize);
    glEnd();

    // Inner Cohen-Sutherland Clipping Window inside the radar viewport
    const float clipPad = 24.0f;
    cg::ClipRect clipWin{
        clipPad, clipPad,
        static_cast<float>(radarSize) - clipPad,
        static_cast<float>(radarSize) - clipPad
    };

    // World window mapped to radar clipping viewport
    const float R = GameState::ARENA_RADIUS;
    cg::ClipRect worldWin{-R, -R, R, R};

    int cx = radarSize / 2;
    int cy = radarSize / 2;
    int maxRingR = static_cast<int>((clipWin.xmax - clipWin.xmin) * 0.5f);

    // 1. Midpoint Circle Algorithm for concentric radar range rings
    glColor3f(0.14f, 0.45f, 0.62f);
    cg::drawCircleMidpoint(cx, cy, maxRingR, 1.4f);
    glColor3f(0.10f, 0.30f, 0.44f);
    cg::drawCircleMidpoint(cx, cy, maxRingR * 2 / 3, 1.2f);
    cg::drawCircleMidpoint(cx, cy, maxRingR / 3, 1.2f);

    // 2. Scan-Line Polygon Fill: Radar threat/sweep sector wedge
    if (state.cg.showScanlineFill) {
        float sweepRad = state.radarSweepAngle * DEG2RAD;
        float wedgeLen = static_cast<float>(maxRingR) * 0.82f;
        std::vector<Vec2> wedge = {
            {static_cast<float>(cx), static_cast<float>(cy)},
            {cx + std::cos(sweepRad) * wedgeLen, cy + std::sin(sweepRad) * wedgeLen},
            {cx + std::cos(sweepRad - 0.32f) * wedgeLen, cy + std::sin(sweepRad - 0.32f) * wedgeLen}
        };
        glColor4f(0.10f, 0.65f, 0.48f, 0.30f);
        cg::drawFilledPolygonScanline(wedge);
    }

    // 3. Rotating Radar Sweep Line clipped by Cohen-Sutherland & drawn with Bresenham/DDA
    {
        float rad = state.radarSweepAngle * DEG2RAD;
        // Intentionally extends beyond clipWin so Cohen-Sutherland visibly clips it
        Vec2 p0{static_cast<float>(cx), static_cast<float>(cy)};
        Vec2 p1{cx + std::cos(rad) * (radarSize * 0.62f),
                cy + std::sin(rad) * (radarSize * 0.62f)};
        cg::ClipResult cr = cg::cohenSutherlandClip(p0, p1, clipWin);
        if (cr.accepted) {
            glColor3f(0.18f, 1.0f, 0.52f);
            drawRasterLine(state.cg.lineAlgo,
                           static_cast<int>(std::lround(cr.a.x)),
                           static_cast<int>(std::lround(cr.a.y)),
                           static_cast<int>(std::lround(cr.b.x)),
                           static_cast<int>(std::lround(cr.b.y)), 1.8f);
        }
        if (state.cg.showClippingDebug && cr.hasRejectedEnd) {
            glColor3f(1.0f, 0.25f, 0.25f);
            drawRasterLine(state.cg.lineAlgo,
                           static_cast<int>(std::lround(cr.rejEndA.x)),
                           static_cast<int>(std::lround(cr.rejEndA.y)),
                           static_cast<int>(std::lround(cr.rejEndB.x)),
                           static_cast<int>(std::lround(cr.rejEndB.y)), 1.8f);
        }
    }

    // 4. Enemy blips & extended trajectory vectors clipped via Cohen-Sutherland
    for (const auto& e : state.enemies) {
        // Flip Z so -Z (forward) is UP on the 2D radar
        Vec2 eRadar = cg::windowToViewport({e.pos.x, -e.pos.z}, worldWin, clipWin);

        // Construct an extended incoming trajectory line from outside the clip window
        Vec2 dirToCenter = Vec2{static_cast<float>(cx), static_cast<float>(cy)} - eRadar;
        float len = std::sqrt(dirToCenter.x * dirToCenter.x + dirToCenter.y * dirToCenter.y);
        if (len > 1.0f) {
            Vec2 unit{dirToCenter.x / len, dirToCenter.y / len};
            Vec2 tail = eRadar - unit * 42.0f; // extends outside clipWin!
            Vec2 head = eRadar + unit * 26.0f;
            cg::ClipResult cr = cg::cohenSutherlandClip(tail, head, clipWin);
            if (cr.accepted) {
                glColor3f(0.25f, 0.95f, 0.45f);
                drawRasterLine(state.cg.lineAlgo,
                               static_cast<int>(std::lround(cr.a.x)),
                               static_cast<int>(std::lround(cr.a.y)),
                               static_cast<int>(std::lround(cr.b.x)),
                               static_cast<int>(std::lround(cr.b.y)), 1.4f);
            }
            if (state.cg.showClippingDebug) {
                glColor3f(1.0f, 0.22f, 0.22f);
                if (cr.hasRejectedStart) {
                    drawRasterLine(state.cg.lineAlgo,
                                   static_cast<int>(std::lround(cr.rejStartA.x)),
                                   static_cast<int>(std::lround(cr.rejStartA.y)),
                                   static_cast<int>(std::lround(cr.rejStartB.x)),
                                   static_cast<int>(std::lround(cr.rejStartB.y)), 1.4f);
                }
                if (cr.hasRejectedEnd) {
                    drawRasterLine(state.cg.lineAlgo,
                                   static_cast<int>(std::lround(cr.rejEndA.x)),
                                   static_cast<int>(std::lround(cr.rejEndA.y)),
                                   static_cast<int>(std::lround(cr.rejEndB.x)),
                                   static_cast<int>(std::lround(cr.rejEndB.y)), 1.4f);
                }
            }
        }

        // Enemy blip using Midpoint Circle
        if (cg::computeOutCode(eRadar.x, eRadar.y, clipWin) == cg::OUTCODE_INSIDE) {
            if (e.type == EnemyType::RAIDER) glColor3f(1.0f, 0.30f, 0.55f);
            else if (e.type == EnemyType::CHARGER) glColor3f(1.0f, 0.58f, 0.15f);
            else glColor3f(0.90f, 0.80f, 0.55f);
            cg::drawCircleMidpoint(static_cast<int>(std::lround(eRadar.x)),
                                   static_cast<int>(std::lround(eRadar.y)), 4, 1.8f);
        }
    }

    // Central core marker
    glColor3f(0.25f, 0.92f, 1.0f);
    cg::drawCircleMidpoint(cx, cy, 5, 2.0f);

    // Player chevron filled with Scan-Line Polygon Fill
    {
        Vec2 pRadar = cg::windowToViewport({state.player.pos.x, -state.player.pos.z}, worldWin, clipWin);
        float yawRad = state.player.turretYaw * DEG2RAD;
        // World +Z maps to radar -Y, World +X maps to radar +X
        Vec2 fwd{std::sin(yawRad), -std::cos(yawRad)};
        Vec2 right{-fwd.y, fwd.x};
        std::vector<Vec2> shipTri = {
            pRadar + fwd * 8.0f,
            pRadar - fwd * 5.5f + right * 5.5f,
            pRadar - fwd * 5.5f - right * 5.5f
        };
        glColor3f(0.25f, 0.95f, 1.0f);
        if (state.cg.showScanlineFill) {
            cg::drawFilledPolygonScanline(shipTri);
        } else {
            glBegin(GL_LINE_LOOP);
            for (const auto& v : shipTri) glVertex2f(v.x, v.y);
            glEnd();
        }
    }

    // Clipping Window boundary box
    glColor3f(0.25f, 0.85f, 1.0f);
    glLineWidth(1.5f);
    glBegin(GL_LINE_LOOP);
        glVertex2f(clipWin.xmin, clipWin.ymin);
        glVertex2f(clipWin.xmax, clipWin.ymin);
        glVertex2f(clipWin.xmax, clipWin.ymax);
        glVertex2f(clipWin.xmin, clipWin.ymax);
    glEnd();

    // Outer radar frame
    glColor3f(0.20f, 0.48f, 0.68f);
    glBegin(GL_LINE_LOOP);
        glVertex2i(1, 1);
        glVertex2i(radarSize - 1, 1);
        glVertex2i(radarSize - 1, radarSize - 1);
        glVertex2i(1, radarSize - 1);
    glEnd();
    glLineWidth(1.0f);

    // Radar header caption
    glColor3f(0.75f, 0.95f, 1.0f);
    std::string algoLabel = (state.cg.lineAlgo == LineAlgorithm::BRESENHAM) ? "BRESENHAM" : "DDA";
    drawText(8.0f, static_cast<float>(radarSize - 14),
             "RADAR [" + algoLabel + " | CS-CLIP]", GLUT_BITMAP_HELVETICA_10);
    if (state.cg.showClippingDebug) {
        glColor3f(0.35f, 1.0f, 0.55f);
        drawText(8.0f, 8.0f, "GRN:Clipped", GLUT_BITMAP_HELVETICA_10);
        glColor3f(1.0f, 0.35f, 0.35f);
        drawText(84.0f, 8.0f, "RED:Rejected", GLUT_BITMAP_HELVETICA_10);
    }

    glDisable(GL_BLEND);

    glPopMatrix();
    glMatrixMode(GL_PROJECTION);
    glPopMatrix();
    glMatrixMode(GL_MODELVIEW);
    glViewport(0, 0, winW, winH);
}

void Renderer::drawHUD(const GameState& state, int winW, int winH) {
    glViewport(0, 0, winW, winH);
    glMatrixMode(GL_PROJECTION);
    glPushMatrix();
    glLoadIdentity();
    gluOrtho2D(0.0, static_cast<double>(winW), 0.0, static_cast<double>(winH));
    glMatrixMode(GL_MODELVIEW);
    glPushMatrix();
    glLoadIdentity();

    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    // Top-left status card
    glColor4f(0.02f, 0.05f, 0.10f, 0.72f);
    glBegin(GL_QUADS);
        glVertex2f(14.0f, winH - 134.0f);
        glVertex2f(292.0f, winH - 134.0f);
        glVertex2f(292.0f, winH - 14.0f);
        glVertex2f(14.0f, winH - 14.0f);
    glEnd();

    glColor3f(0.30f, 0.92f, 1.0f);
    char buf[128];
    std::snprintf(buf, sizeof(buf), "SCORE: %d   (HI: %d)", state.score, state.highScore);
    drawText(24.0f, winH - 34.0f, buf, GLUT_BITMAP_HELVETICA_18);

    glColor3f(0.90f, 0.95f, 1.0f);
    std::snprintf(buf, sizeof(buf), "WAVE %d  |  COMBO x%d  |  LEFT: %d",
                  state.wave, state.combo,
                  std::max(0, state.enemiesRequiredForWave - state.enemiesDefeatedInWave));
    drawText(24.0f, winH - 56.0f, buf, GLUT_BITMAP_HELVETICA_12);

    // Core HP Bar
    glColor3f(0.75f, 0.92f, 1.0f);
    drawText(24.0f, winH - 76.0f, "CORE", GLUT_BITMAP_HELVETICA_12);
    drawBar(82.0f, winH - 79.0f, 195.0f, 12.0f, state.coreHp / state.coreMaxHp,
            0.20f, 0.88f, 1.0f);

    // Ship Shield Bar
    glColor3f(0.75f, 1.0f, 0.85f);
    drawText(24.0f, winH - 98.0f, "SHIELD", GLUT_BITMAP_HELVETICA_12);
    drawBar(82.0f, winH - 101.0f, 195.0f, 12.0f, state.player.shield / state.player.maxShield,
            0.25f, 0.95f, 0.55f);

    // Bezier Missile Bar
    float missileFrac = 1.0f - clampf(state.player.missileCooldown / 2.4f, 0.0f, 1.0f);
    glColor3f(1.0f, 0.90f, 0.45f);
    drawText(24.0f, winH - 120.0f, "MISSILE", GLUT_BITMAP_HELVETICA_12);
    drawBar(82.0f, winH - 123.0f, 195.0f, 12.0f, missileFrac,
            1.0f, 0.80f, 0.20f);

    // Top-right quick hints
    glColor4f(0.02f, 0.05f, 0.10f, 0.65f);
    glBegin(GL_QUADS);
        glVertex2f(winW - 260.0f, winH - 52.0f);
        glVertex2f(winW - 14.0f,  winH - 52.0f);
        glVertex2f(winW - 14.0f,  winH - 14.0f);
        glVertex2f(winW - 260.0f, winH - 14.0f);
    glEnd();
    glColor3f(0.80f, 0.92f, 1.0f);
    drawText(winW - 250.0f, winH - 31.0f, "[H] CG Topics & Controls", GLUT_BITMAP_HELVETICA_12);
    drawText(winW - 250.0f, winH - 46.0f, "[Right-Click] VTU CG Menu", GLUT_BITMAP_HELVETICA_12);

    // Bottom-left VTU Computer Graphics Live Inspector Strip
    glColor4f(0.02f, 0.05f, 0.10f, 0.74f);
    glBegin(GL_QUADS);
        glVertex2f(14.0f, 14.0f);
        glVertex2f(545.0f, 14.0f);
        glVertex2f(545.0f, 66.0f);
        glVertex2f(14.0f, 66.0f);
    glEnd();

    std::string camName = (state.cg.cameraMode == CameraMode::CHASE_PERSPECTIVE)
                              ? "PERSP-CHASE"
                              : (state.cg.cameraMode == CameraMode::ORBIT_PERSPECTIVE
                                     ? "PERSP-ORBIT"
                                     : "ORTHO-TOP");
    std::string lineName = (state.cg.lineAlgo == LineAlgorithm::BRESENHAM) ? "BRESENHAM" : "DDA";

    std::ostringstream row1, row2;
    row1 << "[V]Cam:" << camName
         << "  [G]Shade:" << (state.cg.smoothShading ? "GOURAUD" : "FLAT")
         << "  [Z]ZBuf:" << (state.cg.depthTestEnabled ? "ON" : "OFF")
         << "  [F]Cull:" << (state.cg.backfaceCulling ? "ON" : "OFF")
         << "  [M]Wire:" << (state.cg.wireframeMode ? "ON" : "OFF");

    row2 << "[L]Line:" << lineName
         << "  [B]Bezier:" << (state.cg.showBezierPaths ? "ON" : "OFF")
         << "  [C]ClipDbg:" << (state.cg.showClippingDebug ? "ON" : "OFF")
         << "  [7/8/9]Light:"
         << (state.cg.lightAmbient ? "A" : "-")
         << (state.cg.lightDiffuse ? "D" : "-")
         << (state.cg.lightSpecular ? "S" : "-");

    glColor3f(0.45f, 0.92f, 1.0f);
    drawText(22.0f, 46.0f, row1.str(), GLUT_BITMAP_HELVETICA_12);
    glColor3f(0.65f, 0.95f, 0.72f);
    drawText(22.0f, 24.0f, row2.str(), GLUT_BITMAP_HELVETICA_12);

    // Center event banner
    if (state.bannerTimer > 0.0f && state.phase == GamePhase::PLAYING) {
        float bx = winW * 0.5f - static_cast<float>(state.bannerText.size()) * 4.8f;
        glColor3f(1.0f, 0.90f, 0.30f);
        drawText(bx, winH - 72.0f, state.bannerText, GLUT_BITMAP_HELVETICA_18);
    }

    glDisable(GL_BLEND);

    glPopMatrix();
    glMatrixMode(GL_PROJECTION);
    glPopMatrix();
    glMatrixMode(GL_MODELVIEW);
}

void Renderer::drawTitleOverlay(const GameState& state, int winW, int winH) {
    glMatrixMode(GL_PROJECTION);
    glPushMatrix();
    glLoadIdentity();
    gluOrtho2D(0.0, static_cast<double>(winW), 0.0, static_cast<double>(winH));
    glMatrixMode(GL_MODELVIEW);
    glPushMatrix();
    glLoadIdentity();

    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    float cx = winW * 0.5f;
    float cy = winH * 0.52f;
    float bw = 540.0f;
    float bh = 300.0f;

    glColor4f(0.02f, 0.05f, 0.12f, 0.86f);
    glBegin(GL_QUADS);
        glVertex2f(cx - bw * 0.5f, cy - bh * 0.5f);
        glVertex2f(cx + bw * 0.5f, cy - bh * 0.5f);
        glVertex2f(cx + bw * 0.5f, cy + bh * 0.5f);
        glVertex2f(cx - bw * 0.5f, cy + bh * 0.5f);
    glEnd();

    glColor3f(0.25f, 0.85f, 1.0f);
    glLineWidth(2.0f);
    glBegin(GL_LINE_LOOP);
        glVertex2f(cx - bw * 0.5f, cy - bh * 0.5f);
        glVertex2f(cx + bw * 0.5f, cy - bh * 0.5f);
        glVertex2f(cx + bw * 0.5f, cy + bh * 0.5f);
        glVertex2f(cx - bw * 0.5f, cy + bh * 0.5f);
    glEnd();
    glLineWidth(1.0f);

    glColor3f(0.30f, 0.95f, 1.0f);
    drawText(cx - 108.0f, cy + 102.0f, "ASTROGUARD 3D", GLUT_BITMAP_TIMES_ROMAN_24);

    glColor3f(0.85f, 0.92f, 1.0f);
    drawText(cx - 185.0f, cy + 72.0f, "VTU 5th-Sem Computer Graphics Interactive GLUT Game", GLUT_BITMAP_HELVETICA_12);

    glColor3f(0.70f, 0.95f, 0.78f);
    drawText(cx - 225.0f, cy + 32.0f, "MOVE: WASD / Arrows    |  AIM & SHOOT: Mouse / Space", GLUT_BITMAP_HELVETICA_12);
    drawText(cx - 225.0f, cy + 10.0f, "BEZIER MISSILE: [E]    |  SHEAR SHIELD BOOST: [Q]", GLUT_BITMAP_HELVETICA_12);
    drawText(cx - 225.0f, cy - 12.0f, "RIGHT-CLICK: Live VTU CG Syllabus Showcase Menu", GLUT_BITMAP_HELVETICA_12);

    glColor3f(0.75f, 0.82f, 0.95f);
    drawText(cx - 225.0f, cy - 46.0f, "Live CG Demos: Bresenham/DDA, Midpoint Circle, Scanline Fill,", GLUT_BITMAP_HELVETICA_12);
    drawText(cx - 225.0f, cy - 66.0f, "Cohen-Sutherland Clipping, Window-to-Viewport, 3D Transforms,", GLUT_BITMAP_HELVETICA_12);
    drawText(cx - 225.0f, cy - 86.0f, "Persp/Ortho Projection, Z-Buffer, Culling, Phong, Cubic Bezier", GLUT_BITMAP_HELVETICA_12);

    float pulse = 0.65f + 0.35f * std::sin(state.elapsedTime * 5.0f);
    glColor3f(1.0f * pulse, 0.92f * pulse, 0.25f * pulse);
    drawText(cx - 132.0f, cy - 126.0f, "PRESS [ENTER] OR [SPACE] TO LAUNCH", GLUT_BITMAP_HELVETICA_18);

    glDisable(GL_BLEND);
    glPopMatrix();
    glMatrixMode(GL_PROJECTION);
    glPopMatrix();
    glMatrixMode(GL_MODELVIEW);
}

void Renderer::drawPauseOverlay(int winW, int winH) {
    glMatrixMode(GL_PROJECTION);
    glPushMatrix();
    glLoadIdentity();
    gluOrtho2D(0.0, static_cast<double>(winW), 0.0, static_cast<double>(winH));
    glMatrixMode(GL_MODELVIEW);
    glPushMatrix();
    glLoadIdentity();

    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    float cx = winW * 0.5f, cy = winH * 0.5f;
    glColor4f(0.02f, 0.04f, 0.09f, 0.80f);
    glBegin(GL_QUADS);
        glVertex2f(cx - 180.0f, cy - 75.0f);
        glVertex2f(cx + 180.0f, cy - 75.0f);
        glVertex2f(cx + 180.0f, cy + 75.0f);
        glVertex2f(cx - 180.0f, cy + 75.0f);
    glEnd();

    glColor3f(1.0f, 0.88f, 0.25f);
    drawText(cx - 52.0f, cy + 25.0f, "PAUSED", GLUT_BITMAP_TIMES_ROMAN_24);
    glColor3f(0.85f, 0.92f, 1.0f);
    drawText(cx - 115.0f, cy - 10.0f, "[P] Resume   |   [R] Restart", GLUT_BITMAP_HELVETICA_12);
    drawText(cx - 125.0f, cy - 34.0f, "Right-Click to toggle CG modes", GLUT_BITMAP_HELVETICA_12);

    glDisable(GL_BLEND);
    glPopMatrix();
    glMatrixMode(GL_PROJECTION);
    glPopMatrix();
    glMatrixMode(GL_MODELVIEW);
}

void Renderer::drawGameOverOverlay(const GameState& state, int winW, int winH) {
    glMatrixMode(GL_PROJECTION);
    glPushMatrix();
    glLoadIdentity();
    gluOrtho2D(0.0, static_cast<double>(winW), 0.0, static_cast<double>(winH));
    glMatrixMode(GL_MODELVIEW);
    glPushMatrix();
    glLoadIdentity();

    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    float cx = winW * 0.5f, cy = winH * 0.52f;
    glColor4f(0.08f, 0.02f, 0.04f, 0.88f);
    glBegin(GL_QUADS);
        glVertex2f(cx - 210.0f, cy - 105.0f);
        glVertex2f(cx + 210.0f, cy - 105.0f);
        glVertex2f(cx + 210.0f, cy + 105.0f);
        glVertex2f(cx - 210.0f, cy + 105.0f);
    glEnd();

    glColor3f(1.0f, 0.30f, 0.32f);
    drawText(cx - 80.0f, cy + 52.0f, "CORE BREACHED", GLUT_BITMAP_TIMES_ROMAN_24);

    char buf[128];
    glColor3f(0.95f, 0.95f, 1.0f);
    std::snprintf(buf, sizeof(buf), "FINAL SCORE: %d   |   WAVE REACHED: %d", state.score, state.wave);
    drawText(cx - 145.0f, cy + 10.0f, buf, GLUT_BITMAP_HELVETICA_18);

    std::snprintf(buf, sizeof(buf), "HIGH SCORE: %d", state.highScore);
    glColor3f(0.35f, 0.95f, 1.0f);
    drawText(cx - 60.0f, cy - 22.0f, buf, GLUT_BITMAP_HELVETICA_12);

    glColor3f(1.0f, 0.90f, 0.30f);
    drawText(cx - 125.0f, cy - 66.0f, "PRESS [R] OR [ENTER] TO PLAY AGAIN", GLUT_BITMAP_HELVETICA_12);

    glDisable(GL_BLEND);
    glPopMatrix();
    glMatrixMode(GL_PROJECTION);
    glPopMatrix();
    glMatrixMode(GL_MODELVIEW);
}

void Renderer::drawHelpOverlay(const GameState& state, int winW, int winH) {
    (void)state;
    glMatrixMode(GL_PROJECTION);
    glPushMatrix();
    glLoadIdentity();
    gluOrtho2D(0.0, static_cast<double>(winW), 0.0, static_cast<double>(winH));
    glMatrixMode(GL_MODELVIEW);
    glPushMatrix();
    glLoadIdentity();

    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    float cx = winW * 0.5f, cy = winH * 0.52f;
    float bw = 560.0f, bh = 330.0f;

    glColor4f(0.02f, 0.05f, 0.11f, 0.92f);
    glBegin(GL_QUADS);
        glVertex2f(cx - bw * 0.5f, cy - bh * 0.5f);
        glVertex2f(cx + bw * 0.5f, cy - bh * 0.5f);
        glVertex2f(cx + bw * 0.5f, cy + bh * 0.5f);
        glVertex2f(cx - bw * 0.5f, cy + bh * 0.5f);
    glEnd();

    glColor3f(0.30f, 0.90f, 1.0f);
    drawText(cx - 190.0f, cy + 134.0f, "VTU 5th-Sem Computer Graphics Live Controls", GLUT_BITMAP_HELVETICA_18);

    const char* lines[] = {
        "[WASD / Arrows]  Pilot Starfighter     [Mouse / Space]  Aim & Fire Plasma",
        "[E]  Launch Cubic Bezier Homing Missile   [Q]  Turbo + 3D Shear Shield",
        "[V]  Cycle Projection: Perspective Chase / Persp Orbit / Ortho Top-Down",
        "[L]  Toggle Radar Line Scan Conversion: Bresenham vs. DDA (GL_POINTS)",
        "[C]  Toggle Cohen-Sutherland Clipping Debug (Green=Clipped, Red=Rejected)",
        "[K]  Toggle Scan-Line Polygon Fill on Tactical Radar",
        "[B]  Toggle Cubic Bezier Curves, Control Points & Control Polygons",
        "[G]  Toggle Shading Model: Gouraud (GL_SMOOTH) vs. Flat (GL_FLAT)",
        "[Z]  Toggle Hidden Surface Removal: Z-Buffer Depth Test",
        "[F]  Toggle Back-Face Culling    [M]  Toggle Wireframe / Solid Mode",
        "[T]  Toggle 3D Reflection & Shear Matrix Effects",
        "[7/8/9]  Toggle Phong Ambient / Diffuse / Specular Light Components",
        "[P] Pause   [R] Restart   [Right-Click] GLUT Menu   [H] Close Help"
    };

    float y = cy + 102.0f;
    glColor3f(0.86f, 0.94f, 1.0f);
    for (const char* line : lines) {
        drawText(cx - bw * 0.5f + 22.0f, y, line, GLUT_BITMAP_HELVETICA_12);
        y -= 20.0f;
    }

    glDisable(GL_BLEND);
    glPopMatrix();
    glMatrixMode(GL_PROJECTION);
    glPopMatrix();
    glMatrixMode(GL_MODELVIEW);
}

void Renderer::drawText(float x, float y, const std::string& text, void* font) {
    if (!font) font = GLUT_BITMAP_HELVETICA_12;
    glRasterPos2f(x, y);
    for (char c : text) {
        glutBitmapCharacter(font, c);
    }
}

void Renderer::drawBar(float x, float y, float w, float h, float frac,
                       float r, float g, float b) {
    frac = clampf(frac, 0.0f, 1.0f);
    glColor4f(0.12f, 0.16f, 0.24f, 0.90f);
    glBegin(GL_QUADS);
        glVertex2f(x, y);
        glVertex2f(x + w, y);
        glVertex2f(x + w, y + h);
        glVertex2f(x, y + h);
    glEnd();

    glColor4f(r, g, b, 0.95f);
    glBegin(GL_QUADS);
        glVertex2f(x + 1.0f, y + 1.0f);
        glVertex2f(x + 1.0f + (w - 2.0f) * frac, y + 1.0f);
        glVertex2f(x + 1.0f + (w - 2.0f) * frac, y + h - 1.0f);
        glVertex2f(x + 1.0f, y + h - 1.0f);
    glEnd();
}
