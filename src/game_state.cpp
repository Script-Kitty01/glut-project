#include "game_state.hpp"
#include "cg_algorithms.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace {

float randRange(float lo, float hi) {
    float r = static_cast<float>(std::rand()) / static_cast<float>(RAND_MAX);
    return lo + r * (hi - lo);
}

float normalizeAngleDeg(float deg) {
    while (deg > 180.0f) deg -= 360.0f;
    while (deg < -180.0f) deg += 360.0f;
    return deg;
}

float lerpAngleDeg(float current, float target, float factor) {
    float diff = normalizeAngleDeg(target - current);
    return current + diff * clampf(factor, 0.0f, 1.0f);
}

} // namespace

void GameState::init() {
    std::srand(42);
    initStarfield();
    startNewGame();
    phase = GamePhase::TITLE;
    // Populate a few ambient showcase enemies on the title screen so the
    // background looks alive immediately (with Bezier paths visible).
    for (int i = 0; i < 4; ++i) {
        spawnEnemy();
    }
}

void GameState::initStarfield() {
    stars.clear();
    stars.reserve(240);
    for (int i = 0; i < 240; ++i) {
        float theta = randRange(0.0f, 2.0f * PI_F);
        float phi   = randRange(-0.35f * PI_F, 0.45f * PI_F);
        float dist  = randRange(75.0f, 130.0f);
        Star s;
        s.pos = {
            dist * std::cos(phi) * std::cos(theta),
            dist * std::sin(phi) + 12.0f,
            dist * std::cos(phi) * std::sin(theta)
        };
        s.brightness = randRange(0.45f, 1.0f);
        s.size = randRange(1.2f, 2.8f);
        stars.push_back(s);
    }
}

void GameState::startNewGame() {
    phase = GamePhase::PLAYING;
    player = Player{};
    coreHp = coreMaxHp;
    coreHitFlash = 0.0f;

    score = 0;
    wave = 1;
    enemiesDefeatedInWave = 0;
    enemiesRequiredForWave = 6;
    combo = 1;
    comboTimer = 0.0f;
    spawnTimer = 0.8f;

    enemies.clear();
    projectiles.clear();
    orbs.clear();
    particles.clear();

    setBanner("WAVE 1 - DEFEND THE CORE", 2.5f);
}

void GameState::setBanner(const std::string& text, float duration) {
    bannerText = text;
    bannerTimer = duration;
}

