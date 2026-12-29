// Draws the library's screens. The measurements are the mock-up's (docs/library-plan.md), in
// pixels at 100%.
#include "library/ui/View.h"
#include "platform/Platform.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <ctime>
#include <format>
#include <iterator>
#include <utility>

namespace retroz::library::ui {
namespace {

constexpr float kDetailsWidth = 280;
constexpr float kPausedBar = 37;
constexpr std::array<std::string_view, 4> kSortNames{"By name", "By last played", "By release year",
                                                     "By rating"};
constexpr std::array<std::string_view, 4> kInterfaceSizes{"100%", "125%", "150%", "200%"};
constexpr std::array<std::string_view, 3> kVideosMenu{
    "Play the selected game", "Play every visible game", "Don’t play videos"};
constexpr std::array<std::string_view, 3> kVideosFor{"Selected game", "Every visible game", "None"};
constexpr std::array<std::string_view, 3> kVideosForShort{"Selected", "Visible", "None"};
constexpr std::string_view kAllConsoles = "All consoles";
constexpr std::array<std::string_view, 6> kPauseItems{
    "Resume", "Save state", "Load state", "Reset game…", "Classic menus", "Back to library"};
constexpr float kPauseMenuHeight =
    88.0f + static_cast<float>(kPauseItems.size()) * xx::sizeControlLarge;

RectF overlap(const RectF& a, const RectF& b) {
    const float x = std::max(a.x, b.x), y = std::max(a.y, b.y);
    return {x, y, std::max(std::min(a.right(), b.right()) - x, 0.0f),
            std::max(std::min(a.bottom(), b.bottom()) - y, 0.0f)};
}

std::string games(std::size_t count) {
    return count == 1 ? "1 game" : std::format("{} games", count);
}

std::string mediaText(const GameMedia& media) {
    std::string out;
    const auto add = [&](const std::filesystem::path& file, std::string_view name) {
        if (file.empty()) return;
        if (!out.empty()) out += ", ";
        out += name;
    };
    add(media.video, "video");
    add(media.screenshot, "screenshot");
    add(media.cover, "cover");
    if (out.empty()) return "None";
    out[0] = static_cast<char>(out[0] - 'a' + 'A');
    return out;
}

} // namespace

float View::snap(float v) const { return std::floor(v * scale_ + 0.5f) / scale_; }

const View::PlaceRow& View::here() const {
    const auto it = std::ranges::find(places_, settings_.place, &PlaceRow::id);
    return it == places_.end() ? places_.front() : *it;
}

bool View::hovered(Id id) const { return hover_ == id && (held_.act == Act::None || held_ == id); }

bool View::focused(Id id) const { return keyboard_ && focus_ == id; }

void View::hit(Id id, const RectF& box, bool focusable, const RectF* within) {
    hits_.push_back({id, within ? overlap(box, *within) : box, focusable});
}

std::optional<std::pair<float, float>> View::find(Act act, std::size_t index) const {
    for (const auto& h : hits_) {
        if (h.id != Id{act, index} || h.box.w <= 0 || h.box.h <= 0) continue;
        return std::pair{(h.box.x + h.box.w / 2) * scale_, (h.box.y + h.box.h / 2) * scale_};
    }
    return std::nullopt;
}

// --- The whole ---------------------------------------------------------------------------------

bool View::render(int width, int height, float scale) {
    if (width <= 0 || height <= 0) return false;
    if (pictures_.poll()) dirty_ = true;
    const float requested = scale * static_cast<float>(settings_.interfaceSize) / 100.0f;
    // Leave every pause action reachable when the window is short at high DPI.
    const float drawn =
        pauseMenu_ ? std::min(requested, static_cast<float>(height) / kPauseMenuHeight) : requested;
    if (static_cast<int>(frame_.width) != width || static_cast<int>(frame_.height) != height ||
        drawn != scale_) {
        dirty_ = true;
    }
    if (!dirty_) return false;
    dirty_ = false;
    scale_ = drawn;
    frame_.width = static_cast<unsigned>(width);
    frame_.height = static_cast<unsigned>(height);
    frame_.pixels.resize(std::size_t{frame_.width} * frame_.height);

    pictures_.beginDrawing();
    hits_.clear();
    videosSeen_.clear();
    videoSpots_.clear();
    Pen pen(frame_, fonts_, scale_);
    layOut(static_cast<float>(width) / scale_, static_cast<float>(height) / scale_);
    if (pauseMenu_) {
        pen.clear(0); // the game shows through
        drawPauseMenu(pen);
    } else {
        pen.clear(xx::bgCanvas);
        if (!narrow_) drawSidebar(pen);
        pen.fill(panel_, xx::bgApp, xx::radiusPanel);
        drawHeader(pen);
        if (shown_.empty())
            drawEmpty(pen);
        else
            drawGrid(pen);
        if (details_.w > 0) drawDetails(pen);
        if (getting_) drawGettingBar(pen);
        if (paused_) drawPausedBar(pen);
        drawStatus(pen);
        pen.border(panel_, xx::borderDefault, xx::radiusPanel);
        if (popup_ != Popup::None && !getOpen_) drawPopup(pen);
    }
    if (settingsOpen_) drawSettings(pen);
    if (getOpen_) {
        drawGetMedia(pen);
        if (popup_ != Popup::None) drawPopup(pen);
    }
    if (prompt_) drawPrompt(pen);

    chooseVideos();

    // What is under a mouse that didn't move may have changed.
    if (held_.act == Act::None) {
        const Id under = hitAt(mouseX_, mouseY_);
        if (under != hover_) {
            hover_ = under;
            dirty_ = true;
        }
    }
    return true;
}

void View::layOut(float width, float height) {
    width_ = width;
    height_ = height;
    narrow_ = width < kSidebarMinWidth;
    const float left = narrow_ ? xx::space8 : xx::sizeSidebar + xx::space8;
    panel_ = {left, xx::space8, std::max(width - left - xx::space8, 0.0f),
              std::max(height - 2 * xx::space8, 0.0f)};
    const RectF inside = inset(panel_, 1);
    header_ = {inside.x, inside.y, inside.w, xx::sizeBar};
    status_ = {inside.x, inside.bottom() - xx::sizeStatus, inside.w, xx::sizeStatus};
    pausedBar_ = {inside.x, status_.y - (paused_ ? kPausedBar : 0), inside.w,
                  paused_ ? kPausedBar : 0};
    gettingBar_ = {inside.x, pausedBar_.y - (getting_ ? kPausedBar : 0), inside.w,
                   getting_ ? kPausedBar : 0};
    const float top = header_.bottom();
    const float body = std::max(gettingBar_.y - top, 0.0f);
    const bool details = settings_.details && selected() && !narrow_;
    details_ = {inside.right() - kDetailsWidth, top, details ? kDetailsWidth : 0, body};
    content_ = {inside.x, top, details ? details_.x - inside.x : inside.w, body};

    const float room = std::max(content_.w - 2 * xx::space12, 1.0f);
    const auto least = static_cast<float>(settings_.tileSize);
    columns_ = static_cast<std::size_t>(std::max((room + xx::space4) / (least + xx::space4), 1.0f));
    const auto count = static_cast<float>(columns_);
    // Whole pixels, so that every game's picture has the same size wherever it is.
    tileWidth_ = std::floor((room - xx::space4 * (count - 1)) / count * scale_) / scale_;
    const float well = snap((tileWidth_ - 2 * xx::space8) * 0.75f);
    rowHeight_ = snap(well + 2 * xx::space8 + 2 * xx::space6 + 18 + 16);
    const auto rows = static_cast<float>((shown_.size() + columns_ - 1) / columns_);
    gridHeight_ =
        shown_.empty() ? 0 : rows * (rowHeight_ + xx::space4) - xx::space4 + 2 * xx::space12;
    if (std::exchange(reveal_, false) && selected_) scrollTo(*selected_);

    sideBody_ = {
        11, xx::sizeBar, xx::sizeSidebar - 14,
        std::max(height - xx::sizeBar - 2 * xx::sizeControl - xx::space2 - 2 * xx::space8, 0.0f)};
    clampScroll();
}

// --- The sidebar -------------------------------------------------------------------------------

std::string View::PlaceRow::summary() const {
    return tier.empty() ? std::to_string(count) : std::format("{} · {}", tier, count);
}

void View::sideRow(Pen& pen, Id id, float y, Icon icon, std::string_view name,
                   std::string_view count, bool on, const RectF* within) {
    const RectF row{sideBody_.x, y, sideBody_.w, xx::sizeControl};
    if (on)
        pen.fill(row, xx::rowSelected, xx::radiusControl);
    else if (hovered(id))
        pen.fill(row, xx::rowHover, xx::radiusControl);
    pen.icon(row.x + xx::space8, y + 6, icon, on ? xx::textPrimary : xx::textFaint);
    float right = row.right() - xx::space8;
    if (!count.empty()) {
        const float w = pen.measure(count, xx::caption);
        pen.text({right - w, y, w, row.h}, count, xx::caption,
                 on ? xx::textPrimary : xx::textFaint);
        right -= w + xx::space8;
    }
    const float x = row.x + xx::space32;
    pen.text({x, y, right - x, row.h}, name, xx::body, on ? xx::textPrimary : xx::textMuted);
    if (focused(id)) pen.focus(row, xx::radiusControl);
    hit(id, row, true, within);
}

void View::drawSidebar(Pen& pen) {
    pen.text({sideBody_.x + xx::space8, 0, sideBody_.w - xx::space8, xx::sizeBar}, "retroZ",
             xx::bodyStrong, xx::textPrimary);

    // Where each row is, then the drawing: the row to reveal can be any of them.
    constexpr float kSection = 40; // 16 above the label, 4 below it
    std::vector<float> tops;
    float y = 0;
    for (std::size_t i = 0; i < places_.size(); ++i) {
        if (places_[i].group > 0 && (i == 0 || places_[i].group != places_[i - 1].group)) {
            y += kSection + xx::space2;
        }
        tops.push_back(y);
        y += xx::sizeControl + xx::space2;
    }
    sideHeight_ = y + xx::space6;
    if (std::exchange(revealSide_, false)) {
        const auto at = focus_.act == Act::Place && focus_.index < places_.size()
                            ? focus_.index
                            : static_cast<std::size_t>(&here() - places_.data());
        // 4 leaves room for the focus ring.
        const float top = std::max(tops[at] - (at == 0 ? 0.0f : 4.0f), 0.0f);
        const float bottom = tops[at] + xx::sizeControl + 4 - sideBody_.h;
        sideScroll_ = std::clamp(sideScroll_, std::min(bottom, top), top);
    }
    clampScroll();

    // The focus ring reaches beyond the rows.
    const RectF area{0, sideBody_.y - 4, xx::sizeSidebar, sideBody_.h + 4};
    pen.clip(area);
    for (std::size_t i = 0; i < places_.size(); ++i) {
        const auto& place = places_[i];
        const float top = snap(sideBody_.y + tops[i] - sideScroll_);
        if (place.group > 0 && (i == 0 || place.group != places_[i - 1].group)) {
            pen.text({sideBody_.x + xx::space8, top - 26, sideBody_.w, 20},
                     place.group == 1 ? "Consoles" : "Handhelds", xx::bodyStrong, xx::textMuted);
        }
        sideRow(pen, {Act::Place, i}, top, place.icon, place.name, place.summary(),
                place.id == settings_.place, &sideBody_);
    }
    pen.resetClip();
    const float bottom = height_ - xx::space8 - 2 * xx::sizeControl - xx::space2;
    sideRow(pen, {Act::Settings}, bottom, Icon::Sliders, "Settings…", {}, false);
    sideRow(pen, {Act::Classic}, bottom + xx::sizeControl + xx::space2, Icon::List, "Classic menus",
            {}, false);
}

// --- The header --------------------------------------------------------------------------------

void View::iconButton(Pen& pen, Id id, float x, float y, Icon icon, bool on) {
    const RectF box{x, y, xx::sizeControl, xx::sizeControl};
    if (on)
        pen.fill(box, xx::rowSelected, xx::radiusControl);
    else if (hovered(id))
        pen.fill(box, xx::rowHover, xx::radiusControl);
    pen.icon(x + 6, y + 6, icon, xx::textPrimary);
    if (focused(id)) pen.focus(box, xx::radiusControl);
    hit(id, box);
}

void View::selectBox(Pen& pen, Id id, const RectF& box, std::string_view label) {
    pen.fill(box, xx::bgField, xx::radiusControl);
    pen.border(box, xx::borderInput, xx::radiusControl);
    pen.text({box.x + xx::space12, box.y, box.w - 48, box.h}, label, xx::body, xx::textPrimary);
    pen.icon(box.right() - 28, box.y + 6, Icon::ChevronDown, xx::textMuted);
    if (focused(id)) pen.focus(box, xx::radiusControl);
    hit(id, box);
}

void View::drawHeader(Pen& pen) {
    pen.hline(header_.x, header_.right(), header_.bottom() - 1, xx::borderDefault);
    const float y = header_.y + 10;
    const auto& place = here();
    const bool tools = !items_.empty();
    float right = header_.right() - xx::space8;

    // Reading order is what Tab follows, so places come first and are drawn left to right.
    const float searchWidth = narrow_ ? 160.0f : 220.0f;
    const RectF search{right - searchWidth, y, searchWidth, xx::sizeControl};
    const float detailsX = search.x - xx::space8 - xx::sizeControl;
    const float videosX = detailsX - (videosAvailable_ ? xx::space4 + xx::sizeControl : 0);
    const RectF sort{videosX - xx::space8 - 148, y, 148, xx::sizeControl};
    if (tools) right = (narrow_ ? search.x : sort.x) - xx::space8;

    if (narrow_) {
        const float x = header_.x + xx::space12;
        selectBox(pen, {Act::PlacePicker}, {x, y, std::min(190.0f, right - x), xx::sizeControl},
                  place.name);
    } else {
        const float x = header_.x + xx::space16;
        pen.icon(x, y + 6, place.icon, xx::textPrimary);
        pen.text({x + xx::space24, y, right - x - xx::space24, xx::sizeControl}, place.name,
                 xx::bodyStrong, xx::textPrimary);
    }
    if (!tools) return;
    if (!narrow_) {
        const bool recent = settings_.place == "recent"; // always by last played
        if (!recent) {
            selectBox(pen, {Act::Sort}, sort, kSortNames[static_cast<std::size_t>(settings_.sort)]);
        }
        if (videosAvailable_) {
            iconButton(pen, {Act::Videos}, videosX, y, Icon::Videos, popup_ == Popup::Videos);
        }
        iconButton(pen, {Act::Details}, detailsX, y, Icon::Details, settings_.details);
    }

    const bool typing = focus_.act == Act::Search && !modal();
    pen.fill(search, xx::bgField, xx::radiusControl);
    pen.border(search, xx::borderInput, xx::radiusControl);
    if (typing) pen.focus(search, xx::radiusControl);
    pen.icon(search.x + xx::space8, y + 6, Icon::Search, xx::textMuted);
    hit({Act::Search}, search);
    float textRight = search.right() - xx::space8;
    const float textLeft = search.x + xx::space32;
    if (!query_.empty()) {
        const Id clear{Act::ClearSearch};
        const RectF box{search.right() - 24, y + 4, 20, 20};
        if (hovered(clear)) pen.fill(box, xx::rowHover, xx::radiusChip);
        pen.icon(box.x + 3, box.y + 3, Icon::Close, xx::textMuted, xx::sizeIconSmall);
        if (focused(clear)) pen.focus(box, xx::radiusChip);
        hit(clear, box);
        textRight = box.x - xx::space4;
        // What is typed last stays in sight.
        std::string_view shown = query_;
        while (!shown.empty() && pen.measure(shown, xx::body) > textRight - textLeft - 2) {
            shown.remove_prefix(1);
            while (!shown.empty() && (static_cast<unsigned char>(shown[0]) & 0xC0u) == 0x80u) {
                shown.remove_prefix(1);
            }
        }
        const float w = pen.text({textLeft, y, textRight - textLeft, xx::sizeControl}, shown,
                                 xx::body, xx::textPrimary);
        if (typing) pen.vline(textLeft + w + 1, y + 6, y + 22, xx::accent);
        return;
    }
    if (!narrow_ && !typing) {
        const float w = pen.measure(findShortcut_, xx::caption);
        pen.text({textRight - w, y, w, xx::sizeControl}, findShortcut_, xx::caption, xx::textMuted);
        textRight -= w + xx::space8;
    }
    std::string hint = "Search";
    if (!narrow_) {
        hint += " ";
        hint += place.group > 0        ? place.name
                : place.id == "all"    ? "all games"
                : place.id == "recent" ? "recently played"
                                       : "favourites";
    }
    pen.text({textLeft, y, textRight - textLeft, xx::sizeControl}, hint, xx::body, xx::textMuted);
    if (typing) pen.vline(textLeft - 1, y + 6, y + 22, xx::accent);
}

// --- The grid ----------------------------------------------------------------------------------

void View::drawPage(Pen& pen, const Item& item, const RectF& well) {
    const float h = std::min(84.0f, well.h - 4), w = snap(h * 66 / 84);
    const RectF page{snap(well.x + (well.w - w) / 2), snap(well.y + (well.h - h) / 2), w, snap(h)};
    // Its top right corner is rounder than the others.
    const RectF outer = pen.clipped();
    const float half = snap(page.w / 2), third = snap(page.h / 3);
    const auto part = [&](const RectF& r, float radius) {
        pen.clip(overlap(outer, r));
        pen.fill(page, xx::bgElevated, radius);
        pen.border(page, xx::borderDefault, radius);
    };
    part({page.x, page.y, half, page.h}, xx::radiusChip);
    part({page.x + half, page.y, page.w - half, third}, xx::space12);
    part({page.x + half, page.y + third, page.w - half, page.h - third}, xx::radiusChip);
    pen.clip(outer);
    std::string extension = platform::pathToUtf8(item.path.extension());
    std::ranges::transform(extension, extension.begin(), [](char c) {
        return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
    });
    pen.text({page.x + 4, page.bottom() - 23, page.w - 8, 16}, extension, xx::figureSmall,
             xx::textMuted, Align::Centre);
}

void View::drawWell(Pen& pen, const Item& item, const RectF& box, bool badge, Rank rank) {
    const RectF well{snap(box.x), snap(box.y), snap(box.w), snap(box.h)};
    const Size size{static_cast<int>(std::lround(well.w * scale_)),
                    static_cast<int>(std::lround(well.h * scale_))};
    const auto& video = item.media.video;
    const auto playing = std::ranges::find(playing_, video, &Playing::file);
    const bool plays = !video.empty() && playing != playing_.end();
    if (!video.empty() && overlap(well, pen.clipped()).h > 0) videosSeen_.emplace_back(rank, video);
    if (plays) videoSpots_.push_back({video, pen.cut(well, playing->shape, xx::radiusChip)});

    // A video's still stays at hand for when it stops.
    bool drawn = false;
    for (const auto* file : {&item.media.screenshot, &item.media.cover}) {
        if (file->empty()) continue;
        const auto found = pictures_.get(*file, size);
        if (found.failed) continue;
        if (!plays && found.picture)
            pen.image(well, *found.picture, xx::radiusChip);
        else if (!plays)
            pen.fill(well, xx::bgElevated, xx::radiusChip);
        drawn = true;
        break;
    }
    if (!drawn && !plays) drawPage(pen, item, well);
    if (badge && !item.local) {
        const float side = xx::sizeIconSmall + 2 * xx::space4;
        const RectF at{well.right() - xx::space6 - side, well.y + xx::space6, side, side};
        pen.fill(at, xx::bgApp, xx::radiusChip);
        pen.icon(at.x + xx::space4, at.y + xx::space4, Icon::Cloud, xx::textPrimary,
                 xx::sizeIconSmall);
    }
}

void View::drawTile(Pen& pen, std::size_t index, const RectF& box) {
    const auto& item = items_[shown_[index]];
    const bool on = selected_ == index;
    if (on)
        pen.fill(box, xx::rowSelected, xx::radiusControl);
    else if (hovered({Act::Tile, index}))
        pen.fill(box, xx::rowHover, xx::radiusControl);
    const float inner = box.w - 2 * xx::space8;
    const float wellHeight = snap(inner * 0.75f);
    const Rank rank = on                                            ? Rank::Selected
                      : pointing_ && hover_ == Id{Act::Tile, index} ? Rank::Pointed
                                                                    : Rank::Other;
    drawWell(pen, item, {box.x + xx::space8, box.y + xx::space8, inner, wellHeight}, true, rank);

    const auto& style = on ? xx::bodyStrong : xx::body;
    const float width = std::min(std::ceil(pen.measure(item.title, style) * scale_) / scale_,
                                 inner - 2 * xx::space6);
    const RectF label{box.x + (box.w - width) / 2 - xx::space6,
                      box.y + xx::space8 + wellHeight + xx::space6, width + 2 * xx::space6, 18};
    if (on) pen.fill(label, xx::textPrimary, xx::radiusChip);
    pen.text({label.x + xx::space6, label.y, width, label.h}, item.title, style,
             on ? xx::bgControl : xx::textMuted);
    pen.text({box.x + xx::space8, label.bottom() + xx::space6, inner, 16}, detailLine(item),
             xx::caption, xx::textMuted, Align::Centre);
    if (on && focused({Act::Tile, 0})) pen.focus(box, xx::radiusControl);
}

void View::drawGrid(Pen& pen) {
    pen.clip(content_);
    const float step = rowHeight_ + xx::space4;
    const float top = content_.y + xx::space12 - scroll_;
    const auto firstRow = static_cast<std::size_t>(std::max((scroll_ - xx::space12) / step, 0.0f));
    const auto rows = static_cast<std::size_t>(content_.h / step) + 2;
    const std::size_t from = std::min(firstRow * columns_, shown_.size());
    const std::size_t to = std::min(from + rows * columns_, shown_.size());
    std::optional<std::size_t> last; // its focus ring lies over its neighbours
    const auto boxOf = [&](std::size_t i) {
        return RectF{snap(content_.x + xx::space12 +
                          static_cast<float>(i % columns_) * (tileWidth_ + xx::space4)),
                     snap(top + static_cast<float>(i / columns_) * step), tileWidth_, rowHeight_};
    };
    for (std::size_t i = from; i < to; ++i) {
        const RectF box = boxOf(i);
        // One stop for Tab, whichever game is selected.
        hit({Act::Tile, i}, box, i == from, &content_);
        if (selected_ == i)
            last = i;
        else
            drawTile(pen, i, box);
    }
    if (last) drawTile(pen, *last, boxOf(*last));

    // The row below is likely next.
    const Size size{
        static_cast<int>(std::lround(snap(tileWidth_ - 2 * xx::space8) * scale_)),
        static_cast<int>(std::lround(snap((tileWidth_ - 2 * xx::space8) * 0.75f) * scale_))};
    for (std::size_t i = to; i < std::min(to + columns_, shown_.size()); ++i) {
        const auto& media = items_[shown_[i]].media;
        const auto& file = media.screenshot.empty() ? media.cover : media.screenshot;
        if (!file.empty()) pictures_.get(file, size);
    }

    scrollThumb_ = {};
    if (gridHeight_ > content_.h && content_.h > 0) {
        const float h = std::max(content_.h * content_.h / gridHeight_, 32.0f);
        const float y = content_.y + scroll_ / (gridHeight_ - content_.h) * (content_.h - h);
        scrollThumb_ = {content_.right() - 8, y, 6, h};
        const Id id{Act::Scrollbar};
        const bool lit = hovered(id) || held_ == id;
        pen.fill(inset(scrollThumb_, 0), lit ? xx::textGhost : xx::rowSelected, 3);
        hit(id, {content_.right() - 11, content_.y, 11, content_.h}, false);
    }
    pen.resetClip();
}

void View::drawEmpty(Pen& pen) {
    struct Action {
        Act act;
        std::string_view label;
        ButtonLook look;
    };
    std::string head, detail, tip;
    std::vector<Action> actions;
    const auto& place = here();
    if (items_.empty() && settings_.folders.empty()) {
        head = "There are no games here yet";
        detail = "Add the folder you keep your games in. retroZ sorts them by console and leaves "
                 "the files where they are.";
        actions = {{Act::AddFolder, "Add folder…", ButtonLook::Primary},
                   {Act::OpenGame, "Open one game…", ButtonLook::Outline}};
        tip = "Tip: a folder for each console, such as “roms/snes”, needs no guessing.";
    } else if (!query_.empty()) {
        head = std::format("Nothing in {} matches “{}”", place.name, query_);
        if (settings_.place == "all") {
            detail = "Only the games’ names are searched.";
        } else {
            detail = elsewhere_ == 0   ? "No other console has a match either."
                     : elsewhere_ == 1 ? "1 game elsewhere does."
                                       : std::format("{} games elsewhere do.", elsewhere_);
            if (elsewhere_ > 0)
                actions.push_back({Act::SearchAll, "Search all games", ButtonLook::Secondary});
        }
        actions.push_back({Act::ClearSearch, "Clear search", ButtonLook::Outline});
    } else if (scanning_ && items_.empty()) {
        head = "Looking for games…";
        detail = found_ > 0 ? std::format("{} found so far.", games(found_))
                            : "The first time takes a moment for a large folder.";
    } else if (place.id == "favourites") {
        head = "No favourites yet";
        detail = "Select a game and choose Favourite in its details, and it shows up here.";
    } else if (place.id == "recent") {
        head = "Nothing played yet";
        detail = "The games you play show up here, the last one first.";
    } else {
        head = place.id == "all" ? "No games found" : std::format("No {} games", place.name);
        detail = place.id == "all" ? "retroZ looked in your folders and found no games it can play."
                                   : std::format("retroZ looked in your folders for {} files.",
                                                 extensionList(place.id));
        actions = {{Act::AddFolder, "Add folder…", ButtonLook::Secondary},
                   {Act::Scan, "Look again", ButtonLook::Outline}};
    }

    const float width = std::max(content_.w - 2 * xx::space16, 1.0f);
    const float x = content_.x + xx::space16;
    const auto linesOf = [&](const std::string& text, const xx::TextStyle& style) {
        return static_cast<float>(pen.wrap(text, style, width).size()) * style.line;
    };
    float total = linesOf(head, xx::body) + xx::space12 + linesOf(detail, xx::caption);
    if (!actions.empty()) total += xx::space12 + xx::sizeControl;
    if (!tip.empty()) total += xx::space12 + linesOf(tip, xx::caption);
    float y = content_.y + std::max((content_.h - total) / 2, 0.0f);
    pen.clip(content_);
    y += pen.paragraph(x, y, width, head, xx::body, xx::textMuted, Align::Centre) + xx::space12;
    y +=
        pen.paragraph(x, y, width, detail, xx::caption, xx::textFaint, Align::Centre) + xx::space12;
    if (!actions.empty()) {
        float row = xx::space8 * static_cast<float>(actions.size() - 1);
        for (const auto& a : actions) row += buttonWidth(pen, a.label);
        float at = content_.x + (content_.w - row) / 2;
        for (const auto& a : actions)
            at += button(pen, {a.act}, at, y, a.label, a.look) + xx::space8;
        y += xx::sizeControl + xx::space12;
    }
    if (!tip.empty()) {
        pen.paragraph(x, y, width, tip, xx::caption, xx::textFaint, Align::Centre);
    }
    pen.resetClip();
}

// --- The selected game -------------------------------------------------------------------------

float View::buttonWidth(const Pen& pen, std::string_view label, bool small) const {
    return std::ceil(pen.measure(label, xx::bodyStrong)) + 2 * (small ? xx::space12 : xx::space16);
}

float View::button(Pen& pen, Id id, float x, float y, std::string_view label, ButtonLook look,
                   bool small) {
    const RectF box{x, y, buttonWidth(pen, label, small), xx::sizeControl};
    const bool lit = hovered(id);
    switch (look) {
    case ButtonLook::Primary:
        pen.fill(box, lit ? xx::accentHover : xx::accent, xx::radiusControl);
        break;
    case ButtonLook::Secondary:
        pen.fill(box, lit ? xx::bgControlSelected : xx::bgMuted, xx::radiusControl);
        break;
    case ButtonLook::Outline:
        pen.fill(box, lit ? xx::bgMuted : xx::bgApp, xx::radiusControl);
        pen.border(box, xx::borderPopup, xx::radiusControl);
        break;
    case ButtonLook::Ghost:
        if (lit) pen.fill(box, xx::bgMuted, xx::radiusControl);
        break;
    }
    pen.text(box, label, xx::bodyStrong,
             look == ButtonLook::Primary ? xx::onAccent : xx::textPrimary, Align::Centre);
    if (focused(id)) pen.focus(box, xx::radiusControl);
    hit(id, box);
    return box.w;
}

void View::drawDetails(Pen& pen) {
    const Item& item = *selected();
    const auto& details = item.media.details;
    pen.clip(details_);
    pen.vline(details_.x, details_.y, details_.bottom(), xx::borderDefault);
    const float x = details_.x + 1 + xx::space24;
    const float width = details_.w - 1 - 2 * xx::space24;
    const float start = details_.y + xx::space24 - detailsScroll_;
    float y = start;
    const float wellHeight = snap(width * 0.75f);
    drawWell(pen, item, {x, y, width, wellHeight}, false, Rank::Selected);
    y += wellHeight + xx::space16;

    y += pen.paragraph(x, y, width, item.title, xx::headingSmall, xx::textPrimary, Align::Centre);
    const auto* console = ui::console(item.console);
    std::string sub(console ? console->name : "Unknown console");
    const auto tier = console ? console->tierLabel() : std::string_view{};
    if (!tier.empty()) sub += std::format(" · {}", tier);
    if (details.released > 0) sub += std::format(" · {}", details.released / 10000);
    pen.text({x, y, width, 16}, sub, xx::caption, xx::textMuted, Align::Centre);
    y += 16 + xx::space16;

    const std::string_view favourite = item.record.favourite ? "Unfavourite" : "Favourite";
    const float row = buttonWidth(pen, "Play") + xx::space8 + buttonWidth(pen, favourite);
    const float left = x + (width - row) / 2;
    const float play = button(pen, {Act::Play}, left, y, "Play", ButtonLook::Primary);
    button(pen, {Act::Favourite}, left + play + xx::space8, y, favourite, ButtonLook::Secondary);
    y += xx::sizeControl + xx::space16;

    pen.hline(x, x + width, y, xx::borderDefault);
    y += 1 + xx::space16;
    const auto fact = [&](std::string_view name, const std::string& value) {
        pen.text({x, y, 96, 16}, name, xx::caption, xx::textMuted);
        y += std::max(pen.paragraph(x + 96, y, width - 96, value.empty() ? "Not known" : value,
                                    xx::caption, value.empty() ? xx::textFaint : xx::textPrimary),
                      16.0f) +
             xx::space8;
    };
    fact("Genre", details.genre);
    fact("Players", details.players);
    fact("Rating", details.rating > 0 ? std::format("{:.1f} of 5", details.rating * 5) : "");
    fact("Last played", playedText(item.record.lastPlayed, std::time(nullptr)));
    fact("Media", mediaText(item.media));
    fact("File", platform::pathToUtf8(item.path.parent_path().filename()) + "/" +
                     platform::pathToUtf8(item.path.filename()));
    detailsHeight_ = y - start + 2 * xx::space24 - xx::space8;
    pen.resetClip();
}

// --- The bars below ----------------------------------------------------------------------------

void View::drawPausedBar(Pen& pen) {
    const RectF& bar = pausedBar_;
    pen.hline(bar.x, bar.right(), bar.y, xx::borderDefault);
    const float y = bar.y + 5;
    const float close = buttonWidth(pen, "Close game…", true);
    const float resume = buttonWidth(pen, "Resume", true);
    const float closeX = bar.right() - xx::space12 - close;
    const float resumeX = closeX - xx::space8 - resume;
    const float x = bar.x + xx::space12;
    const float room = std::max(resumeX - xx::space8 - x, 0.0f);
    const float w =
        pen.text({x, y, room, xx::sizeControl}, std::format("“{}” is paused", paused_->title),
                 xx::body, xx::textPrimary);
    if (room - w > 60) {
        pen.text({x + w + xx::space8, y, room - w - xx::space8, xx::sizeControl}, paused_->console,
                 xx::caption, xx::textMuted);
    }
    button(pen, {Act::Resume}, resumeX, y, "Resume", ButtonLook::Primary, true);
    button(pen, {Act::CloseGame}, closeX, y, "Close game…", ButtonLook::Ghost, true);
}

void View::drawGettingBar(Pen& pen) {
    const RectF& bar = gettingBar_;
    const Getting& now = *getting_;
    pen.hline(bar.x, bar.right(), bar.y, xx::borderDefault);
    const float y = bar.y + 5;
    float x = bar.x + xx::space12, right = bar.right() - xx::space12;
    if (!now.stopping) {
        const std::string_view label = now.ended.empty() ? "Stop" : "Close";
        right -= buttonWidth(pen, label, true);
        button(pen, {Act::StopGetting}, right, y, label, ButtonLook::Ghost, true);
        right -= xx::space8;
    }
    const auto text = [&](std::string_view what, const xx::TextStyle& style, gui::Argb color) {
        return pen.text({x, y, std::max(right - x, 0.0f), xx::sizeControl}, what, style, color);
    };
    if (!now.ended.empty()) {
        text(now.ended, xx::body, xx::textPrimary);
        return;
    }
    if (!narrow_) x += text("Getting pictures and videos", xx::body, xx::textPrimary) + xx::space8;
    const RectF track{x, y + 10, 94, 8};
    const float part = now.total > 0 ? static_cast<float>(std::min(now.done, now.total)) /
                                           static_cast<float>(now.total)
                                     : 0.0f;
    pen.fill(track, xx::accentTrack, 4);
    if (part > 0) pen.fill({track.x, track.y, std::max(track.w * part, 8.0f), 8}, xx::accent, 4);
    x = track.right() + xx::space8;
    std::string where = std::format("{} of {}", now.done, now.total);
    if (now.stopping) {
        where += " · Stopping after this game…";
    } else {
        if (!now.console.empty()) where += " · " + now.console;
        if (!now.title.empty()) where += std::format(" · “{}”", now.title);
    }
    text(where, xx::caption, xx::textMuted);
}

void View::drawStatus(Pen& pen) {
    pen.hline(status_.x, status_.right(), status_.y, xx::borderDefault);
    float right = status_.right() - xx::space12;
    if (!shown_.empty()) {
        slider_ = {right - 96, status_.y + 6, 96, 16};
        const float t = static_cast<float>(settings_.tileSize - 140) / 180.0f;
        const RectF thumb{slider_.x + t * (slider_.w - 16), slider_.y, 16, 16};
        const RectF track{slider_.x, slider_.y + 6, slider_.w, 4};
        pen.fill(track, xx::bgMuted, 2);
        pen.fill({track.x, track.y, thumb.x + 8 - track.x, 4}, xx::accent, 2);
        pen.fill(thumb, xx::bgApp, 8);
        pen.border(thumb, xx::accent, 8);
        if (focused({Act::TileSize})) pen.focus(thumb, 8);
        hit({Act::TileSize}, {slider_.x, status_.y, slider_.w, status_.h});
        right = slider_.x - xx::space12;
    }
    const float x = status_.x + xx::space12;
    pen.text({x, status_.y + 1, right - x, status_.h - 1}, statusLine(), xx::caption,
             xx::textMuted);
}

// --- Over the screen ---------------------------------------------------------------------------

void View::drawPopup(Pen& pen) {
    const Act from = popup_ == Popup::Sort         ? Act::Sort
                     : popup_ == Popup::Videos     ? Act::Videos
                     : popup_ == Popup::GetConsole ? Act::GetConsole
                                                   : Act::PlacePicker;
    const auto anchor = std::ranges::find_if(hits_, [&](const Hit& h) { return h.id.act == from; });
    if (anchor == hits_.end()) { // the window got wider or narrower
        popup_ = Popup::None;
        focus_ = focusBefore_;
        dirty_ = true;
        return;
    }
    struct Line {
        std::string_view label;
        std::string count;
        std::optional<Icon> icon;
        bool on = false;
    };
    std::vector<Line> lines;
    const auto choices = [&](std::span<const std::string_view> labels, std::size_t chosen) {
        for (std::size_t i = 0; i < labels.size(); ++i) {
            lines.push_back({labels[i], {}, {}, i == chosen});
        }
    };
    if (from == Act::Sort) {
        choices(kSortNames, static_cast<std::size_t>(settings_.sort));
    } else if (from == Act::Videos) {
        choices(kVideosMenu, static_cast<std::size_t>(settings_.videos));
    } else if (from == Act::GetConsole) {
        lines.push_back({kAllConsoles, {}, Icon::AllGames, get_.console.empty()});
        for (const auto* row : consolesToGet()) {
            lines.push_back({row->name, row->summary(), row->icon, row->id == get_.console});
        }
    } else {
        for (const auto& place : places_) {
            lines.push_back({place.name, place.summary(), place.icon, place.id == settings_.place});
        }
        lines.push_back({"Settings…", {}, Icon::Sliders});
        lines.push_back({"Classic menus", {}, Icon::List});
    }
    const RectF under = anchor->box;
    hits_.clear();
    hit({Act::ClosePopup}, {0, 0, width_, height_}, false);

    const float y = under.bottom() + xx::space4;
    // Rows get lower rather than not fitting the window.
    const float room = height_ - y - xx::space8 - 2 * xx::space2 - 2;
    const float row = std::clamp(room / static_cast<float>(lines.size()), 16.0f, xx::sizeControl);
    float minimumWidth = 220;
    if (from == Act::Sort) minimumWidth = 148;
    if (from == Act::PlacePicker || from == Act::GetConsole) minimumWidth = 264;
    const float width = std::max(under.w, minimumWidth);
    popupBox_ = {from == Act::Videos ? under.right() - width : under.x, y, width,
                 row * static_cast<float>(lines.size()) + 2 * xx::space2 + 2};
    pen.shadow(popupBox_, xx::radiusControl, 8, 16, 0x4D000000);
    pen.fill(popupBox_, xx::bgElevated, xx::radiusControl);
    pen.border(popupBox_, xx::borderPopup, xx::radiusControl);
    hit({Act::Nothing}, popupBox_, false);
    float at = popupBox_.y + 1 + xx::space2;
    for (std::size_t i = 0; i < lines.size(); ++i, at += row) {
        const Id id{Act::PopupItem, i};
        const RectF box{popupBox_.x + 3, at, popupBox_.w - 6, row};
        if (focus_ == id) pen.fill(box, xx::bgMuted, xx::radiusChip);
        float x = box.x + xx::space8, right = box.right() - xx::space8;
        const float iconY = at + (row - 16) / 2;
        if (lines[i].icon) {
            pen.icon(x, iconY, *lines[i].icon, xx::textMuted);
            x += xx::space24;
        }
        if (lines[i].on) {
            pen.icon(right - 16, iconY, Icon::Check, xx::textPrimary);
            right -= 24;
        }
        if (!lines[i].count.empty()) {
            const float w = pen.measure(lines[i].count, xx::caption);
            pen.text({right - w, at, w, row}, lines[i].count, xx::caption, xx::textFaint);
            right -= w + xx::space8;
        }
        pen.text({x, at, right - x, row}, lines[i].label, xx::body, xx::textPrimary);
        hit(id, box);
    }
}

RectF View::drawDialog(Pen& pen, float width, float height, bool dim) {
    hits_.clear();
    hit({Act::Nothing}, {0, 0, width_, height_}, false);
    if (dim) pen.fill({0, 0, width_, height_}, xx::backdrop);
    const RectF box{snap((width_ - width) / 2), snap(std::max((height_ - height) / 2, 0.0f)), width,
                    snap(height)};
    pen.shadow(box, xx::radiusPanel, 16, 32, 0x4D000000);
    pen.fill(box, xx::bgElevated, xx::radiusPanel);
    pen.border(box, xx::borderPopup, xx::radiusPanel);
    return box;
}

void View::drawPauseMenu(Pen& pen) {
    const float width = std::min(320.0f, width_ - 2 * xx::space8);
    const RectF box = drawDialog(pen, width, kPauseMenuHeight);
    const float x = box.x + xx::space24, room = box.w - 2 * xx::space24;
    pen.text({x, box.y + 16, room, 28}, paused_ ? paused_->title : "", xx::dialogTitle,
             xx::textPrimary);
    pen.text({x, box.y + 44, room, 16},
             paused_ && !paused_->console.empty() ? "Paused · " + paused_->console : "Paused",
             xx::caption, xx::textMuted);
    float y = box.y + 72;
    for (std::size_t i = 0; i < kPauseItems.size(); ++i, y += xx::sizeControlLarge) {
        const Id id{Act::PauseItem, i};
        const RectF row{box.x + xx::space16, y, box.w - 2 * xx::space16, xx::sizeControlLarge};
        if (focus_ == id) pen.fill(row, xx::bgMuted, xx::radiusChip);
        const std::string_view key = i == 0   ? "Esc"
                                     : i == 1 ? saveShortcut_
                                     : i == 2 ? std::string_view(loadShortcut_)
                                              : std::string_view{};
        const float w = pen.measure(key, xx::caption);
        pen.text({row.x + xx::space8, y, row.w - 3 * xx::space8 - w, row.h}, kPauseItems[i],
                 xx::body, xx::textPrimary);
        pen.text({row.right() - xx::space8 - w, y, w, row.h}, key, xx::caption, xx::textMuted);
        hit(id, row);
    }
}

float View::segmentsWidth(const Pen& pen, std::span<const std::string_view> labels) const {
    float width = 2 * xx::space2;
    for (const auto label : labels) {
        width += std::ceil(pen.measure(label, xx::bodyStrong)) + 2 * xx::space8 + 2;
    }
    return width;
}

float View::segments(Pen& pen, float x, float y, Act act, std::span<const std::string_view> labels,
                     std::size_t chosen) {
    const float width = segmentsWidth(pen, labels);
    pen.fill({x, y, width, 28}, xx::bgMuted, xx::radiusPanel);
    float at = x + xx::space2;
    for (std::size_t i = 0; i < labels.size(); ++i) {
        const Id id{act, i};
        const float w = std::ceil(pen.measure(labels[i], xx::bodyStrong)) + 2 * xx::space8 + 2;
        const RectF box{at, y + xx::space2, w, 24};
        const bool on = i == chosen;
        if (on) {
            pen.fill(box, xx::borderInput, xx::radiusControl);
            pen.border(box, xx::borderInput, xx::radiusControl);
        }
        pen.text(box, labels[i], xx::bodyStrong,
                 on || hovered(id) ? xx::textPrimary : xx::textMuted, Align::Centre);
        if (focused(id)) pen.focus(box, xx::radiusControl);
        hit(id, box);
        at += w;
    }
    return width;
}

void View::toggle(Pen& pen, Id id, float x, float y, std::string_view label, bool on) {
    const RectF track{x, y + 1, 32, 18};
    pen.fill(track, on ? xx::accent : xx::bgMuted, 9);
    pen.fill({on ? track.right() - 17 : track.x + 1, track.y + 1, 16, 16}, xx::textPrimary, 8);
    if (focused(id)) pen.focus(track, 9);
    const float w = std::ceil(pen.measure(label, xx::bodyStrong));
    pen.text({track.right() + xx::space8, y, w + 1, 20}, label, xx::bodyStrong, xx::textPrimary);
    hit(id, {x, y, track.w + xx::space8 + w, 20});
}

void View::checkbox(Pen& pen, Id id, float x, float y, std::string_view label, bool on) {
    const RectF box{x, y + 6, 16, 16};
    pen.fill(box, on ? xx::accent : xx::bgField, xx::radiusChip);
    if (on)
        pen.icon(box.x + 1, box.y + 1, Icon::Check, xx::onAccent, xx::sizeIconSmall);
    else
        pen.border(box, xx::borderInput, xx::radiusChip);
    if (focused(id)) pen.focus(box, xx::radiusChip);
    const float w = std::ceil(pen.measure(label, xx::bodyStrong));
    pen.text({x + xx::space24, y, w + 1, xx::sizeControl}, label, xx::bodyStrong, xx::textPrimary);
    hit(id, {x, y, xx::space24 + w, xx::sizeControl});
}

void View::drawGetMedia(Pen& pen) {
    constexpr std::string_view kAbout =
        "retroZ runs your copy of Skyscraper, which looks each game up online. The results are "
        "kept in retroZ’s own folder, not with your games.";
    const float width = std::min(480.0f, width_ - 2 * xx::space8);
    const float inner = width - 2 * xx::space24;
    const float about =
        static_cast<float>(pen.wrap(kAbout, xx::body, inner).size()) * xx::body.line;

    std::size_t cloud = 0;
    const std::size_t count = toGet(get_, &cloud).size();
    std::string note = !get_.pictures && !get_.videos ? "Choose pictures, videos or both."
                       : count > 0 ? games(count) + (count == 1 ? ", about 20 seconds."
                                                                : ", about 20 seconds each.")
                       : cloud > 0 ? ""
                                   : "There is nothing left to get.";
    if (cloud > 0 && (get_.pictures || get_.videos)) {
        if (!note.empty()) note += " ";
        note += std::format("{} in the cloud can’t be looked up without downloading {}.",
                            games(cloud), cloud == 1 ? "it" : "them");
    }

    constexpr float kNote = 32; // two lines, so that the dialog keeps its size
    const RectF box =
        drawDialog(pen, width,
                   2 * xx::space24 + 28 + xx::space8 + about + xx::space16 + 4 * xx::sizeControl +
                       xx::space12 + xx::space8 + kNote + xx::space12 + xx::sizeControl);
    const float x = box.x + xx::space24, right = x + inner;
    float y = box.y + xx::space24;
    pen.text({x, y, inner, 28}, "Get pictures and videos", xx::dialogTitle, xx::textPrimary);
    y += 28 + xx::space8;
    y += pen.paragraph(x, y, inner, kAbout, xx::body, xx::textMuted) + xx::space16;
    const auto* chosen = get_.console.empty() ? nullptr : ui::console(get_.console);
    selectBox(pen, {Act::GetConsole}, {x, y, std::min(240.0f, inner), xx::sizeControl},
              chosen ? chosen->name : kAllConsoles);
    y += xx::sizeControl + xx::space12;
    checkbox(pen, {Act::GetPictures}, x, y, "Screenshots and covers", get_.pictures);
    y += xx::sizeControl;
    checkbox(pen, {Act::GetVideos}, x, y, "Videos, which take the most time and space",
             get_.videos);
    y += xx::sizeControl;
    checkbox(pen, {Act::GetMissing}, x, y, "Only games that don’t have them yet", get_.onlyMissing);
    y += xx::sizeControl + xx::space8;
    pen.paragraph(x, y, inner, note, xx::caption, xx::textMuted);
    y += kNote + xx::space12;
    const float start = right - buttonWidth(pen, "Start");
    button(pen, {Act::CancelGet}, start - xx::space8 - buttonWidth(pen, "Cancel"), y, "Cancel",
           ButtonLook::Outline);
    if (count > 0) {
        button(pen, {Act::StartGet}, start, y, "Start", ButtonLook::Primary);
    } else {
        const RectF off{start, y, right - start, xx::sizeControl};
        pen.fill(off, xx::bgMuted, xx::radiusControl);
        pen.text(off, "Start", xx::bodyStrong, xx::textFaint, Align::Centre);
    }
}

void View::drawSettings(Pen& pen) {
    const float width = std::min(560.0f, width_ - 2 * xx::space8);
    const float inner = width - 2 * xx::space24;
    const auto& folders = settings_.folders;

    // Everything but the folders' rows has a set height; they take what the window leaves.
    constexpr std::string_view kNote =
        "Video, sound, input and core settings are in the classic menus.";
    const float buttons =
        buttonWidth(pen, "Classic menus") + xx::space12 + buttonWidth(pen, "Done");
    const bool beside = inner - buttons - xx::space12 >= 120;
    const float noteWidth = beside ? inner - buttons - xx::space12 : inner;
    const float noteHeight =
        static_cast<float>(pen.wrap(kNote, xx::caption, noteWidth).size()) * 16;
    const float last =
        beside ? std::max(noteHeight, xx::sizeControl) : noteHeight + xx::space8 + xx::sizeControl;
    // Below the videos' choices: the sound, or why nothing plays.
    const std::string_view stopped =
        !videosAvailable_ ? "This copy of retroZ came without retroz-video, so it shows pictures."
        : still_          ? "Your system asks for less motion, so pictures are shown instead."
                          : "";
    const float videosNote =
        stopped.empty() ? 20
                        : static_cast<float>(pen.wrap(stopped, xx::caption, inner).size()) * 16;
    const float top = 2 * xx::space24 + 28 + xx::space16 + 28 + xx::space8 + 28 + xx::space16;
    const float videos = (videosAvailable_ ? 28 + xx::space8 : 0) + videosNote + xx::space16;
    const float dataFolder = actions_.showDataFolder ? xx::sizeControl + xx::space8 : 0;
    const float size = 28 + xx::space16 + dataFolder;
    // How many games want pictures, or why none can be got.
    const bool getting = getting_ && getting_->ended.empty();
    const std::size_t without = toGet({{}, true, false, true}).size();
    const std::string media =
        getting       ? "They are being looked up now."
        : !scraper_   ? "Skyscraper, which gets them, isn’t installed."
        : without > 0 ? games(without) + (without == 1 ? " has no pictures." : " have no pictures.")
                      : "Every game has pictures.";
    const std::string_view get = scraper_ ? "Get pictures and videos…" : "How to get it…";
    const float mediaHeight = items_.empty() ? 0 : 28 + xx::space16;
    // In a low window, the headings are beside their choices.
    const float roomy =
        top + 28 + videos + (items_.empty() ? 0.0f : 28.0f) + mediaHeight + 28 + size + last;
    const bool low = roomy + xx::sizeControl > height_ - 2 * xx::space8 && inner >= 440;
    const float fixed =
        low ? top + (videosAvailable_ ? 0.0f : 28.0f) + videos + mediaHeight + size + last : roomy;
    const auto most = static_cast<std::size_t>(
        std::max((height_ - 2 * xx::space8 - fixed) / xx::sizeControl, 1.0f));
    const std::size_t rows = std::min(std::max<std::size_t>(folders.size(), 1), most);
    const RectF box = drawDialog(pen, width, fixed + static_cast<float>(rows) * xx::sizeControl);

    const float x = box.x + xx::space24, right = x + inner;
    float y = box.y + xx::space24;
    pen.text({x, y, inner, 28}, "Library settings", xx::dialogTitle, xx::textPrimary);
    y += 28 + xx::space16;
    pen.text({x, y, inner, 20}, "Folders", xx::bodyStrong, xx::textPrimary);
    if (rows < folders.size()) {
        pen.text({x, y, inner, 20}, std::format("{} of {} shown", rows, folders.size()),
                 xx::caption, xx::textMuted, Align::Right);
    }
    y += 28;
    if (folders.empty()) {
        pen.text({x, y, inner, xx::sizeControl}, "None yet.", xx::caption, xx::textMuted);
        y += xx::sizeControl;
    }
    for (std::size_t i = 0; i < std::min(rows, folders.size()); ++i, y += xx::sizeControl) {
        pen.text({x, y, inner - xx::sizeControl - xx::space12, xx::sizeControl}, folders[i],
                 xx::caption, xx::textPrimary);
        iconButton(pen, {Act::RemoveFolder, i}, right - xx::sizeControl, y, Icon::Close);
    }
    y += xx::space8;
    const float add =
        button(pen, {Act::AddFolder}, x, y, "Add folder…", ButtonLook::Secondary, true);
    if (!folders.empty()) {
        const float scan = button(pen, {Act::Scan}, x + add + xx::space8, y, "Look again",
                                  ButtonLook::Outline, true);
        const float at = x + add + scan + 2 * xx::space8 + xx::space4;
        pen.text({at, y, right - at, xx::sizeControl},
                 scanning_ ? std::string("Looking for games…") : games(items_.size()), xx::caption,
                 xx::textMuted);
    }
    y += 28 + xx::space16;

    // A heading, and where what belongs to it starts.
    constexpr float kBeside = 144;
    const auto heading = [&](std::string_view label, bool above) {
        pen.text({x, above ? y : y + 4, inner, 20}, label, xx::bodyStrong, xx::textPrimary);
        if (above) y += 28;
        return above ? x : x + kBeside;
    };
    const float videosX = heading("Play videos for", !low || !videosAvailable_);
    if (videosAvailable_) {
        const std::span<const std::string_view> labels =
            videosX + segmentsWidth(pen, kVideosFor) <= right ? kVideosFor : kVideosForShort;
        segments(pen, videosX, y, Act::VideosFor, labels,
                 static_cast<std::size_t>(settings_.videos));
        y += 28 + xx::space8;
    }
    if (stopped.empty()) {
        toggle(pen, {Act::VideoSound}, videosX, y, "Play the selected video’s sound",
               settings_.videoSound);
    } else {
        pen.paragraph(x, y, inner, stopped, xx::caption, xx::textMuted);
    }
    y += videosNote + xx::space16;

    if (!items_.empty()) {
        const float mediaX = heading("Pictures and videos", !low);
        const float mediaRight = getting ? right : right - buttonWidth(pen, get, true);
        const float room = mediaRight - xx::space12 - mediaX;
        if (room >= 80) {
            const float lines = static_cast<float>(pen.wrap(media, xx::caption, room).size());
            pen.paragraph(mediaX, y + 14 - lines * 8, room, media, xx::caption, xx::textMuted);
        }
        if (!getting) {
            button(pen, {Act::GetMedia}, room >= 80 ? mediaRight : mediaX, y, get,
                   ButtonLook::Secondary, true);
        }
        y += mediaHeight;
    }

    const float sizeX = heading("Interface size", !low);
    segments(pen, sizeX, y, Act::InterfaceSize, kInterfaceSizes,
             static_cast<std::size_t>(
                 std::ranges::find(kInterfaceSizes, std::format("{}%", settings_.interfaceSize)) -
                 kInterfaceSizes.begin()));
    y += 28 + xx::space16;
    if (actions_.showDataFolder) {
        button(pen, {Act::DataFolder}, x, y, "Data folder…", ButtonLook::Outline);
        y += dataFolder;
    }
    pen.paragraph(x, beside ? y + (last - noteHeight) / 2 : y, noteWidth, kNote, xx::caption,
                  xx::textMuted);
    if (beside)
        y += (last - xx::sizeControl) / 2;
    else
        y += noteHeight + xx::space8;
    const float at = right - buttons;
    const float classic = button(pen, {Act::Classic}, at, y, "Classic menus", ButtonLook::Outline);
    button(pen, {Act::CloseSettings}, at + classic + xx::space12, y, "Done", ButtonLook::Primary);
}

void View::drawPrompt(Pen& pen) {
    const auto& prompt = *prompt_;
    const float width = std::min(440.0f, width_ - 2 * xx::space8);
    const float inner = width - 2 * xx::space24;
    const auto heightOf = [&](std::string_view text, const xx::TextStyle& style) {
        return static_cast<float>(pen.wrap(text, style, inner).size()) * style.line;
    };
    const float message = heightOf(prompt.message, xx::body);
    const auto count = static_cast<float>(prompt.buttons.size());
    const float actions = prompt.stacked ? count * xx::sizeControlLarge : xx::sizeControl;
    const RectF box =
        drawDialog(pen, width,
                   2 * xx::space24 + heightOf(prompt.title, xx::dialogTitle) +
                       (message > 0 ? xx::space8 + message : 0) + xx::space16 + actions);
    const float x = box.x + xx::space24;
    float y = box.y + xx::space24;
    y += pen.paragraph(x, y, inner, prompt.title, xx::dialogTitle, xx::textPrimary);
    if (message > 0) {
        y += xx::space8;
        y += pen.paragraph(x, y, inner, prompt.message, xx::body, xx::textMuted);
    }
    y += xx::space16;
    if (prompt.stacked) {
        for (std::size_t i = 0; i < prompt.buttons.size(); ++i, y += xx::sizeControlLarge) {
            const Id id{Act::PromptButton, i};
            const RectF row{x - xx::space8, y, inner + 2 * xx::space8, xx::sizeControlLarge};
            if (focus_ == id || hovered(id)) pen.fill(row, xx::bgMuted, xx::radiusChip);
            pen.text({x, y, inner, row.h}, prompt.buttons[i].label, xx::body, xx::textPrimary);
            hit(id, row);
        }
        return;
    }
    float at = x + inner - xx::space8 * (count - 1);
    for (const auto& b : prompt.buttons) at -= buttonWidth(pen, b.label);
    for (std::size_t i = 0; i < prompt.buttons.size(); ++i) {
        at += button(pen, {Act::PromptButton, i}, at, y, prompt.buttons[i].label,
                     i + 1 == prompt.buttons.size() ? ButtonLook::Primary : ButtonLook::Outline) +
              xx::space8;
    }
}

} // namespace retroz::library::ui
