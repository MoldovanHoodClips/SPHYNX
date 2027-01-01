// Sphynx in a window. It reuses all the code from the menu version.
#define SPHYNX_GUI
#include "main.cpp"
#include "profiles.h"
#include "playtime.h"

#include <commdlg.h>
#include <objidl.h>
#include <algorithm>
#include <thread>
// GDI+ loads PNG images. It expects min and max, which NOMINMAX turned off.
namespace Gdiplus {
using std::max;
using std::min;
}
#include <gdiplus.h>
#include <dwmapi.h>
#include <uxtheme.h>
#pragma comment(lib, "gdiplus.lib")
#pragma comment(lib, "dwmapi.lib")
#pragma comment(lib, "uxtheme.lib")
// Use the modern Windows controls, which the dark dropdowns need.
#pragma comment(linker, "\"/manifestdependency:type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")

// The theme. Change these to match your logo (red, green, blue from 0 to 255).
const COLORREF BACKGROUND = RGB(24, 24, 28);
const COLORREF FIELD = RGB(40, 40, 46);
const COLORREF BUTTON = RGB(52, 52, 62);
const COLORREF PRESSED = RGB(120, 90, 220);
const COLORREF LETTERS = RGB(235, 235, 240);
const COLORREF FADED = RGB(125, 125, 135);
HBRUSH backgroundBrush, fieldBrush;
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "comdlg32.lib")

// Each button and list needs its own number.
enum { LAUNCH = 1, REJOIN, CURSOR_LIST, FONT_LIST, RESTORE,
       SMOOTHING, TEXTURES, LEVEL, ENGINE, NO_GRASS, GRAY_SKY,  // FastFlags
       SLOT, LINK, NAME, SAVE_GAME,
       CURSOR_APPLY, FONT_APPLY, PLAYTIME, PROFILE, PROFILE_LOAD, PROFILE_SAVE,
       GAME };  // games are GAME, GAME+1, GAME+2

std::vector<fs::path> cursors, fonts;
std::vector<Game> games;
HWND cursorList, fontList;
HWND smoothing, textures, level, engine, noGrass, graySky;
HWND slotList, linkBox, nameBox, gameButtons[3];
const char* ENGINES[] = {"D3D11", "Vulkan", "OpenGL"};
HWND profileList, totalLabel;
fs::path cursorFile, fontFile;  // what is being previewed, empty for Roblox default
Gdiplus::Bitmap* cursorImage = nullptr;
Gdiplus::PrivateFontCollection* previewFonts = nullptr;
Gdiplus::Image* logo = nullptr;
const int LOGO = 110;  // room at the top for the logo

// sphynxlogo.png sits next to the app. Without it, the window still works.
void loadLogo(HWND window) {
    wchar_t exe[MAX_PATH];
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    fs::path file = fs::path(exe).parent_path() / "sphynxlogo.png";
    if (!fs::exists(file)) return;

    auto* image = new Gdiplus::Bitmap(file.c_str());
    if (image->GetLastStatus() != Gdiplus::Ok) {
        delete image;
        return;
    }
    logo = image;
    HICON icon = nullptr;
    if (image->GetHICON(&icon) == Gdiplus::Ok) {
        SendMessageW(window, WM_SETICON, ICON_BIG, reinterpret_cast<LPARAM>(icon));
        SendMessageW(window, WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(icon));
    }
}