void GameState::update(float dt) {
    dt = clampf(dt, 0.001f, 0.05f);
    elapsedTime += dt;
    radarSweepAngle = std::fmod(radarSweepAngle + 115.0f * dt, 360.0f);
    if (bannerTimer > 0.0f) bannerTimer = std::max(0.0f, bannerTimer - dt);

    if (phase == GamePhase::TITLE) {
        // Gentle scenic demo motion in the background
        orbitYaw = std::fmod(orbitYaw + 10.0f * dt, 360.0f);
        player.turbineSpin += 360.0f * dt;
        player.pos = {
            std::cos(elapsedTime * 0.55f) * 11.5f,
            1.6f + std::sin(elapsedTime * 2.4f) * 0.25f,
            std::sin(elapsedTime * 0.55f) * 11.5f
        };
        player.hullYaw = std::atan2(-std::sin(elapsedTime * 0.55f), std::cos(elapsedTime * 0.55f)) * RAD2DEG;
        player.turretYaw = player.hullYaw;
        for (auto& e : enemies) {
            e.spinAngle += 90.0f * dt;
            if (e.usesBezier) {
                e.bezierT += e.bezierSpeed * dt;
                if (e.bezierT > 1.0f) e.bezierT = 0.0f;
                e.pos = cg::evalBezierCubic(e.bp0, e.bp1, e.bp2, e.bp3, e.bezierT);
                Vec3 tan = cg::evalBezierCubicTangent(e.bp0, e.bp1, e.bp2, e.bp3, e.bezierT);
                if (tan.lengthSq() > 1e-4f) {
                    e.yaw = std::atan2(tan.x, tan.z) * RAD2DEG;
                }
            }
        }
        return;
    }

    if (phase != GamePhase::PLAYING) {
        updateParticles(dt);
        return;
    }

    if (comboTimer > 0.0f) {
        comboTimer -= dt;
        if (comboTimer <= 0.0f) {
            combo = 1;
        }
    }
    if (coreHitFlash > 0.0f) coreHitFlash = std::max(0.0f, coreHitFlash - dt * 2.5f);

    updatePlayer(dt);

    // Spawn logic scaled by wave
    spawnTimer -= dt;
    int maxSimultaneous = std::min(12, 4 + wave * 2);
    if (spawnTimer <= 0.0f && static_cast<int>(enemies.size()) < maxSimultaneous) {
        spawnEnemy();
        spawnTimer = std::max(0.55f, 2.0f - wave * 0.16f);
    }

    updateEnemies(dt);
    updateProjectiles(dt);
    updateOrbs(dt);
    handleCollisions();
    updateParticles(dt);

    // Wave progression
    if (enemiesDefeatedInWave >= enemiesRequiredForWave) {
        ++wave;
        enemiesDefeatedInWave = 0;
        enemiesRequiredForWave = 5 + wave * 3;
        coreHp = std::min(coreMaxHp, coreHp + 10.0f);
        player.shield = std::min(player.maxShield, player.shield + 20.0f);
        setBanner("WAVE " + std::to_string(wave) + " INCOMING!", 2.6f);
    }

    // Lose conditions
    if (coreHp <= 0.0f || player.shield <= 0.0f) {
        coreHp = std::max(0.0f, coreHp);
        player.shield = std::max(0.0f, player.shield);
        if (score > highScore) highScore = score;
        spawnExplosion(coreHp <= 0.0f ? Vec3{0.0f, 1.5f, 0.0f} : player.pos,
                       {1.0f, 0.45f, 0.15f}, 45, 1.8f);
        phase = GamePhase::GAME_OVER;
    }
}

