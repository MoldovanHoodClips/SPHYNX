// Sphynx: swap the Roblox cursor and font, with a way to undo it.
#define NOMINMAX
#include <windows.h>

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <regex>
#include <stdexcept>
#include <string>
#include <vector>

namespace fs = std::filesystem;

fs::path localAppData() {
    const wchar_t* dir = _wgetenv(L"LOCALAPPDATA");
    if (!dir) throw std::runtime_error("LOCALAPPDATA is not set");
    return dir;
}

// Roblox keeps each update in its own "version-..." folder. Pick the newest.
fs::path findRoblox() {
    fs::path best;
    fs::file_time_type bestTime{};
    for (const auto& entry : fs::directory_iterator(localAppData() / "Roblox" / "Versions")) {
        fs::path exe = entry.path() / "RobloxPlayerBeta.exe";
        if (!fs::exists(exe)) continue;
        auto time = fs::last_write_time(exe);
        if (best.empty() || time > bestTime) {
            best = entry.path();
            bestTime = time;
        }
    }
    if (best.empty()) throw std::runtime_error("Roblox was not found");
    return best;
}

fs::path backupRoot(const fs::path& roblox) {
    return localAppData() / "Sphynx" / "backup" / roblox.filename();
}

// Save the original once, so a second change never overwrites the backup.
void backup(const fs::path& roblox, const fs::path& file) {
    if (!fs::exists(file)) return;
    fs::path copy = backupRoot(roblox) / fs::relative(file, roblox);
    if (fs::exists(copy)) return;
    fs::create_directories(copy.parent_path());
    fs::copy_file(file, copy);
}

void replaceFile(const fs::path& roblox, const fs::path& source, const fs::path& target) {
    backup(roblox, target);
    fs::copy_file(source, target, fs::copy_options::overwrite_existing);
}

void setCursor(const fs::path& roblox, const fs::path& png) {
    fs::path dir = roblox / "content" / "textures" / "Cursors" / "KeyboardMouse";
    replaceFile(roblox, png, dir / "ArrowCursor.png");
    replaceFile(roblox, png, dir / "ArrowFarCursor.png");
}

// A preset is a folder holding both arrow images.
void setCursorPreset(const fs::path& roblox, const fs::path& preset) {
    if (!fs::exists(preset / "ArrowCursor.png") || !fs::exists(preset / "ArrowFarCursor.png")) {
        throw std::runtime_error("That folder is missing ArrowCursor.png or ArrowFarCursor.png");
    }
    fs::path dir = roblox / "content" / "textures" / "Cursors" / "KeyboardMouse";
    replaceFile(roblox, preset / "ArrowCursor.png", dir / "ArrowCursor.png");
    replaceFile(roblox, preset / "ArrowFarCursor.png", dir / "ArrowFarCursor.png");
}

// Put back only the cursor, leaving a custom font in place.
void defaultCursor(const fs::path& roblox) {
    fs::path dir = fs::path("content") / "textures" / "Cursors" / "KeyboardMouse";
    for (const char* name : {"ArrowCursor.png", "ArrowFarCursor.png"}) {
        fs::path saved = backupRoot(roblox) / dir / name;
        if (fs::exists(saved)) {
            fs::copy_file(saved, roblox / dir / name, fs::copy_options::overwrite_existing);
        }
    }
}

