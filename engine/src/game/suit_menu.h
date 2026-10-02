// The suit menu over the game: MSM2's catalogue (msm2::LoadSuitCatalogue) with each suit's English name, the player's
// msm2::SuitChoice saved to a file on every confirmed pick. Start opens and closes it; while open, up/down move
// through the hero's suits, left/right through the suit's colours (its own, then its variants), LB/RB switch
// the hero, A wears the highlighted suit and colour, B closes without a change. The highlighted suit's icon (the
// variant's for a variant) is drawn beside the list.
#pragma once
#include <SDL3/SDL_render.h>

#include <string>
#include <vector>

#include "msm2/localization.h"
#include "msm2/suits.h"
#include "traversal.h"

namespace tse {

class SuitMenu {
public:
    SuitMenu(const msm2::assets::Archives& a, std::string choicePath);
    ~SuitMenu();
    SuitMenu(const SuitMenu&) = delete;
    SuitMenu& operator=(const SuitMenu&) = delete;
    // One frame of pad input (buttons act on their press).
    void input(const msm2host::Pad& pad);
    void draw(SDL_Renderer* r);
    bool open() const { return open_; }
    const msm2::SuitChoice& choice() const { return choice_; }

private:
    std::vector<const msm2::Suit*> heroSuits() const;
    void showIcon(SDL_Renderer* r, const std::string& path);

    const msm2::assets::Archives& archives_;
    std::vector<msm2::Suit> suits_;
    msm2::Localization text_;
    std::string path_;
    msm2::SuitChoice choice_;
    bool open_ = false;
    uint32_t held_ = 0;
    msm2::Hero hero_ = msm2::Hero::Peter;  // the hero the menu shows
    size_t row_ = 0;     // in heroSuits()
    size_t colour_ = 0;  // 0: the suit's own, k: variant k-1
    std::string iconPath_;
    SDL_Texture* icon_ = nullptr;
};

}  // namespace tse