void GameState::updatePlayer(float dt) {
    player.turbineSpin = std::fmod(player.turbineSpin + (player.boostTimer > 0.0f ? 900.0f : 420.0f) * dt, 360.0f);
    if (player.fireCooldown > 0.0f) player.fireCooldown = std::max(0.0f, player.fireCooldown - dt);
    if (player.missileCooldown > 0.0f) player.missileCooldown = std::max(0.0f, player.missileCooldown - dt);
    if (player.hitFlashTimer > 0.0f) player.hitFlashTimer = std::max(0.0f, player.hitFlashTimer - dt * 2.5f);
    if (player.boostTimer > 0.0f) {
        player.boostTimer = std::max(0.0f, player.boostTimer - dt);
        player.shearPhase += dt * 16.0f;
    } else {
        player.shearPhase += dt * 3.0f;
    }

    // Passive slight shield regeneration
    player.shield = std::min(player.maxShield, player.shield + 1.2f * dt);

    // Compute camera-aligned movement axes on XZ plane
    Vec3 forwardAxis{0.0f, 0.0f, -1.0f};
    Vec3 rightAxis{1.0f, 0.0f, 0.0f};
    if (cg.cameraMode == CameraMode::ORBIT_PERSPECTIVE) {
        float rad = orbitYaw * DEG2RAD;
        // Camera sits at (+sin, +cos), looking toward origin -> forward is (-sin, -cos)
        forwardAxis = {-std::sin(rad), 0.0f, -std::cos(rad)};
        rightAxis   = { std::cos(rad), 0.0f, -std::sin(rad)};
    }

    Vec3 moveDir{0.0f, 0.0f, 0.0f};
    if (input.moveForward)  moveDir += forwardAxis;
    if (input.moveBackward) moveDir -= forwardAxis;
    if (input.moveRight)    moveDir += rightAxis;
    if (input.moveLeft)     moveDir -= rightAxis;

    float maxSpeed = (player.boostTimer > 0.0f) ? 26.0f : 16.5f;
    if (moveDir.lengthSq() > 1e-4f) {
        moveDir = moveDir.normalized();
        Vec3 targetVel = moveDir * maxSpeed;
        player.vel = lerp(player.vel, targetVel, clampf(dt * 10.0f, 0.0f, 1.0f));

        float desiredYaw = std::atan2(moveDir.x, moveDir.z) * RAD2DEG;
        player.hullYaw = lerpAngleDeg(player.hullYaw, desiredYaw, dt * 10.0f);
    } else {
        player.vel = lerp(player.vel, {0.0f, 0.0f, 0.0f}, clampf(dt * 8.0f, 0.0f, 1.0f));
    }

    player.pos += player.vel * dt;
    player.pos.y = 1.6f + std::sin(elapsedTime * 3.2f) * 0.16f;

    // Keep player inside the circular arena and outside the central core
    float radialDist = std::sqrt(player.pos.x * player.pos.x + player.pos.z * player.pos.z);
    if (radialDist > ARENA_RADIUS - 1.8f) {
        float scale = (ARENA_RADIUS - 1.8f) / radialDist;
        player.pos.x *= scale;
        player.pos.z *= scale;
    }
    float minCoreDist = CORE_RADIUS + 1.8f;
    if (radialDist < minCoreDist && radialDist > 1e-4f) {
        float scale = minCoreDist / radialDist;
        player.pos.x *= scale;
        player.pos.z *= scale;
    }

    // Visual banking roll & pitch based on lateral/forward speed
    float hullRad = player.hullYaw * DEG2RAD;
    Vec3 shipFwd{std::sin(hullRad), 0.0f, std::cos(hullRad)};
    Vec3 shipRight{std::cos(hullRad), 0.0f, -std::sin(hullRad)};
    float sideSpeed = dot(player.vel, shipRight);
    float fwdSpeed  = dot(player.vel, shipFwd);
    player.bankRoll  = lerp({player.bankRoll, 0, 0}, {clampf(-sideSpeed * 2.2f, -28.0f, 28.0f), 0, 0}, dt * 8.0f).x;
    player.pitchTilt = lerp({player.pitchTilt, 0, 0}, {clampf(fwdSpeed * 0.6f, -12.0f, 12.0f), 0, 0}, dt * 8.0f).x;

    // Independent hierarchical turret aiming
    if (input.hasMouseAim) {
        Vec3 aimVec = input.mouseAimWorld - player.pos;
        aimVec.y = 0.0f;
        if (aimVec.lengthSq() > 0.25f) {
            float targetTurretYaw = std::atan2(aimVec.x, aimVec.z) * RAD2DEG;
            player.turretYaw = lerpAngleDeg(player.turretYaw, targetTurretYaw, dt * 18.0f);
        }
    } else {
        // Auto-aim turret toward nearest enemy if keyboard-only
        float bestDistSq = 1e9f;
        const Enemy* nearest = nullptr;
        for (const auto& e : enemies) {
            float d2 = (e.pos - player.pos).lengthSq();
            if (d2 < bestDistSq) {
                bestDistSq = d2;
                nearest = &e;
            }
        }
        if (nearest) {
            Vec3 toE = nearest->pos - player.pos;
            float targetYaw = std::atan2(toE.x, toE.z) * RAD2DEG;
            player.turretYaw = lerpAngleDeg(player.turretYaw, targetYaw, dt * 12.0f);
        } else {
            player.turretYaw = lerpAngleDeg(player.turretYaw, player.hullYaw, dt * 10.0f);
        }
    }

    // Thruster exhaust particles
    if (player.vel.lengthSq() > 6.0f && (std::rand() % 3 == 0)) {
        Particle p;
        p.pos = player.pos - shipFwd * 1.4f + Vec3{randRange(-0.3f, 0.3f), randRange(-0.1f, 0.1f), randRange(-0.3f, 0.3f)};
        p.vel = (shipFwd * -5.0f) + Vec3{randRange(-1.0f, 1.0f), randRange(-0.5f, 0.5f), randRange(-1.0f, 1.0f)};
        p.color = (player.boostTimer > 0.0f) ? Vec3{0.2f, 0.95f, 1.0f} : Vec3{1.0f, 0.55f, 0.15f};
        p.size = (player.boostTimer > 0.0f) ? 0.28f : 0.18f;
        p.maxLife = 0.26f;
        p.life = p.maxLife;
        particles.push_back(p);
    }

    if (input.fireHeld) {
        firePrimary();
    }
    if (input.boostHeld && player.boostTimer <= 0.0f) {
        triggerBoost();
    }
}

