#ifndef GAME_STATE_HPP
#define GAME_STATE_HPP

#include "math_types.hpp"
#include <vector>
#include <string>

enum class GamePhase {
    TITLE,
    PLAYING,
    PAUSED,
    GAME_OVER
};

enum class CameraMode {
    CHASE_PERSPECTIVE = 0,
    ORBIT_PERSPECTIVE = 1,
    ORTHO_TOPDOWN     = 2
};

enum class LineAlgorithm {
    BRESENHAM = 0,
    DDA       = 1
};

enum class EnemyType {
    RAIDER,   // Follows a cubic Bezier curve toward the core
    ASTEROID, // Tumbling faceted rock (great for flat vs Gouraud & culling demo)
    CHARGER   // Heavy hierarchical multi-ring drone
};

enum class OrbType {
    SHIELD_RECHARGE,
    CORE_REPAIR
};

// Live toggleable VTU 5th-Sem Computer Graphics demonstration flags
struct CGConfig {
    CameraMode    cameraMode             = CameraMode::CHASE_PERSPECTIVE;
    LineAlgorithm lineAlgo               = LineAlgorithm::BRESENHAM;
    bool          depthTestEnabled       = true;   // Z-Buffer HSR
    bool          backfaceCulling        = true;   // Back-Face Culling
    bool          wireframeMode          = false;  // Solid vs Wireframe
    bool          smoothShading          = true;   // Gouraud (GL_SMOOTH) vs Flat (GL_FLAT)
    bool          lightingEnabled        = true;   // Phong illumination on/off
    bool          lightAmbient           = true;   // Ambient component
    bool          lightDiffuse           = true;   // Diffuse component
    bool          lightSpecular          = true;   // Specular component
    bool          showBezierPaths        = true;   // Cubic Bezier curves & control polygons
    bool          showClippingDebug      = true;   // Cohen-Sutherland clipped vs rejected lines
    bool          showScanlineFill       = true;   // Custom scan-line polygon fill on radar
    bool          showReflectionAndShear = true;   // 3D reflection + custom shear matrix
    bool          showRadar              = true;   // Secondary glViewport tactical minimap
    bool          showHelpOverlay        = false;  // Keybind & syllabus legend
};

struct Player {
    Vec3  pos{0.0f, 1.6f, 11.0f};
    Vec3  vel{0.0f, 0.0f, 0.0f};
    float hullYaw       = 180.0f; // degrees, 0 = +Z, 180 = -Z
    float turretYaw     = 180.0f;
    float bankRoll      = 0.0f;
    float pitchTilt     = 0.0f;
    float turbineSpin   = 0.0f;
    float shield        = 100.0f;
    float maxShield     = 100.0f;
    float fireCooldown  = 0.0f;
    float missileCooldown = 0.0f;
    float boostTimer    = 0.0f;
    float hitFlashTimer = 0.0f;
    float shearPhase    = 0.0f;
};

struct Enemy {
    int       id = 0;
    EnemyType type = EnemyType::RAIDER;
    Vec3      pos;
    Vec3      vel;
    float     radius = 1.2f;
    int       hp = 2;
    int       maxHp = 2;
    int       scoreValue = 100;
    float     yaw = 0.0f;
    float     spinAngle = 0.0f;
    float     hitFlash = 0.0f;

    // Cubic Bezier flight path (used by RAIDER enemies)
    bool      usesBezier = false;
    Vec3      bp0, bp1, bp2, bp3;
    float     bezierT = 0.0f;
    float     bezierSpeed = 0.12f;
};

struct Projectile {
    Vec3  pos;
    Vec3  vel;
    float life = 2.0f;
    float radius = 0.35f;
    int   damage = 1;

    // Homing missile using a live Cubic Bezier curve
    bool  isBezierMissile = false;
    int   targetEnemyId = -1;
    Vec3  bp0, bp1, bp2, bp3;
    float bezierT = 0.0f;
    float bezierSpeed = 1.45f;
};

struct PowerOrb {
    Vec3    pos;
    OrbType type = OrbType::SHIELD_RECHARGE;
    float   life = 12.0f;
    float   bobPhase = 0.0f;
};

struct Particle {
    Vec3  pos;
    Vec3  vel;
    Vec3  color;
    float size = 0.25f;
    float life = 0.6f;
    float maxLife = 0.6f;
};

struct Star {
    Vec3  pos;
    float brightness;
    float size;
};

struct InputState {
    bool moveForward  = false;
    bool moveBackward = false;
    bool moveLeft     = false;
    bool moveRight    = false;
    bool fireHeld     = false;
    bool boostHeld    = false;

    bool hasMouseAim  = false;
    Vec3 mouseAimWorld{0.0f, 1.6f, 0.0f};
    bool orbitDragging = false;
    int  lastMouseX = 0;
    int  lastMouseY = 0;
};

struct GameState {
    static constexpr float ARENA_RADIUS = 30.0f;
    static constexpr float CORE_RADIUS  = 2.6f;

    GamePhase phase = GamePhase::TITLE;
    CGConfig  cg;
    InputState input;

    Player player;
    float  coreHp     = 100.0f;
    float  coreMaxHp  = 100.0f;
    float  coreHitFlash = 0.0f;

    int    score      = 0;
    int    highScore  = 0;
    int    wave       = 1;
    int    enemiesDefeatedInWave = 0;
    int    enemiesRequiredForWave = 6;
    int    combo      = 1;
    float  comboTimer = 0.0f;

    float  elapsedTime = 0.0f;
    float  spawnTimer  = 1.0f;
    float  radarSweepAngle = 0.0f;
    float  bannerTimer = 0.0f;
    std::string bannerText;

    // Orbit camera parameters
    float  orbitYaw   = 35.0f;
    float  orbitPitch = 34.0f;
    float  orbitDist  = 46.0f;

    int    nextEnemyId = 1;

    std::vector<Enemy>      enemies;
    std::vector<Projectile> projectiles;
    std::vector<PowerOrb>   orbs;
    std::vector<Particle>   particles;
    std::vector<Star>       stars;

    void init();
    void startNewGame();
    void update(float dt);
    void firePrimary();
    void fireBezierMissile();
    void triggerBoost();
    void setBanner(const std::string& text, float duration = 2.2f);

private:
    void initStarfield();
    void spawnEnemy();
    void spawnExplosion(const Vec3& pos, const Vec3& color, int count, float speedScale = 1.0f);
    void updatePlayer(float dt);
    void updateEnemies(float dt);
    void updateProjectiles(float dt);
    void updateOrbs(float dt);
    void updateParticles(float dt);
    void handleCollisions();
};

#endif // GAME_STATE_HPP
