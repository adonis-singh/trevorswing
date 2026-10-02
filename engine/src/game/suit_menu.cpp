#include "suit_menu.h"

#include <algorithm>
#include <cstdio>
#include <stdexcept>

#define BCDEC_IMPLEMENTATION
#include "bcdec.h"

namespace tse {

using msm2host::Pad;

namespace {

// Mip 0 of a texture as RGBA8 rows of 4 * width bytes padded to whole 4x4 blocks; the icons are BC7, BC1 or RGBA8.
std::vector<uint8_t> DecodeRgba(const msm2::assets::Texture& t, const std::string& path) {
    const uint32_t bw = (t.width + 3) / 4, bh = (t.height + 3) / 4, pitch = bw * 16;
    std::vector<uint8_t> out(size_t(pitch) * bh * 4);
    const uint8_t* block = t.data.data();
    switch (t.dxgiFormat) {
        case 28: case 29:
            for (uint32_t y = 0; y < t.height; y++)
                std::copy_n(block + size_t(y) * t.width * 4, t.width * 4, out.data() + size_t(y) * pitch);
            return out;
        case 71: case 72:
            for (uint32_t y = 0; y < bh; y++)
                for (uint32_t x = 0; x < bw; x++, block += BCDEC_BC1_BLOCK_SIZE)
                    bcdec_bc1(block, out.data() + size_t(y) * 4 * pitch + x * 16, int(pitch));
            return out;
        case 98: case 99:
            for (uint32_t y = 0; y < bh; y++)
                for (uint32_t x = 0; x < bw; x++, block += BCDEC_BC7_BLOCK_SIZE)
                    bcdec_bc7(block, out.data() + size_t(y) * 4 * pitch + x * 16, int(pitch));
            return out;
    }
    throw std::runtime_error("suit icon format " + std::to_string(t.dxgiFormat) + " not handled: " + path);
}

}  // namespace

SuitMenu::SuitMenu(const msm2::assets::Archives& a, std::string choicePath)
    : archives_(a), suits_(msm2::LoadSuitCatalogue(a)), text_(a), path_(std::move(choicePath)),
      choice_(msm2::LoadSuitChoice(path_, suits_)) {}

SuitMenu::~SuitMenu() { SDL_DestroyTexture(icon_); }

void SuitMenu::showIcon(SDL_Renderer* r, const std::string& path) {
    if (path == iconPath_) return;
    const msm2::assets::Texture t = msm2::assets::LoadTexture(archives_, path);
    const std::vector<uint8_t> rgba = DecodeRgba(t, path);
    SDL_DestroyTexture(icon_);
    icon_ = SDL_CreateTexture(r, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, int(t.width), int(t.height));
    if (!icon_ || !SDL_UpdateTexture(icon_, nullptr, rgba.data(), int((t.width + 3) / 4 * 16)))
        throw std::runtime_error(std::string("suit icon texture: ") + SDL_GetError());
    SDL_SetTextureBlendMode(icon_, SDL_BLENDMODE_BLEND);
    iconPath_ = path;
}

std::vector<const msm2::Suit*> SuitMenu::heroSuits() const {
    std::vector<const msm2::Suit*> out;
    for (const msm2::Suit& s : suits_)
        if (s.hero == hero_) out.push_back(&s);
    return out;
}

void SuitMenu::input(const Pad& pad) {
    const uint32_t pressed = pad.buttons & ~held_;
    held_ = pad.buttons;
    if (pressed & Pad::Start) {
        open_ = !open_;
        if (!open_) return;
        hero_ = choice_.hero;
        const std::vector<const msm2::Suit*> list = heroSuits();
        const int h = int(hero_);
        row_ = size_t(std::find(list.begin(), list.end(), choice_.suit[h]) - list.begin());
        colour_ = choice_.variant[h] ? size_t(choice_.variant[h] - choice_.suit[h]->variants.data()) + 1 : 0;
        return;
    }
    if (!open_) return;
    if (pressed & (Pad::LB | Pad::RB)) {
        hero_ = hero_ == msm2::Hero::Peter ? msm2::Hero::Miles : msm2::Hero::Peter;
        row_ = colour_ = 0;
    }
    const std::vector<const msm2::Suit*> list = heroSuits();
    if (pressed & Pad::Down) row_ = (row_ + 1) % list.size(), colour_ = 0;
    if (pressed & Pad::Up) row_ = (row_ + list.size() - 1) % list.size(), colour_ = 0;
    const size_t colours = list[row_]->variants.size() + 1;
    if (pressed & Pad::Right) colour_ = (colour_ + 1) % colours;
    if (pressed & Pad::Left) colour_ = (colour_ + colours - 1) % colours;
    if (pressed & Pad::A) {
        const int h = int(hero_);
        choice_.hero = hero_;
        choice_.suit[h] = list[row_];
        choice_.variant[h] = colour_ ? &list[row_]->variants[colour_ - 1] : nullptr;
        msm2::SaveSuitChoice(path_, choice_);
        open_ = false;
    }
    if (pressed & Pad::B) open_ = false;
}

void SuitMenu::draw(SDL_Renderer* r) {
    if (!open_) return;
    constexpr float kScale = 2, kLine = SDL_DEBUG_TEXT_FONT_CHARACTER_SIZE + 4;
    constexpr size_t kRows = 18;
    SDL_SetRenderScale(r, kScale, kScale);
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(r, 0, 0, 0, 190);
    const SDL_FRect panel{8, 8, 600, kLine * (kRows + 4)};
    SDL_RenderFillRect(r, &panel);
    const std::vector<const msm2::Suit*> list = heroSuits();
    const int h = int(hero_);
    SDL_SetRenderDrawColor(r, 255, 255, 255, 255);
    SDL_RenderDebugText(r, 16, 16, hero_ == msm2::Hero::Peter ? "PETER   (LB/RB: MILES)" : "MILES   (LB/RB: PETER)");
    const size_t first = std::min(row_ > kRows / 2 ? row_ - kRows / 2 : 0, list.size() > kRows ? list.size() - kRows : 0);
    for (size_t k = first; k < std::min(list.size(), first + kRows); k++) {
        const msm2::Suit* s = list[k];
        std::string line = (k == row_ ? "> " : "  ") + text_.Text(s->displayName);
        if (s == choice_.suit[h]) line += "  (worn)";
        if (k == row_ && !s->variants.empty()) {
            char c[32];
            std::snprintf(c, sizeof c, "  < colour %zu/%zu >", colour_ + 1, s->variants.size() + 1);
            line += c;
        }
        if (k == row_) SDL_SetRenderDrawColor(r, 255, 210, 60, 255);
        SDL_RenderDebugText(r, 16, 16 + kLine * float(k - first + 2), line.c_str());
        SDL_SetRenderDrawColor(r, 255, 255, 255, 255);
    }
    const msm2::Suit* s = list[row_];
    showIcon(r, colour_ ? s->variants[colour_ - 1].icon : s->icon);
    float iw, ih;
    SDL_GetTextureSize(icon_, &iw, &ih);
    const float fit = 172 / std::max(iw, ih);
    const SDL_FRect at{420, 32, iw * fit, ih * fit};
    SDL_RenderTexture(r, icon_, nullptr, &at);
    SDL_SetRenderScale(r, 1, 1);
}

}  // namespace tse