void GameState::firePrimary() {
    if (phase != GamePhase::PLAYING || player.fireCooldown > 0.0f) return;
    player.fireCooldown = 0.14f;

    float rad = player.turretYaw * DEG2RAD;
    Vec3 dir{std::sin(rad), 0.0f, std::cos(rad)};
    Vec3 side{std::cos(rad), 0.0f, -std::sin(rad)};

    // Twin plasma bolts from turret cannons
    for (int s : {-1, 1}) {
        Projectile proj;
        proj.pos = player.pos + dir * 1.35f + side * (0.36f * s) + Vec3{0.0f, 0.35f, 0.0f};
        proj.vel = dir * 42.0f;
        proj.life = 1.4f;
        proj.radius = 0.32f;
        proj.damage = 1;
        projectiles.push_back(proj);
    }
}

void GameState::fireBezierMissile() {
    if (phase != GamePhase::PLAYING || player.missileCooldown > 0.0f) return;
    if (enemies.empty()) {
        setBanner("NO TARGET FOR BEZIER MISSILE", 1.2f);
        return;
    }

    // Lock onto nearest enemy
    float bestDistSq = 1e9f;
    const Enemy* target = nullptr;
    for (const auto& e : enemies) {
        float d2 = (e.pos - player.pos).lengthSq();
        if (d2 < bestDistSq) {
            bestDistSq = d2;
            target = &e;
        }
    }
    if (!target) return;

    player.missileCooldown = 2.4f;

    float rad = player.turretYaw * DEG2RAD;
    Vec3 fwd{std::sin(rad), 0.0f, std::cos(rad)};
    Vec3 right{std::cos(rad), 0.0f, -std::sin(rad)};
    float sideSign = (std::rand() % 2 == 0) ? 1.0f : -1.0f;

    Projectile missile;
    missile.isBezierMissile = true;
    missile.targetEnemyId = target->id;
    missile.bp0 = player.pos + Vec3{0.0f, 0.6f, 0.0f};
    missile.bp1 = player.pos + fwd * 8.0f + right * (sideSign * 9.0f) + Vec3{0.0f, 6.5f, 0.0f};
    missile.bp2 = target->pos + right * (-sideSign * 5.0f) + Vec3{0.0f, 5.0f, 0.0f};
    missile.bp3 = target->pos;
    missile.pos = missile.bp0;
    missile.bezierT = 0.0f;
    missile.bezierSpeed = 1.35f;
    missile.radius = 0.75f;
    missile.damage = 4;
    missile.life = 2.0f;
    projectiles.push_back(missile);
}

void GameState::triggerBoost() {
    if (phase != GamePhase::PLAYING) return;
    player.boostTimer = 0.85f;
}