// Draw the logo centered, 100 x 100.
void paint(HWND window) {
    PAINTSTRUCT paintInfo;
    HDC screen = BeginPaint(window, &paintInfo);
    if (logo) {
        Gdiplus::Graphics graphics(screen);
        graphics.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
        graphics.DrawImage(logo, 290, 10, 100, 100);
    }
    {
        Gdiplus::Graphics graphics(screen);
        Gdiplus::SolidBrush box(Gdiplus::Color(255, 90, 90, 100));  // gray shows light and dark cursors
        Gdiplus::SolidBrush ink(Gdiplus::Color(255, 235, 235, 240));
        graphics.FillRectangle(&box, 20, LOGO + 144, 90, 90);

        if (cursorImage && cursorImage->GetLastStatus() == Gdiplus::Ok) {
            int width = std::min<int>(cursorImage->GetWidth(), 90);
            int height = std::min<int>(cursorImage->GetHeight(), 90);
            graphics.DrawImage(cursorImage, 20 + (90 - width) / 2, LOGO + 144 + (90 - height) / 2, width, height);
        }

        Gdiplus::FontFamily family;
        int found = 0;
        if (previewFonts) previewFonts->GetFamilies(1, &family, &found);
        Gdiplus::FontFamily plain(L"Segoe UI");
        Gdiplus::Font sample(found ? &family : &plain, 22, Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        const wchar_t* words = fontFile.empty() ? L"Roblox default" : found ? L"Sphynx 123 abc" : L"No preview";
        graphics.DrawString(words, -1, &sample, Gdiplus::PointF(125.0f, LOGO + 174.0f), &ink);
    }
    EndPaint(window, &paintInfo);
}

HWND add(HWND window, const wchar_t* type, const std::wstring& text, DWORD style, int id, int x, int y, int width, int height) {
    HWND control = CreateWindowW(type, text.c_str(), WS_CHILD | WS_VISIBLE | style, x, y, width, height, window,
                                 reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), nullptr, nullptr);
    SendMessageW(control, WM_SETFONT, reinterpret_cast<WPARAM>(GetStockObject(DEFAULT_GUI_FONT)), TRUE);
    return control;
}

void addChoice(HWND list, const std::wstring& text) {
    SendMessageW(list, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(text.c_str()));
}

// A dropdown with a label on its left. "Default" is always the first choice.
HWND flagList(HWND window, const wchar_t* label, int id, int y, const std::vector<std::wstring>& choices) {
    add(window, L"STATIC", label, 0, 0, 360, y + 4, 100, 20);
    HWND list = add(window, L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL, id, 470, y, 190, 250);
    SetWindowTheme(list, L"DarkMode_CFD", nullptr);
    addChoice(list, L"Default");
    for (const auto& choice : choices) addChoice(list, choice);
    return list;
}

HWND checkBox(HWND window, const wchar_t* label, int id, int y) {
    HWND box = add(window, L"BUTTON", label, BS_AUTOCHECKBOX, id, 360, y, 300, 22);
    SetWindowTheme(box, L"", L"");  // lets the text be light
    return box;
}

void select(HWND list, int index) {
    SendMessageW(list, CB_SETCURSEL, index, 0);
}

int selected(HWND list) {
    return static_cast<int>(SendMessageW(list, CB_GETCURSEL, 0, 0));
}

bool checked(HWND box) {
    return SendMessageW(box, BM_GETCHECK, 0, 0) == BST_CHECKED;
}

