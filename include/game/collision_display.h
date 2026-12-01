#pragma once

#include <cstddef>
#include <cstdint>

namespace CollisionDisplay {

struct Status {
    bool hitEnabled = false;
    bool hurtEnabled = false;
    bool collisionEnabled = false;
    bool projectileInteractionsEnabled = false;
    uint32_t toggleCount = 0;
};

enum OverlayShape : uint8_t {
    ShapeRectangle = 0,
    ShapeDot = 1,
};

// Virtual 640x480 overlay rectangle. Colors are stored as AARRGGBB.
struct OverlayBox {
    float x = 0.0f;
    float y = 0.0f;
    float w = 0.0f;
    float h = 0.0f;
    uint32_t fillArgb = 0;
    uint32_t outlineArgb = 0;
    uint8_t shape = ShapeRectangle;
    bool dottedOutline = false;
};

void Initialize();
void Shutdown();

bool IsAnyLayerEnabled();
Status GetStatus();
void SetLayerEnabled(int layerIndex, bool enabled); // 0=hit, 1=hurt, 2=collision/push, 3=projectile interactions

void RebuildFrame();
std::size_t GetOverlayBoxCount();
bool GetOverlayBox(std::size_t index, OverlayBox* outBox);

bool ShouldSuppressRevivalHotkey(void* practiceController, int key);
bool IsGameHotkeyVk(int vk);

// False = no coherent on-screen battle context: callers must not derive or write world positions.
bool ProbeBattleCameraOffsets(int* outCameraX, int* outCameraY);

constexpr std::size_t kProjectileRingSlotCapacity = 64;
struct ProjectileRingSlotProbe {
    int slot = -1;
    bool readable = false;
    bool alive = false;
    uint16_t pattern = 0;
    uint16_t frame = 0;
    uint16_t frameTick = 0;
    double x = 0.0;
    double y = 0.0;
    int16_t life = 0;
    uint32_t destroyed = 0;
};

// allocationCursor (+0x2CA): slot the allocator writes next. scanHead (+0x2CC): traversal head.
struct ProjectileRingCursorProbe {
    bool readable = false;
    uint16_t allocationCursor = 0;
    uint16_t scanHead = 0;
};

// outCapacity >= kProjectileRingSlotCapacity.
bool ProbeProjectileRing(int playerIndex, ProjectileRingSlotProbe* outSlots,
                         std::size_t outCapacity,
                         ProjectileRingCursorProbe* outCursors = nullptr);

// -1: a complete snapshot proves none alive. kProjectileLifeProbeUnavailable: incomplete, not a despawn.
constexpr int kProjectileLifeProbeUnavailable = -2;
int ProbeProjectileLifeForPattern(int playerIndex, uint16_t pattern);

}