void GameState::spawnEnemy() {
    Enemy e;
    e.id = nextEnemyId++;

    float angle = randRange(0.0f, 2.0f * PI_F);
    float spawnR = ARENA_RADIUS + 1.5f;
    Vec3 startPos{std::cos(angle) * spawnR, 1.6f, std::sin(angle) * spawnR};

    int roll = std::rand() % 100;
    if (roll < 50) {
        // Bezier Raider: curved parametric path toward the central core
        e.type = EnemyType::RAIDER;
        e.usesBezier = true;
        e.radius = 1.2f;
        e.hp = 2 + (wave / 3);
        e.maxHp = e.hp;
        e.scoreValue = 120;

        float curveSign = (std::rand() % 2 == 0) ? 1.0f : -1.0f;
        float perpAngle = angle + curveSign * (PI_F * 0.5f);
        Vec3 perp{std::cos(perpAngle), 0.0f, std::sin(perpAngle)};

        e.bp0 = startPos + Vec3{0.0f, randRange(1.0f, 3.0f), 0.0f};
        e.bp1 = startPos * 0.68f + perp * randRange(10.0f, 18.0f) + Vec3{0.0f, randRange(3.0f, 6.0f), 0.0f};
        e.bp2 = startPos * 0.30f - perp * randRange(7.0f, 14.0f) + Vec3{0.0f, randRange(1.0f, 3.5f), 0.0f};
        e.bp3 = {0.0f, 1.5f, 0.0f};
        e.bezierT = 0.0f;
        e.bezierSpeed = randRange(0.085f, 0.125f) + wave * 0.008f;
        e.pos = e.bp0;
    } else if (roll < 80) {
        // Tumbling Asteroid
        e.type = EnemyType::ASTEROID;
        e.usesBezier = false;
        e.pos = startPos;
        e.radius = randRange(1.25f, 1.75f);
        e.hp = 3 + (wave / 2);
        e.maxHp = e.hp;
        e.scoreValue = 100;
        Vec3 toCore = (Vec3{0.0f, 1.6f, 0.0f} - startPos).normalized();
        e.vel = toCore * (randRange(3.2f, 4.8f) + wave * 0.35f);
    } else {
        // Armored Charger (multi-part hierarchical drone)
        e.type = EnemyType::CHARGER;
        e.usesBezier = false;
        e.pos = startPos;
        e.radius = 1.55f;
        e.hp = 4 + wave;
        e.maxHp = e.hp;
        e.scoreValue = 200;
        Vec3 toCore = (Vec3{0.0f, 1.6f, 0.0f} - startPos).normalized();
        e.vel = toCore * (4.0f + wave * 0.42f);
    }

    enemies.push_back(e);
}

void GameState::updateEnemies(float dt) {
    for (auto it = enemies.begin(); it != enemies.end(); ) {
        Enemy& e = *it;
        e.spinAngle = std::fmod(e.spinAngle + 110.0f * dt, 360.0f);
        if (e.hitFlash > 0.0f) e.hitFlash = std::max(0.0f, e.hitFlash - dt * 4.0f);

        if (e.usesBezier) {
            e.bezierT += e.bezierSpeed * dt;
            float clampedT = clampf(e.bezierT, 0.0f, 1.0f);
            e.pos = cg::evalBezierCubic(e.bp0, e.bp1, e.bp2, e.bp3, clampedT);
            Vec3 tangent = cg::evalBezierCubicTangent(e.bp0, e.bp1, e.bp2, e.bp3, clampedT);
            if (tangent.lengthSq() > 1e-4f) {
                e.yaw = std::atan2(tangent.x, tangent.z) * RAD2DEG;
            }
        } else {
            e.pos += e.vel * dt;
            if (e.type == EnemyType::CHARGER) {
                // Gently home toward core while weaving slightly
                Vec3 toCore = (Vec3{0.0f, 1.6f, 0.0f} - e.pos).normalized();
                float speed = e.vel.length();
                e.vel = lerp(e.vel, toCore * speed, dt * 1.5f);
                e.yaw = std::atan2(e.vel.x, e.vel.z) * RAD2DEG;
            }
        }

        // Check if enemy reached central core
        float distToCore = std::sqrt(e.pos.x * e.pos.x + e.pos.z * e.pos.z);
        if (distToCore < CORE_RADIUS + e.radius * 0.65f || (e.usesBezier && e.bezierT >= 1.0f)) {
            float dmg = (e.type == EnemyType::CHARGER) ? 20.0f : 12.0f;
            coreHp = std::max(0.0f, coreHp - dmg);
            coreHitFlash = 1.0f;
            combo = 1;
            spawnExplosion(e.pos, {1.0f, 0.35f, 0.1f}, 18, 1.2f);
            it = enemies.erase(it);
            continue;
        }
        ++it;
    }
}

