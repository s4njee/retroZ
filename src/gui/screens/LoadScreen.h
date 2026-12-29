// LOAD GAME (window 1): DisplayGUILoad, DisplayGUIConfirmClick(2), GUILoadKeys, GUILoadData.
// Copyright (C) 1997-2007 ZSNES Team; C++ port for retroZ. GPL-2.0-only (see
// assets/zsnes/PROVENANCE.md).
#pragma once

#include "gui/Screen.h"
#include "gui/screens/FileList.h"
#include "library/FileWork.h"

#include <string>
#include <variant>

namespace retroz::gui {

class LoadScreen final : public Screen {
public:
    LoadScreen() : Screen(WindowId::Load) {}

    std::string_view title() const override { return "LOAD GAME"; }
    void opened(Gui& gui) override;
    void closed(Gui& gui) override;
    void tick(Gui& gui) override;
    void draw(Gui& gui, Painter& p) override;
    void click(Gui& gui, int x, int y) override;
    void drag(Gui& gui, int x, int y) override;
    void buttonReleased(Gui& gui, int id) override;
    void key(Gui& gui, GuiKey key, char character, char upper) override;

    // For tests.
    const DirListing& listing() const { return list_; }
    int fileCursor() const { return cursor_; }
    int fileView() const { return view_; }
    int dirCursor() const { return dirCursor_; }
    int dirView() const { return dirView_; }
    bool dirPaneActive() const { return dirPane_; }
    const std::string& typed() const { return typed_; }

private:
    // One of the two scrolling lists (files, directories).
    struct Pane {
        int& view;
        int& cursor;
        int entries;
    };
    Pane files() { return {view_, cursor_, static_cast<int>(list_.names.size())}; }
    Pane dirs() { return {dirView_, dirCursor_, static_cast<int>(list_.dirs.size())}; }

    struct TypedFile {
        std::filesystem::path path;
        bool remember = false;
    };
    // A typed prefix which didn't name a file or directory uses the highlighted entry.
    using BrowseResult = std::variant<std::monostate, DirListing, TypedFile>;
    void browse(Gui& gui, library::FileWork<BrowseResult>::Work work);
    void applyBrowse(Gui& gui, BrowseResult result);
    void refresh(Gui& gui); // GetLoadData
    void refresh(Gui& gui, std::filesystem::path dir);
    void chooseEntry(Gui& gui); // GUILoadData
    void enterTyped(Gui& gui);  // GUILoadManualDir
    void changeDir(Gui& gui, const std::filesystem::path& dir);
    void loadFile(Gui& gui, std::size_t index);
    std::filesystem::path selectedFile() const;
    bool navigate(GuiKey key); // GUILoadKeysNavigate
    void jump();               // GUILoadKeysJumpTo

    // Scroll-bar and list mouse handling.
    bool slideBarPress(Gui& gui, int x, int y, int barX, Pane pane,
                       const Painter::ScrollMetrics& m);
    bool slideBarDrag(Gui& gui, int x, int y, int barX, Pane pane, bool dirPane, int holdBase);
    bool listDrag(Gui& gui, int x, int y, int x1, int x2, Pane pane);
    bool listPress(Gui& gui, int x, int y, int x1, int x2, Pane pane, bool dirPane);
    void scrollUp(Gui& gui, Pane pane);
    void scrollDown(Gui& gui, Pane pane);
    void scrollTimers(Gui& gui);

    DirListing list_;
    library::FileWork<BrowseResult> browse_;
    int view_ = 0, cursor_ = 0, dirView_ = 0, dirCursor_ = 0; // GUIcurrent*loc
    bool dirPane_ = false;                                    // GUIcurrentfilewin
    std::string typed_;                                       // GUILoadTextA
    int arrowHeld_ = 0;                                       // GUICHold
    Painter::ScrollMetrics fileBar_, dirBar_;                 // GUILStA, GUILStB
    // GUIdispmode / GUIlast*: dragging a scroll thumb.
    bool thumbDrag_ = false;
    int lastY_ = 0, lastBelow_ = 0, lastCursor_ = 0, lastView_ = 0;
    // GUIDClCWin / GUIDClCEntry: what the last click hit, for double clicks.
    bool lastClickDirPane_ = false;
    int lastClickEntry_ = -1;
};

} // namespace retroz::gui