// Show what is already saved.
void showFlags() {
    Flags flags = loadFlags();
    const std::string samples = flags["FIntDebugForceMSAASamples"];
    select(smoothing, samples == "1" ? 1 : samples == "2" ? 2 : samples == "4" ? 3 : 0);
    select(textures, 0);
    select(level, 0);
    select(engine, 0);
    for (int i = 0; i < 4; ++i) {
        if (flags["DFIntTextureQualityOverride"] == std::to_string(i)) select(textures, i + 1);
    }
    for (int i = 1; i <= 21; ++i) {
        if (flags["DFIntDebugFRMQualityLevelOverride"] == std::to_string(i)) select(level, i);
    }
    for (int i = 0; i < 3; ++i) {
        if (flags["FFlagDebugGraphicsPrefer" + std::string(ENGINES[i])] == "True") select(engine, i + 1);
    }
    SendMessageW(noGrass, BM_SETCHECK, flags["FIntFRMMaxGrassDistance"] == "0" ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(graySky, BM_SETCHECK, flags["FFlagDebugSkyGray"] == "True" ? BST_CHECKED : BST_UNCHECKED, 0);
}

void buildFlags(HWND window) {
    add(window, L"STATIC", L"FastFlags", 0, 0, 360, LOGO + 0, 200, 18);
    std::vector<std::wstring> levels;
    for (int i = 1; i <= 21; ++i) levels.push_back(std::to_wstring(i));
    smoothing = flagList(window, L"Anti-aliasing", SMOOTHING, LOGO + 20, {L"1", L"2", L"4"});
    textures = flagList(window, L"Texture quality", TEXTURES, LOGO + 56, {L"0", L"1", L"2", L"3"});
    level = flagList(window, L"Graphics level", LEVEL, LOGO + 92, levels);
    engine = flagList(window, L"Graphics engine", ENGINE, LOGO + 128, {L"Direct3D 11", L"Vulkan", L"OpenGL"});
    noGrass = checkBox(window, L"Turn off grass", NO_GRASS, LOGO + 164);
    graySky = checkBox(window, L"Gray sky", GRAY_SKY, LOGO + 190);

    showFlags();
}

// Rebuild the saved flags from what the controls show.
void changeFlags() {
    Flags flags = loadFlags();
    for (const char* name : {"FIntDebugForceMSAASamples", "DFFlagTextureQualityOverrideEnabled",
                             "DFIntTextureQualityOverride", "DFIntDebugFRMQualityLevelOverride",
                             "FIntFRMMinGrassDistance", "FIntFRMMaxGrassDistance", "FFlagDebugSkyGray",
                             "FFlagDebugGraphicsPreferD3D11", "FFlagDebugGraphicsPreferVulkan",
                             "FFlagDebugGraphicsPreferOpenGL"}) {
        flags.erase(name);
    }
    if (selected(smoothing) > 0) flags["FIntDebugForceMSAASamples"] = std::to_string(1 << (selected(smoothing) - 1));
    if (selected(textures) > 0) {
        flags["DFFlagTextureQualityOverrideEnabled"] = "True";
        flags["DFIntTextureQualityOverride"] = std::to_string(selected(textures) - 1);
    }
    if (selected(level) > 0) flags["DFIntDebugFRMQualityLevelOverride"] = std::to_string(selected(level));
    if (selected(engine) > 0) flags["FFlagDebugGraphicsPrefer" + std::string(ENGINES[selected(engine) - 1])] = "True";
    if (checked(noGrass)) {
        flags["FIntFRMMinGrassDistance"] = "0";
        flags["FIntFRMMaxGrassDistance"] = "0";
    }
    if (checked(graySky)) flags["FFlagDebugSkyGray"] = "True";

    if (flags.empty()) {
        clearFlags(findRoblox());
    } else {
        saveFlags(flags);
        applyFlags(findRoblox());
    }
}

void buildGameEditor(HWND window) {
    add(window, L"STATIC", L"Change a game slot", 0, 0, 360, LOGO + 232, 200, 18);
    add(window, L"STATIC", L"Slot", 0, 0, 360, LOGO + 258, 100, 20);
    slotList = add(window, L"COMBOBOX", L"", CBS_DROPDOWNLIST, SLOT, 470, LOGO + 254, 190, 120);
    SetWindowTheme(slotList, L"DarkMode_CFD", nullptr);
    for (const wchar_t* number : {L"1", L"2", L"3"}) addChoice(slotList, number);
    select(slotList, 0);
    add(window, L"STATIC", L"Link or place ID", 0, 0, 360, LOGO + 294, 105, 20);
    linkBox = add(window, L"EDIT", L"", WS_BORDER | ES_AUTOHSCROLL, LINK, 470, LOGO + 290, 190, 24);
    add(window, L"STATIC", L"Name", 0, 0, 360, LOGO + 330, 100, 20);
    nameBox = add(window, L"EDIT", L"", WS_BORDER | ES_AUTOHSCROLL, NAME, 470, LOGO + 326, 190, 24);
    add(window, L"BUTTON", L"Save game", BS_OWNERDRAW, SAVE_GAME, 470, LOGO + 362, 190, 30);
}

void saveSlot() {
    wchar_t link[512] = L"", name[64] = L"";
    GetWindowTextW(linkBox, link, 512);
    GetWindowTextW(nameBox, name, 64);
    int slot = selected(slotList);
    storeGame(games, slot, link, name);

    std::wstring label(games[slot].name.begin(), games[slot].name.end());
    SetWindowTextW(gameButtons[slot], label.c_str());
    EnableWindow(gameButtons[slot], TRUE);
    SetWindowTextW(linkBox, L"");
    SetWindowTextW(nameBox, L"");
}

// Windows can't recolor normal buttons, so we draw them ourselves.
void drawButton(const DRAWITEMSTRUCT& item) {
    bool pressed = item.itemState & ODS_SELECTED;
    HBRUSH brush = CreateSolidBrush(pressed ? PRESSED : BUTTON);
    FillRect(item.hDC, &item.rcItem, brush);
    DeleteObject(brush);

    wchar_t text[128] = L"";
    GetWindowTextW(item.hwndItem, text, 128);
    SetBkMode(item.hDC, TRANSPARENT);
    SetTextColor(item.hDC, (item.itemState & ODS_DISABLED) ? FADED : LETTERS);
    SelectObject(item.hDC, GetStockObject(DEFAULT_GUI_FONT));
    RECT area = item.rcItem;
    DrawTextW(item.hDC, text, -1, &area, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
}

// Returns "" if the person presses Cancel.
std::wstring pickFile(HWND window, const wchar_t* filter) {
    wchar_t path[MAX_PATH] = L"";
    OPENFILENAMEW dialog{};
    dialog.lStructSize = sizeof(dialog);
    dialog.hwndOwner = window;
    dialog.lpstrFilter = filter;
    dialog.lpstrFile = path;
    dialog.nMaxFile = MAX_PATH;
    dialog.Flags = OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR;
    return GetOpenFileNameW(&dialog) ? path : L"";
}

void build(HWND window) {
    add(window, L"BUTTON", L"Launch Roblox", BS_OWNERDRAW, LAUNCH, 20, LOGO + 20, 145, 36);
    add(window, L"BUTTON", L"Rejoin last server", BS_OWNERDRAW, REJOIN, 175, LOGO + 20, 145, 36);

    add(window, L"STATIC", L"Cursor", 0, 0, 20, LOGO + 76, 60, 20);
    cursorList = add(window, L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL, CURSOR_LIST, 90, LOGO + 72, 160, 200);
    add(window, L"BUTTON", L"Apply", BS_OWNERDRAW, CURSOR_APPLY, 260, LOGO + 72, 60, 24);
    SetWindowTheme(cursorList, L"DarkMode_CFD", nullptr);
    cursors = findPresets();
    for (const auto& preset : cursors) addChoice(cursorList, preset.filename().wstring());
    addChoice(cursorList, L"My own image...");
    addChoice(cursorList, L"Roblox default");

    add(window, L"STATIC", L"Font", 0, 0, 20, LOGO + 112, 60, 20);
    fontList = add(window, L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL, FONT_LIST, 90, LOGO + 108, 160, 200);
    add(window, L"BUTTON", L"Apply", BS_OWNERDRAW, FONT_APPLY, 260, LOGO + 108, 60, 24);
    SetWindowTheme(fontList, L"DarkMode_CFD", nullptr);
    fonts = findFonts();
    for (const auto& font : fonts) addChoice(fontList, font.stem().wstring());
    addChoice(fontList, L"My own file...");
    addChoice(fontList, L"Roblox default");

    add(window, L"STATIC", L"My games", 0, 0, 20, LOGO + 254, 100, 20);
    games = loadGames();
    for (int i = 0; i < 3; ++i) {
        bool empty = games[i].place.empty();
        std::wstring name = empty ? L"(empty)" : std::wstring(games[i].name.begin(), games[i].name.end());
        HWND button = add(window, L"BUTTON", name, BS_OWNERDRAW, GAME + i, 20, LOGO + 276 + i * 36, 300, 30);
        if (empty) EnableWindow(button, FALSE);
        gameButtons[i] = button;
    }

    add(window, L"BUTTON", L"Restore originals", BS_OWNERDRAW, RESTORE, 20, LOGO + 396, 300, 30);
}

// Waiting for Roblox (for Discord) runs on a second thread, so the window stays usable.
void startRoblox() {
    std::thread([] {
        try {
            play();
        } catch (const std::exception& error) {
            MessageBoxA(nullptr, error.what(), "Sphynx", MB_ICONERROR);
        }
    }).detach();
}

void clearCursorPreview() {
    delete cursorImage;
    cursorImage = nullptr;
}

void clearFontPreview() {
    delete previewFonts;
    previewFonts = nullptr;
}

void previewCursor(HWND window) {
    std::size_t choice = static_cast<std::size_t>(selected(cursorList));
    clearCursorPreview();
    cursorFile.clear();
    if (choice < cursors.size()) {
        cursorFile = cursors[choice] / "ArrowCursor.png";
    } else if (choice == cursors.size()) {
        cursorFile = pickFile(window, L"PNG images\0*.png\0");
        if (cursorFile.empty()) select(cursorList, -1);
    }
    if (!cursorFile.empty()) cursorImage = new Gdiplus::Bitmap(cursorFile.c_str());
    InvalidateRect(window, nullptr, TRUE);
}

void previewFont(HWND window) {
    std::size_t choice = static_cast<std::size_t>(selected(fontList));
    clearFontPreview();
    fontFile.clear();
    if (choice < fonts.size()) {
        fontFile = fonts[choice];
    } else if (choice == fonts.size()) {
        fontFile = pickFile(window, L"Fonts\0*.ttf;*.otf\0");
        if (fontFile.empty()) select(fontList, -1);
    }
    if (!fontFile.empty()) {
        previewFonts = new Gdiplus::PrivateFontCollection();
        previewFonts->AddFontFile(fontFile.c_str());
    }
    InvalidateRect(window, nullptr, TRUE);
}

void applyCursor(HWND window) {
    int choice = selected(cursorList);
    if (choice < 0) return;
    std::size_t index = static_cast<std::size_t>(choice);
    if (index < cursors.size()) setCursorPreset(findRoblox(), cursors[index]);
    else if (index == cursors.size()) setCursor(findRoblox(), cursorFile);
    else defaultCursor(findRoblox());
    MessageBoxW(window, L"Cursor changed. Restart Roblox to see it.", L"Sphynx", MB_OK);
}

void applyFont(HWND window) {
    int choice = selected(fontList);
    if (choice < 0) return;
    if (fontFile.empty()) defaultFont(findRoblox());
    else setFont(findRoblox(), fontFile);
    MessageBoxW(window, L"Font changed. Restart Roblox to see it.", L"Sphynx", MB_OK);
}

// Total time, and your five most played places.
void showPlaytime(HWND window) {
    Sessions sessions = updatePlaytime();
    std::map<std::string, long long> byPlace;
    for (const auto& entry : sessions) byPlace[entry.second.place] += entry.second.seconds;

    std::vector<std::pair<long long, std::string>> top;
    for (const auto& [place, seconds] : byPlace) top.push_back({seconds, place});
    std::sort(top.rbegin(), top.rend());
    if (top.size() > 5) top.resize(5);

    std::wstring text = L"Total: " + duration(totalSeconds(sessions)) + L"\n\n";
    for (const auto& [seconds, place] : top) {
        std::string name = gameName(place);  // asks Roblox, so it needs internet
        if (name == "a game") name = "Place " + place;
        wchar_t wide[256] = L"";
        MultiByteToWideChar(CP_UTF8, 0, name.c_str(), -1, wide, 255);
        text += std::wstring(wide) + L":  " + duration(seconds) + L"\n";
    }
    SetWindowTextW(totalLabel, (L"Total: " + duration(totalSeconds(sessions))).c_str());
    InvalidateRect(window, nullptr, TRUE);
    MessageBoxW(window, text.c_str(), L"Playtime", MB_OK);
}

void buildPlaytime(HWND window) {
    add(window, L"BUTTON", L"Playtime", BS_OWNERDRAW, PLAYTIME, 520, 35, 140, 30);
    std::wstring total = L"Total: " + duration(totalSeconds(updatePlaytime()));
    totalLabel = add(window, L"STATIC", total, SS_CENTER, 0, 520, 72, 140, 20);
}

void fillProfiles() {
    SendMessageW(profileList, CB_RESETCONTENT, 0, 0);
    for (const auto& name : listProfiles()) addChoice(profileList, name);
}

void buildProfiles(HWND window) {
    add(window, L"STATIC", L"Profile", 0, 0, 20, LOGO + 450, 60, 20);
    profileList = add(window, L"COMBOBOX", L"", CBS_DROPDOWN | WS_VSCROLL, PROFILE, 90, LOGO + 446, 230, 200);
    SetWindowTheme(profileList, L"DarkMode_CFD", nullptr);
    add(window, L"BUTTON", L"Load", BS_OWNERDRAW, PROFILE_LOAD, 360, LOGO + 445, 140, 28);
    add(window, L"BUTTON", L"Save current as this", BS_OWNERDRAW, PROFILE_SAVE, 520, LOGO + 445, 140, 28);
    fillProfiles();
}

void useProfile(HWND window, bool save) {
    wchar_t typed[64] = L"";
    GetWindowTextW(profileList, typed, 64);
    std::wstring name = typed;
    if (save) {
        saveProfile(name);
        fillProfiles();
        SetWindowTextW(profileList, name.c_str());
        MessageBoxW(window, L"Profile saved.", L"Sphynx", MB_OK);
    } else {
        loadProfile(name);
        showFlags();
        MessageBoxW(window, L"Profile loaded. Restart Roblox to see it.", L"Sphynx", MB_OK);
    }
}

// Windows calls this whenever something happens to the window.
LRESULT CALLBACK handle(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    if (message == WM_DESTROY) {
        PostQuitMessage(0);
        return 0;
    }
    if (message == WM_PAINT) {
        paint(window);
        return 0;
    }
    if (message == WM_DRAWITEM) {
        drawButton(*reinterpret_cast<DRAWITEMSTRUCT*>(lParam));
        return TRUE;
    }
    // Colors for labels, checkboxes, text boxes and dropdown lists.
    if (message == WM_CTLCOLORSTATIC || message == WM_CTLCOLORBTN ||
        message == WM_CTLCOLOREDIT || message == WM_CTLCOLORLISTBOX) {
        bool field = message == WM_CTLCOLOREDIT || message == WM_CTLCOLORLISTBOX;
        SetTextColor(reinterpret_cast<HDC>(wParam), LETTERS);
        SetBkColor(reinterpret_cast<HDC>(wParam), field ? FIELD : BACKGROUND);
        return reinterpret_cast<LRESULT>(field ? fieldBrush : backgroundBrush);
    }
    if (message != WM_COMMAND) return DefWindowProcW(window, message, wParam, lParam);

    int id = LOWORD(wParam);
    int event = HIWORD(wParam);
    try {
        if (id == LAUNCH) startRoblox();
        else if (id == REJOIN) rejoin();
        else if (id == CURSOR_LIST && event == CBN_SELCHANGE) previewCursor(window);
        else if (id == CURSOR_APPLY) applyCursor(window);
        else if (id == FONT_LIST && event == CBN_SELCHANGE) previewFont(window);
        else if (id == FONT_APPLY) applyFont(window);
        else if (id == PLAYTIME) showPlaytime(window);
        else if (id == PROFILE_LOAD) useProfile(window, false);
        else if (id == PROFILE_SAVE) useProfile(window, true);
        else if (id >= SMOOTHING && id <= ENGINE && event == CBN_SELCHANGE) changeFlags();
        else if (id == NO_GRASS || id == GRAY_SKY) changeFlags();
        else if (id == SAVE_GAME) saveSlot();
        else if (id >= GAME && id < GAME + 3) openGame(games[id - GAME].place);
        else if (id == RESTORE) {
            restore(findRoblox());
            MessageBoxW(window, L"Originals restored.", L"Sphynx", MB_OK);
        }
    } catch (const std::exception& error) {
        MessageBoxA(window, error.what(), "Sphynx", MB_ICONERROR);
    }
    return 0;
}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int show) {
    Gdiplus::GdiplusStartupInput settings;
    ULONG_PTR gdiplus = 0;
    Gdiplus::GdiplusStartup(&gdiplus, &settings, nullptr);

    WNDCLASSW type{};
    type.lpfnWndProc = handle;
    type.hInstance = instance;
    type.lpszClassName = L"SphynxWindow";
    type.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));  // the normal arrow
    type.hbrBackground = backgroundBrush = CreateSolidBrush(BACKGROUND);
    fieldBrush = CreateSolidBrush(FIELD);
    RegisterClassW(&type);

    // Work out the outer size that leaves 680 x 595 inside the borders.
    RECT size{0, 0, 680, LOGO + 485};
    DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    AdjustWindowRect(&size, style, FALSE);
    HWND window = CreateWindowW(type.lpszClassName, L"Sphynx", style, CW_USEDEFAULT, CW_USEDEFAULT,
                                size.right - size.left, size.bottom - size.top, nullptr, nullptr, instance, nullptr);
    BOOL darkTitle = TRUE;
    DwmSetWindowAttribute(window, 20, &darkTitle, sizeof(darkTitle));  // 20 = dark title bar
    build(window);
    buildFlags(window);
    buildGameEditor(window);
    buildProfiles(window);
    try {
        buildPlaytime(window);
    } catch (const std::exception& error) {
        MessageBoxA(window, error.what(), "Sphynx", MB_ICONERROR);
    }
    loadLogo(window);
    ShowWindow(window, show);

    MSG message;
    while (GetMessageW(&message, nullptr, 0, 0) > 0) {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
    delete logo;  // must happen before GDI+ shuts down
    clearCursorPreview();
    clearFontPreview();
    Gdiplus::GdiplusShutdown(gdiplus);
    return 0;
}