void GameState::updateProjectiles(float dt) {
    for (auto it = projectiles.begin(); it != projectiles.end(); ) {
        Projectile& p = *it;
        p.life -= dt;

        if (p.isBezierMissile) {
            // Update P3 to track moving target enemy if still alive
            for (const auto& e : enemies) {
                if (e.id == p.targetEnemyId) {
                    p.bp3 = e.pos;
                    break;
                }
            }
            p.bezierT += p.bezierSpeed * dt;
            float clampedT = clampf(p.bezierT, 0.0f, 1.0f);
            p.pos = cg::evalBezierCubic(p.bp0, p.bp1, p.bp2, p.bp3, clampedT);
            Vec3 tan = cg::evalBezierCubicTangent(p.bp0, p.bp1, p.bp2, p.bp3, clampedT);
            p.vel = tan.normalized() * 30.0f;

            // Missile smoke/plasma trail
            Particle tr;
            tr.pos = p.pos;
            tr.vel = {randRange(-1.0f, 1.0f), randRange(-1.0f, 1.0f), randRange(-1.0f, 1.0f)};
            tr.color = {1.0f, 0.85f, 0.2f};
            tr.size = 0.22f;
            tr.maxLife = 0.25f;
            tr.life = tr.maxLife;
            particles.push_back(tr);

            if (p.bezierT >= 1.0f) {
                // Detonate splash damage at destination
                spawnExplosion(p.pos, {1.0f, 0.8f, 0.2f}, 24, 1.4f);
                for (auto& e : enemies) {
                    if ((e.pos - p.pos).length() < 4.5f) {
                        e.hp -= p.damage;
                        e.hitFlash = 1.0f;
                    }
                }
                it = projectiles.erase(it);
                continue;
            }
        } else {
            p.pos += p.vel * dt;
        }

        float distSq = p.pos.x * p.pos.x + p.pos.z * p.pos.z;
        if (p.life <= 0.0f || distSq > (ARENA_RADIUS + 8.0f) * (ARENA_RADIUS + 8.0f)) {
            it = projectiles.erase(it);
        } else {
            ++it;
        }
    }
}

void GameState::updateOrbs(float dt) {
    for (auto it = orbs.begin(); it != orbs.end(); ) {
        it->life -= dt;
        it->bobPhase += dt * 4.5f;
        it->pos.y = 1.3f + std::sin(it->bobPhase) * 0.35f;

        // Magnetic pull toward player when close
        Vec3 toPlayer = player.pos - it->pos;
        float dist = toPlayer.length();
        if (dist < 6.5f && dist > 0.01f) {
            it->pos += (toPlayer / dist) * (12.0f * dt);
        }

        if (dist < 2.0f) {
            if (it->type == OrbType::SHIELD_RECHARGE) {
                player.shield = std::min(player.maxShield, player.shield + 25.0f);
                player.missileCooldown = 0.0f;
                score += 100;
                setBanner("+SHIELD & MISSILE READY", 1.4f);
                spawnExplosion(it->pos, {0.2f, 0.9f, 1.0f}, 14, 0.8f);
            } else {
                coreHp = std::min(coreMaxHp, coreHp + 18.0f);
                score += 250;
                setBanner("+CORE REPAIRED (+250)", 1.4f);
                spawnExplosion(it->pos, {1.0f, 0.85f, 0.2f}, 14, 0.8f);
            }
            it = orbs.erase(it);
        } else if (it->life <= 0.0f) {
            it = orbs.erase(it);
        } else {
            ++it;
        }
    }
}

void GameState::updateParticles(float dt) {
    for (auto it = particles.begin(); it != particles.end(); ) {
        it->life -= dt;
        it->pos += it->vel * dt;
        it->vel = it->vel * (1.0f - clampf(dt * 2.2f, 0.0f, 0.9f));
        if (it->life <= 0.0f) {
            it = particles.erase(it);
        } else {
            ++it;
        }
    }
}

