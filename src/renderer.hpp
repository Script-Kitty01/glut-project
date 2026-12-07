#ifndef RENDERER_HPP
#define RENDERER_HPP

#include "game_state.hpp"

class Renderer {
public:
    void render(const GameState& state, int winW, int winH);

    // Projects a 2D window mouse coordinate onto the y = 1.6f arena plane
    bool screenToArenaPlane(int mouseX, int mouseY, int winW, int winH,
                            const GameState& state, Vec3& outWorld);

private:
    void applyCameraAndProjection(const GameState& state, int winW, int winH);
    void configureLighting(const GameState& state);

    void drawStarfield(const GameState& state);
    void drawArenaFloor(const GameState& state);
    void drawEnergyCore(const GameState& state);
    void drawCoreRings(float t);
    void drawPlayer(const GameState& state);
    void drawEnemies(const GameState& state);
    void drawProjectiles(const GameState& state);
    void drawOrbs(const GameState& state);
    void drawParticles(const GameState& state);
    void drawBezierVisuals(const GameState& state);

    void drawHUD(const GameState& state, int winW, int winH);
    void drawTacticalRadar(const GameState& state, int winW, int winH);
    void drawTitleOverlay(const GameState& state, int winW, int winH);
    void drawPauseOverlay(int winW, int winH);
    void drawGameOverOverlay(const GameState& state, int winW, int winH);
    void drawHelpOverlay(const GameState& state, int winW, int winH);

    void drawText(float x, float y, const std::string& text, void* font = nullptr);
    void drawBar(float x, float y, float w, float h, float frac,
                 float r, float g, float b);
};

#endif // RENDERER_HPP
