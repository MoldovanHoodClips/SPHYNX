// Sphynx in a window. It reuses all the code from the menu version.
#define SPHYNX_GUI
#include "main.cpp"

#include <commdlg.h>
#include <thread>
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "comdlg32.lib")

// Each button and list needs its own number.
enum { LAUNCH = 1, REJOIN, CURSOR_LIST, FONT_LIST, RESTORE, GAME };  // games are GAME, GAME+1, GAME+2

std::vector<fs::path> cursors, fonts;
std::vector<Game> games;
HWND cursorList, fontList;

HWND add(HWND window, const wchar_t* type, const std::wstring& text, DWORD style, int id, int x, int y, int width, int height) {
    HWND control = CreateWindowW(type, text.c_str(), WS_CHILD | WS_VISIBLE | style, x, y, width, height, window,
                                 reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), nullptr, nullptr);
    SendMessageW(control, WM_SETFONT, reinterpret_cast<WPARAM>(GetStockObject(DEFAULT_GUI_FONT)), TRUE);
    return control;
}

void addChoice(HWND list, const std::wstring& text) {
    SendMessageW(list, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(text.c_str()));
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
    add(window, L"BUTTON", L"Launch Roblox", BS_PUSHBUTTON, LAUNCH, 20, 20, 145, 36);
    add(window, L"BUTTON", L"Rejoin last server", BS_PUSHBUTTON, REJOIN, 175, 20, 145, 36);

    add(window, L"STATIC", L"Cursor", 0, 0, 20, 76, 60, 20);
    cursorList = add(window, L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL, CURSOR_LIST, 90, 72, 230, 200);
    cursors = findPresets();
    for (const auto& preset : cursors) addChoice(cursorList, preset.filename().wstring());
    addChoice(cursorList, L"My own image...");
    addChoice(cursorList, L"Roblox default");

    add(window, L"STATIC", L"Font", 0, 0, 20, 112, 60, 20);
    fontList = add(window, L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL, FONT_LIST, 90, 108, 230, 200);
    fonts = findFonts();
    for (const auto& font : fonts) addChoice(fontList, font.stem().wstring());
    addChoice(fontList, L"My own file...");
    addChoice(fontList, L"Roblox default");

    add(window, L"STATIC", L"My games", 0, 0, 20, 154, 100, 20);
    games = loadGames();
    for (int i = 0; i < 3; ++i) {
        bool empty = games[i].place.empty();
        std::wstring name = empty ? L"(empty)" : std::wstring(games[i].name.begin(), games[i].name.end());
        HWND button = add(window, L"BUTTON", name, BS_PUSHBUTTON, GAME + i, 20, 176 + i * 36, 300, 30);
        if (empty) EnableWindow(button, FALSE);
    }

    add(window, L"BUTTON", L"Restore originals", BS_PUSHBUTTON, RESTORE, 20, 296, 300, 30);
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

void changeCursor(HWND window) {
    std::size_t choice = static_cast<std::size_t>(SendMessageW(cursorList, CB_GETCURSEL, 0, 0));
    if (choice < cursors.size()) {
        setCursorPreset(findRoblox(), cursors[choice]);
    } else if (choice == cursors.size()) {
        std::wstring file = pickFile(window, L"PNG images\0*.png\0");
        if (file.empty()) return;
        setCursor(findRoblox(), file);
    } else {
        defaultCursor(findRoblox());
    }
    MessageBoxW(window, L"Cursor changed. Restart Roblox to see it.", L"Sphynx", MB_OK);
}

void changeFont(HWND window) {
    std::size_t choice = static_cast<std::size_t>(SendMessageW(fontList, CB_GETCURSEL, 0, 0));
    if (choice < fonts.size()) {
        setFont(findRoblox(), fonts[choice]);
    } else if (choice == fonts.size()) {
        std::wstring file = pickFile(window, L"Fonts\0*.ttf;*.otf\0");
        if (file.empty()) return;
        setFont(findRoblox(), file);
    } else {
        defaultFont(findRoblox());
    }
    MessageBoxW(window, L"Font changed. Restart Roblox to see it.", L"Sphynx", MB_OK);
}

// Windows calls this whenever something happens to the window.
LRESULT CALLBACK handle(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    if (message == WM_DESTROY) {
        PostQuitMessage(0);
        return 0;
    }
    if (message != WM_COMMAND) return DefWindowProcW(window, message, wParam, lParam);

    int id = LOWORD(wParam);
    int event = HIWORD(wParam);
    try {
        if (id == LAUNCH) startRoblox();
        else if (id == REJOIN) rejoin();
        else if (id == CURSOR_LIST && event == CBN_SELCHANGE) changeCursor(window);
        else if (id == FONT_LIST && event == CBN_SELCHANGE) changeFont(window);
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
    WNDCLASSW type{};
    type.lpfnWndProc = handle;
    type.hInstance = instance;
    type.lpszClassName = L"SphynxWindow";
    type.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));  // the normal arrow
    type.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
    RegisterClassW(&type);

    // Work out the outer size that leaves 340 x 345 inside the borders.
    RECT size{0, 0, 340, 345};
    DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    AdjustWindowRect(&size, style, FALSE);
    HWND window = CreateWindowW(type.lpszClassName, L"Sphynx", style, CW_USEDEFAULT, CW_USEDEFAULT,
                                size.right - size.left, size.bottom - size.top, nullptr, nullptr, instance, nullptr);
    build(window);
    ShowWindow(window, show);

    MSG message;
    while (GetMessageW(&message, nullptr, 0, 0) > 0) {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
    return 0;
}