void GameState::handleCollisions() {
    // Projectile vs Enemy
    for (auto pit = projectiles.begin(); pit != projectiles.end(); ) {
        bool consumed = false;
        for (auto& e : enemies) {
            Vec3 diff = pit->pos - e.pos;
            float hitR = pit->radius + e.radius;
            if (diff.lengthSq() <= hitR * hitR) {
                e.hp -= pit->damage;
                e.hitFlash = 1.0f;
                spawnExplosion(pit->pos, {0.3f, 0.95f, 1.0f}, 6, 0.65f);
                if (pit->isBezierMissile) {
                    // Splash radius on direct hit
                    for (auto& other : enemies) {
                        if (other.id != e.id && (other.pos - pit->pos).length() < 4.5f) {
                            other.hp -= 2;
                            other.hitFlash = 1.0f;
                        }
                    }
                    spawnExplosion(pit->pos, {1.0f, 0.8f, 0.2f}, 20, 1.3f);
                }
                consumed = true;
                break;
            }
        }
        if (consumed) {
            pit = projectiles.erase(pit);
        } else {
            ++pit;
        }
    }

    // Remove defeated enemies + check player ramming collisions
    for (auto eit = enemies.begin(); eit != enemies.end(); ) {
        if (eit->hp <= 0) {
            score += eit->scoreValue * combo;
            if (score > highScore) highScore = score;
            combo = std::min(8, combo + 1);
            comboTimer = 3.5f;
            ++enemiesDefeatedInWave;

            Vec3 col = (eit->type == EnemyType::RAIDER)
                           ? Vec3{1.0f, 0.35f, 0.55f}
                           : (eit->type == EnemyType::CHARGER ? Vec3{1.0f, 0.5f, 0.15f}
                                                              : Vec3{0.85f, 0.72f, 0.55f});
            spawnExplosion(eit->pos, col, 22, 1.15f);

            // Chance to drop a power-up orb
            if (std::rand() % 100 < 28) {
                PowerOrb orb;
                orb.pos = {eit->pos.x, 1.3f, eit->pos.z};
                orb.type = (std::rand() % 100 < 55) ? OrbType::SHIELD_RECHARGE : OrbType::CORE_REPAIR;
                orbs.push_back(orb);
            }
            eit = enemies.erase(eit);
            continue;
        }

        // Player vs Enemy collision
        float hitR = eit->radius + 1.15f;
        if ((eit->pos - player.pos).lengthSq() <= hitR * hitR) {
            player.hitFlashTimer = 1.0f;
            combo = 1;
            if (player.boostTimer > 0.0f) {
                // Boost ramming damages enemy!
                eit->hp -= 2;
                eit->hitFlash = 1.0f;
                player.shield = std::max(0.0f, player.shield - 8.0f);
                spawnExplosion(player.pos, {0.2f, 0.85f, 1.0f}, 14, 1.0f);
            } else {
                player.shield = std::max(0.0f, player.shield - 22.0f);
                spawnExplosion(eit->pos, {1.0f, 0.4f, 0.2f}, 16, 1.0f);
                eit = enemies.erase(eit);
                continue;
            }
        }
        ++eit;
    }
}

void GameState::spawnExplosion(const Vec3& pos, const Vec3& color, int count, float speedScale) {
    for (int i = 0; i < count; ++i) {
        float theta = randRange(0.0f, 2.0f * PI_F);
        float phi   = randRange(-0.4f * PI_F, 0.45f * PI_F);
        float spd   = randRange(3.0f, 13.0f) * speedScale;
        Particle p;
        p.pos = pos;
        p.vel = {
            spd * std::cos(phi) * std::cos(theta),
            spd * std::sin(phi) + 1.5f,
            spd * std::cos(phi) * std::sin(theta)
        };
        p.color = color;
        p.size = randRange(0.16f, 0.36f);
        p.maxLife = randRange(0.32f, 0.75f);
        p.life = p.maxLife;
        particles.push_back(p);
    }
}