// Each font family is a JSON file listing font assets. Point them all at ours.
void setFont(const fs::path& roblox, const fs::path& ttf) {
    fs::path fonts = roblox / "content" / "fonts";
    replaceFile(roblox, ttf, fonts / "CustomFont.ttf");

    const std::regex asset(R"("assetId"\s*:\s*"[^"]*")");
    const std::string ours = R"("assetId": "rbxasset://fonts/CustomFont.ttf")";

    for (const auto& entry : fs::directory_iterator(fonts / "families")) {
        if (entry.path().extension() != ".json") continue;
        std::ifstream in(entry.path(), std::ios::binary);
        std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
        in.close();

        backup(roblox, entry.path());
        std::ofstream out(entry.path(), std::ios::binary);
        out << std::regex_replace(text, asset, ours);
        if (!out) throw std::runtime_error("Could not write a font family file");
    }
}

void restore(const fs::path& roblox) {
    fs::path root = backupRoot(roblox);
    if (!fs::exists(root)) {
        std::cout << "Nothing to restore.\n";
        return;
    }
    fs::copy(root, roblox, fs::copy_options::recursive | fs::copy_options::overwrite_existing);
    std::cout << "Originals restored.\n";
}

void launch(const fs::path& roblox) {
    fs::path exe = roblox / "RobloxPlayerBeta.exe";
    std::wstring commandLine = L"\"" + exe.wstring() + L"\"";

    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION process{};
    if (!CreateProcessW(exe.c_str(), commandLine.data(), nullptr, nullptr, FALSE, 0,
                        nullptr, roblox.c_str(), &startup, &process)) {
        throw std::runtime_error("Could not start Roblox");
    }
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
}

// Run one command. Returns false if the command was not understood.
bool run(const std::wstring& command, const std::wstring& file) {
    if (command == L"launch" && file.empty()) {
        launch(findRoblox());
        std::cout << "Starting Roblox.\n";
    } else if (command == L"cursor" && !file.empty()) {
        setCursor(findRoblox(), file);
        std::cout << "Cursor changed.\n";
    } else if (command == L"font" && !file.empty()) {
        setFont(findRoblox(), file);
        std::cout << "Font changed.\n";
    } else if (command == L"restore" && file.empty()) {
        restore(findRoblox());
    } else {
        return false;
    }
    return true;
}

std::wstring askForFile() {
    std::cout << "Drag the file onto this window, then press Enter: ";
    std::wstring path;
    std::getline(std::wcin, path);
    // Dragging a file in can wrap its path in quotes.
    if (path.size() >= 2 && path.front() == L'"' && path.back() == L'"') {
        path = path.substr(1, path.size() - 2);
    }
    return path;
}

// The "cursors" folder sits next to sphynx.exe.
std::vector<fs::path> findPresets() {
    wchar_t exe[MAX_PATH];
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    fs::path folder = fs::path(exe).parent_path() / "cursors";

    std::vector<fs::path> presets;
    if (fs::exists(folder)) {
        for (const auto& entry : fs::directory_iterator(folder)) {
            if (entry.is_directory()) presets.push_back(entry.path());
        }
    }
    return presets;
}

void cursorMenu() {
    std::vector<fs::path> presets = findPresets();
    std::size_t custom = presets.size() + 1;
    std::size_t original = presets.size() + 2;

    std::cout << "\nCursors\n";
    for (std::size_t i = 0; i < presets.size(); ++i) {
        std::cout << "  " << i + 1 << ". " << presets[i].filename().string() << '\n';
    }
    std::cout << "  " << custom << ". My own image\n"
              << "  " << original << ". Roblox default\n"
              << "Choose: ";

    std::wstring choice;
    std::getline(std::wcin, choice);
    for (std::size_t number = 1; number <= original; ++number) {
        if (choice != std::to_wstring(number)) continue;
        if (number == custom) {
            run(L"cursor", askForFile());
        } else if (number == original) {
            defaultCursor(findRoblox());
            std::cout << "Default cursor restored.\n";
        } else {
            setCursorPreset(findRoblox(), presets[number - 1]);
            std::cout << "Cursor changed.\n";
        }
    }
}

// Shown when Sphynx is opened with no command, such as by double-clicking.
void menu() {
    while (true) {
        std::cout << "\nSphynx\n"
                     "  1. Launch Roblox\n"
                     "  2. Change cursor\n"
                     "  3. Change font\n"
                     "  4. Restore originals\n"
                     "  5. Exit\n"
                     "Choose: ";
        std::wstring choice;
        if (!std::getline(std::wcin, choice) || choice == L"5") return;

        try {
            if (choice == L"1") run(L"launch", L"");
            else if (choice == L"2") cursorMenu();
            else if (choice == L"3") run(L"font", askForFile());
            else if (choice == L"4") run(L"restore", L"");
        } catch (const std::exception& error) {
            std::cerr << "Error: " << error.what() << '\n';
        }
    }
}

int wmain(int argc, wchar_t* argv[]) {
    if (argc == 1) {
        menu();
        return 0;
    }
    try {
        if (argc <= 3 && run(argv[1], argc == 3 ? argv[2] : L"")) return 0;
        std::cout << "Usage:\n"
                     "  sphynx launch\n"
                     "  sphynx cursor <image.png>\n"
                     "  sphynx font <font.ttf>\n"
                     "  sphynx restore\n";
    } catch (const std::exception& error) {
        std::cerr << "Error: " << error.what() << '\n';
    }
    return 1;
}