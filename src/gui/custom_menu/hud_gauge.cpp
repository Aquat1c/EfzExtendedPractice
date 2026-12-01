#include "gui/custom_menu/hud_gauge.h"
#include "gui/custom_menu/theme.h"
#include "gui/custom_menu/layout.h"
#include <windows.h>
#include <d3d9.h>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

namespace CustomMenu::HudGauge {
namespace {

constexpr int kSheetW = 320;
constexpr int kSheetRows = 176;
constexpr int kTexW = 1024;
constexpr int kTexH = 512;

struct Sprite { int x; int w; int h; float scaleX; float scaleY; double max; };
constexpr Sprite kSprites[] = {
    { 120, 120, 6, 1.0f, 2.0f, 9999.0 },
    { 108, 108, 4, 1.0f, 2.0f, 3000.0 },
    {  60,  60, 2, 2.0f, 2.0f, 1000.0 },
};

constexpr int kFirstPattern = 38;
constexpr int kPatternCount = 7;
constexpr int kSlotH = 36;
constexpr int kCharTexSize = 256;
constexpr int kMaxSpriteW = 76;
constexpr int kMaxSpriteH = 16;

struct CharSprite { int w = 0; int h = 0; };
struct CharSheet {
    std::string folder;
    IDirect3DTexture9* texture = nullptr;
    CharSprite sprites[kPatternCount];
};

IDirect3DDevice9* g_device = nullptr;
IDirect3DTexture9* g_texture = nullptr;
bool g_tried = false;
std::vector<CharSheet> g_charSheets;

bool ReadGameFile(const std::string& relative, std::vector<unsigned char>& out) {
    wchar_t exe[MAX_PATH] = {};
    if (!GetModuleFileNameW(nullptr, exe, MAX_PATH)) return false;
    std::wstring path(exe);
    const size_t slash = path.find_last_of(L"\\/");
    if (slash == std::wstring::npos) return false;
    path.resize(slash + 1);
    path.append(relative.begin(), relative.end());
    std::ifstream file(path.c_str(), std::ios::binary);
    if (!file) return false;
    out.assign((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    return !out.empty();
}

uint32_t Argb(const unsigned char* bgr) {
    return 0xFF000000u | (bgr[2] << 16) | (bgr[1] << 8) | bgr[0];
}

IDirect3DTexture9* CreateDoubled(const std::vector<uint32_t>& pixels, int srcW, int srcH, int texW, int texH) {
    IDirect3DTexture9* texture = nullptr;
    if (FAILED(g_device->CreateTexture(texW, texH, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &texture, nullptr))) {
        return nullptr;
    }
    D3DLOCKED_RECT lock{};
    if (FAILED(texture->LockRect(0, &lock, nullptr, 0))) { texture->Release(); return nullptr; }
    for (int y = 0; y < texH; ++y) {
        uint32_t* row = reinterpret_cast<uint32_t*>(static_cast<BYTE*>(lock.pBits) + static_cast<size_t>(y) * lock.Pitch);
        for (int x = 0; x < texW; ++x) {
            const int sx = x / 2, sy = y / 2;
            row[x] = (sx < srcW && sy < srcH) ? pixels[static_cast<size_t>(sy) * srcW + sx] : 0;
        }
    }
    texture->UnlockRect(0);
    return texture;
}

bool EnsureTexture() {
    if (g_texture) return true;
    if (g_tried || !g_device) return false;
    g_tried = true;
    std::vector<unsigned char> data;
    if (!ReadGameFile("system\\object.dat", data)) return false;
    const size_t colours = data[0];
    const size_t header = 1 + colours * 3 + 4;
    if (data.size() < header) return false;
    const size_t width = data[header - 4] | (data[header - 3] << 8);
    const size_t height = data[header - 2] | (data[header - 1] << 8);
    if (width != kSheetW || height < kSheetRows || data.size() < header + width * height) return false;

    std::vector<uint32_t> sheet(static_cast<size_t>(kSheetW) * kSheetRows, 0);
    for (int y = 0; y < kSheetRows; ++y) {
        const unsigned char* row = &data[header + (height - 1 - y) * width];
        for (int x = 0; x < kSheetW; ++x) {
            const size_t index = row[x];
            if (index != 0 && index < colours) sheet[static_cast<size_t>(y) * kSheetW + x] = Argb(&data[1 + index * 3]);
        }
    }
    g_texture = CreateDoubled(sheet, kSheetW, kSheetRows, kTexW, kTexH);
    return g_texture != nullptr;
}

void Fill(ImDrawList* dl, const Sprite& sprite, int row, float x, float y, double fraction, ImU32 tint) {
    int w = static_cast<int>(sprite.w * fraction + 0.5);
    if (w > sprite.w) w = sprite.w;
    if (w <= 0) return;
    const ImVec2 p0(x, y);
    const ImVec2 p1(x + w * sprite.scaleX, y + sprite.h * sprite.scaleY);
    const ImVec2 uv0(sprite.x * 2.0f / kTexW, row * 2.0f / kTexH);
    const ImVec2 uv1((sprite.x + w) * 2.0f / kTexW, (row + sprite.h) * 2.0f / kTexH);
    dl->AddImage(reinterpret_cast<ImTextureID>(g_texture), p0, p1, uv0, uv1, tint);
}

int ReadInt(const std::vector<unsigned char>& data, size_t offset) {
    int value = 0;
    memcpy(&value, &data[offset], sizeof(value));
    return value;
}

// Layouts: docs/HOW_IT_WORKS.md, "Game sprites in the menu".
bool LoadCharSheet(CharSheet& sheet) {
    std::vector<unsigned char> pat, dat, object;
    if (!ReadGameFile(sheet.folder + "\\" + sheet.folder + ".pat", pat) ||
        !ReadGameFile(sheet.folder + "\\" + sheet.folder + ".dat", dat) ||
        !ReadGameFile("system\\object.dat", object)) return false;

    int surfaces[kPatternCount];
    for (int& surface : surfaces) surface = -1;
    int lastSurface = -1;
    if (pat.size() < 4) return false;
    size_t offset = 4;
    for (int i = 0, count = ReadInt(pat, 0); i < count; ++i) {
        if (offset + 16 > pat.size()) return false;
        const int id = ReadInt(pat, offset);
        const int frames = ReadInt(pat, offset + 12) & 0xFF;
        offset += 16;
        if (offset + static_cast<size_t>(frames) * 240 > pat.size()) return false;
        const int slot = id - kFirstPattern;
        if (frames > 0 && slot >= 0 && slot < kPatternCount) {
            const int w = ReadInt(pat, offset + 8), h = ReadInt(pat, offset + 12);
            if (w > 0 && h > 0 && w <= kMaxSpriteW && h <= kMaxSpriteH) {
                surfaces[slot] = ReadInt(pat, offset + 4);
                sheet.sprites[slot].w = w;
                sheet.sprites[slot].h = h;
                if (surfaces[slot] > lastSurface) lastSurface = surfaces[slot];
            }
        }
        offset += static_cast<size_t>(frames) * 240;
    }
    if (lastSurface < 0) return false;

    const size_t colours = dat[0];
    const size_t objectColours = object[0];
    if (object.size() < 1 + objectColours * 3) return false;
    std::vector<uint32_t> pixels(static_cast<size_t>(kMaxSpriteW) * kSlotH / 2 * kPatternCount, 0);
    int key = -1;
    offset = 1 + colours * 3;
    for (int surface = 0; surface <= lastSurface; ++surface) {
        if (offset + 4 > dat.size()) return false;
        const int w = dat[offset] | (dat[offset + 1] << 8);
        const int h = dat[offset + 2] | (dat[offset + 3] << 8);
        offset += 4;
        int slot = -1;
        for (int i = 0; i < kPatternCount; ++i) if (surfaces[i] == surface) slot = i;
        int run = 0, colour = 0;
        for (int y = 0; y < h; ++y) {
            for (int x = 0; x < w; ++x) {
                if (run > 0) {
                    --run;
                } else {
                    if (offset >= dat.size()) return false;
                    const int byte = dat[offset++];
                    if (byte <= 128) colour = byte; else run = byte - 129;
                }
                if (key < 0) key = colour;
                if (slot < 0 || colour == key || x >= kMaxSpriteW || y >= kMaxSpriteH) continue;
                const unsigned char* bgr = nullptr;
                if (colour < 40 && static_cast<size_t>(colour) < colours) bgr = &dat[1 + colour * 3];
                else if (colour >= 40 && static_cast<size_t>(colour - 40) < objectColours) bgr = &object[1 + (colour - 40) * 3];
                if (bgr) pixels[(static_cast<size_t>(slot) * (kSlotH / 2) + y) * kMaxSpriteW + x] = Argb(bgr);
            }
        }
    }
    sheet.texture = CreateDoubled(pixels, kMaxSpriteW, kSlotH / 2 * kPatternCount, kCharTexSize, kCharTexSize);
    return sheet.texture != nullptr;
}

const CharSheet* FindCharSheet(const char* folder) {
    for (const CharSheet& sheet : g_charSheets) {
        if (sheet.folder == folder) return sheet.texture ? &sheet : nullptr;
    }
    if (!g_device) return nullptr;
    g_charSheets.emplace_back();
    CharSheet& sheet = g_charSheets.back();
    sheet.folder = folder;
    if (!LoadCharSheet(sheet)) return nullptr;
    return &sheet;
}

void CharBlit(ImDrawList* dl, const CharSheet& sheet, int pattern, float x, float y, int w, ImU32 tint) {
    const int slot = pattern - kFirstPattern;
    if (slot < 0 || slot >= kPatternCount) return;
    const CharSprite& sprite = sheet.sprites[slot];
    if (w < 0 || w > sprite.w) w = sprite.w;
    if (w <= 0 || sprite.h <= 0) return;
    const float v0 = static_cast<float>(slot * kSlotH) / kCharTexSize;
    dl->AddImage(reinterpret_cast<ImTextureID>(sheet.texture), ImVec2(x, y), ImVec2(x + w * 2.0f, y + sprite.h * 2.0f),
                 ImVec2(0.0f, v0), ImVec2(w * 2.0f / kCharTexSize, v0 + sprite.h * 2.0f / kCharTexSize), tint);
}

}

void SetDevice(IDirect3DDevice9* device) {
    if (g_device == device) return;
    if (g_texture) { g_texture->Release(); g_texture = nullptr; }
    for (CharSheet& sheet : g_charSheets) if (sheet.texture) sheet.texture->Release();
    g_charSheets.clear();
    g_tried = false;
    g_device = device;
}

double Max(Kind kind) { return kSprites[static_cast<int>(kind)].max; }

ImVec2 Size(Kind kind) {
    const Sprite& sprite = kSprites[static_cast<int>(kind)];
    return ImVec2(sprite.w * sprite.scaleX, sprite.h * sprite.scaleY);
}

void Draw(ImDrawList* dl, Kind kind, float x, float y, double value, bool rfActive, bool focused, bool disabled) {
    if (!dl) return;
    const Sprite& sprite = kSprites[static_cast<int>(kind)];
    const ImVec2 size = Size(kind);
    double fraction = value / sprite.max;
    if (fraction < 0.0) fraction = 0.0;
    if (fraction > 1.0) fraction = 1.0;

    Layout::DrawGaugeFrame(dl, x, y, size.x, size.y, focused, disabled);

    const ImU32 tint = disabled ? IM_COL32(120, 120, 120, 255) : IM_COL32_WHITE;
    if (EnsureTexture()) {
        const unsigned frame = GetTickCount() * 3 / 50;
        const int pulse = static_cast<int>(frame % 90 / 18);
        int row = 0;
        switch (kind) {
        case Kind::Hp:
            row = fraction * 120.0 >= 40.0 ? 73 : 79 + 6 * static_cast<int>(frame % 36 / 18);
            break;
        case Kind::Meter:
            row = value >= 3000.0 ? 127 + 4 * pulse : 115 + 4 * static_cast<int>(value / 1000.0);
            break;
        case Kind::Rf:
            row = rfActive ? 104 + 2 * pulse : (value >= 500.0 ? 100 : 102);
            break;
        }
        Fill(dl, sprite, row, x, y, fraction, tint);
    } else {
        dl->AddRectFilled(ImVec2(x, y), ImVec2(x + static_cast<float>(size.x * fraction), y + size.y),
                          disabled ? Theme::kTextDisabled : Theme::kSliderTrackOn);
    }

    if (disabled) return;
    Layout::DrawGaugeKnob(dl, x + static_cast<float>(static_cast<int>(size.x * fraction + 0.5)), y, size.y, focused);
}

ImVec4 CharFillRect(const CharGauge& gauge, float x, float y) {
    return gauge.pips ? ImVec4(x + 10.0f, y + 8.0f, 128.0f, 4.0f) : ImVec4(x + 8.0f, y + 8.0f, 132.0f, 4.0f);
}

bool DrawChar(ImDrawList* dl, const CharGauge& gauge, float x, float y, int value, int min, int max, int aux,
              bool focused, bool disabled) {
    if (!dl || max <= min) return false;
    const CharSheet* sheet = FindCharSheet(gauge.folder);
    if (!sheet) return false;
    const ImU32 tint = disabled ? IM_COL32(120, 120, 120, 255) : IM_COL32_WHITE;
    const ImVec4 fill = CharFillRect(gauge, x, y);
    if (value < min) value = min;
    if (value > max) value = max;
    const float fraction = static_cast<float>(value - min) / static_cast<float>(max - min);

    if (gauge.fullFrame && value == max) {
        CharBlit(dl, *sheet, gauge.fullFrame, x, y, -1, tint);
    } else {
        CharBlit(dl, *sheet, gauge.frame, x, y, -1, tint);
        if (gauge.pips) {
            const int pip = value < 3 ? 39 : (value < 6 ? 40 : 41);
            for (int i = 0; i < value; ++i) CharBlit(dl, *sheet, pip, fill.x + 16.0f * i, fill.y, -1, tint);
            if (value < max && aux > 0) CharBlit(dl, *sheet, 38, fill.x + 16.0f * value, fill.y, aux * 7 / 100, tint);
        } else {
            const int slot = gauge.fill - kFirstPattern;
            const int width = (slot >= 0 && slot < kPatternCount) ? sheet->sprites[slot].w : 0;
            CharBlit(dl, *sheet, gauge.fill, fill.x, fill.y, static_cast<int>(width * fraction), tint);
        }
    }
    if (!disabled) Layout::DrawGaugeKnob(dl, fill.x + static_cast<float>(static_cast<int>(fill.z * fraction + 0.5f)), fill.y, fill.w, focused);
    return true;
}

}
