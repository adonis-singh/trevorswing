// tse::SuitMenu on the install in ~/Games/MSM2, driven by pad presses: Start opens it on the worn suit, down/right/A
// wear Peter's third suit in its first variant, LB/A wear Miles' first suit; the file then holds both and Miles as
// the hero, and a new menu reads it back. The menu draws into a software renderer (saved to argv[1] as BMP if given).
#include <SDL3/SDL.h>

#include <cstdio>
#include <cstdlib>

#include "suit_menu.h"

namespace {

using msm2host::Pad;

int failures = 0;

void check(bool ok, const char* what) {
    if (!ok) std::printf("FAIL %s\n", what), ++failures;
}

void press(tse::SuitMenu& m, uint32_t b) {
    m.input(Pad{0, 0, 0, 0, 0, 0, b});
    m.input(Pad{});
}

}  // namespace

int main(int argc, char** argv) {
    const msm2::assets::Archives a(std::string(std::getenv("HOME")) + "/Games/MSM2");
    const std::string path = "suit_menu_test.choice";
    std::remove(path.c_str());
    tse::SuitMenu m(a, path);
    const std::vector<msm2::Suit> suits = msm2::LoadSuitCatalogue(a);
    std::vector<const msm2::Suit*> peter, miles;
    for (const msm2::Suit& s : suits) (s.hero == msm2::Hero::Peter ? peter : miles).push_back(&s);

    press(m, Pad::A);
    check(!m.open(), "closed until Start");
    press(m, Pad::Start);
    check(m.open(), "Start opens");
    press(m, Pad::Down);
    press(m, Pad::Down);
    press(m, Pad::Right);
    press(m, Pad::A);
    check(!m.open(), "A closes");
    const msm2::SuitChoice& c = m.choice();
    check(c.hero == msm2::Hero::Peter && c.suit[0]->name == peter[2]->name &&
              c.variant[0] == (peter[2]->variants.empty() ? nullptr : &c.suit[0]->variants[0]),
          "Peter's third suit, first variant");
    press(m, Pad::Start);
    press(m, Pad::RB);
    press(m, Pad::A);
    check(c.hero == msm2::Hero::Miles && c.suit[1]->name == miles[0]->name && !c.variant[1], "Miles' first suit");
    press(m, Pad::Start);
    press(m, Pad::Down);
    press(m, Pad::B);
    check(!m.open() && c.suit[1]->name == miles[0]->name, "B closes without a change");

    const tse::SuitMenu back(a, path);
    const msm2::SuitChoice& b = back.choice();
    check(b.hero == msm2::Hero::Miles && b.suit[0]->name == peter[2]->name && b.suit[1]->name == miles[0]->name &&
              (b.variant[0] ? b.variant[0]->name : "") == (c.variant[0] ? c.variant[0]->name : ""),
          "choice read back");
    std::printf("worn: Peter %s %s, Miles %s\n", c.suit[0]->name.c_str(), c.variant[0] ? c.variant[0]->name.c_str() : "-",
                c.suit[1]->name.c_str());
    std::remove(path.c_str());

    SDL_Surface* surface = SDL_CreateSurface(1280, 720, SDL_PIXELFORMAT_RGBA32);
    SDL_Renderer* r = SDL_CreateSoftwareRenderer(surface);
    press(m, Pad::Start);
    m.draw(r);
    SDL_RenderPresent(r);
    size_t lit = 0;
    const auto* px = static_cast<const uint8_t*>(surface->pixels);
    for (int y = 0; y < 720; y++)
        for (int x = 0; x < 1280; x++) lit += px[y * surface->pitch + x * 4] > 128;
    std::printf("menu drawn: %zu bright pixels\n", lit);
    check(lit > 2000, "menu text drawn");
    size_t iconLit = 0;
    for (int y = 64; y < 408; y++)
        for (int x = 840; x < 1184; x++) {
            const uint8_t* p = px + y * surface->pitch + x * 4;
            iconLit += p[0] > 40 || p[1] > 40 || p[2] > 40;
        }
    std::printf("icon drawn: %zu lit pixels\n", iconLit);
    check(iconLit > 2000, "suit icon drawn");
    if (argc > 1) SDL_SaveBMP(surface, argv[1]);

    size_t icons = 0;
    for (const std::vector<const msm2::Suit*>* list : {&peter, &miles}) {
        for (const msm2::Suit* s : *list) {
            for (size_t k = 0; k <= s->variants.size(); k++, icons++) {
                m.draw(r);
                press(m, Pad::Right);
            }
            press(m, Pad::Down);
        }
        press(m, Pad::RB);
    }
    std::printf("icons decoded: %zu\n", icons);
    SDL_DestroyRenderer(r);
    SDL_DestroySurface(surface);

    std::printf(failures ? "suit_menu_test FAILED\n" : "suit_menu_test PASS\n");
    return failures ? 1 : 0;
}
