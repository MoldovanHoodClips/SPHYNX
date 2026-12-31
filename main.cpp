// Sphynx: swap the Roblox cursor and font, with a way to undo it.
#define NOMINMAX
#include <windows.h>
#include <shellapi.h>
#include <winhttp.h>
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "winhttp.lib")

#include <cstdlib>
#include <cwctype>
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

// Sphynx keeps its own copy of your picks, so a Roblox update can't lose them.
fs::path savedFile(const char* name) {
    return localAppData() / "Sphynx" / "saved" / name;
}

void remember(const fs::path& source, const char* name) {
    fs::path saved = savedFile(name);
    fs::create_directories(saved.parent_path());
    if (fs::exists(saved) && fs::equivalent(source, saved)) return;
    fs::copy_file(source, saved, fs::copy_options::overwrite_existing);
}

void forgetCursor() {
    fs::remove(savedFile("ArrowCursor.png"));
    fs::remove(savedFile("ArrowFarCursor.png"));
}

void setCursor(const fs::path& roblox, const fs::path& png) {
    fs::path dir = roblox / "content" / "textures" / "Cursors" / "KeyboardMouse";
    replaceFile(roblox, png, dir / "ArrowCursor.png");
    replaceFile(roblox, png, dir / "ArrowFarCursor.png");
    remember(png, "ArrowCursor.png");
    remember(png, "ArrowFarCursor.png");
}

// A preset is a folder holding both arrow images.
void setCursorPreset(const fs::path& roblox, const fs::path& preset) {
    if (!fs::exists(preset / "ArrowCursor.png") || !fs::exists(preset / "ArrowFarCursor.png")) {
        throw std::runtime_error("That folder is missing ArrowCursor.png or ArrowFarCursor.png");
    }
    fs::path dir = roblox / "content" / "textures" / "Cursors" / "KeyboardMouse";
    replaceFile(roblox, preset / "ArrowCursor.png", dir / "ArrowCursor.png");
    replaceFile(roblox, preset / "ArrowFarCursor.png", dir / "ArrowFarCursor.png");
    remember(preset / "ArrowCursor.png", "ArrowCursor.png");
    remember(preset / "ArrowFarCursor.png", "ArrowFarCursor.png");
}

// Put back only the cursor, leaving a custom font in place.
void defaultCursor(const fs::path& roblox) {
    forgetCursor();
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
    remember(ttf, "font.ttf");
}

// Put your saved picks back. Needed after Roblox installs a new version folder.
void applySaved(const fs::path& roblox) {
    fs::path dir = roblox / "content" / "textures" / "Cursors" / "KeyboardMouse";
    for (const char* name : {"ArrowCursor.png", "ArrowFarCursor.png"}) {
        if (fs::exists(savedFile(name))) replaceFile(roblox, savedFile(name), dir / name);
    }
    if (fs::exists(savedFile("font.ttf"))) setFont(roblox, savedFile("font.ttf"));
}

void restore(const fs::path& roblox) {
    forgetCursor();
    fs::remove(savedFile("font.ttf"));
    fs::path root = backupRoot(roblox);
    if (!fs::exists(root)) {
        std::cout << "Nothing to restore.\n";
        return;
    }
    fs::copy(root, roblox, fs::copy_options::recursive | fs::copy_options::overwrite_existing);
    std::cout << "Originals restored.\n";
}

HANDLE launch(const fs::path& roblox) {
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
    return process.hProcess;
}

// Download a page from a Roblox website over HTTPS.
std::string download(const std::wstring& host, const std::wstring& path) {
    HINTERNET session = WinHttpOpen(L"Sphynx", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, nullptr, nullptr, 0);
    HINTERNET connection = session ? WinHttpConnect(session, host.c_str(), INTERNET_DEFAULT_HTTPS_PORT, 0) : nullptr;
    HINTERNET request = connection ? WinHttpOpenRequest(connection, L"GET", path.c_str(), nullptr, nullptr,
                                                        nullptr, WINHTTP_FLAG_SECURE) : nullptr;
    std::string body;
    DWORD status = 0;
    DWORD size = sizeof(status);
    bool complete = false;
    if (request && WinHttpSendRequest(request, nullptr, 0, nullptr, 0, 0, 0) &&
        WinHttpReceiveResponse(request, nullptr) &&
        WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                            nullptr, &status, &size, nullptr)) {
        char buffer[4096];
        DWORD read = 0;
        while (WinHttpReadData(request, buffer, sizeof(buffer), &read)) {
            if (read == 0) {
                complete = true;
                break;
            }
            body.append(buffer, read);
        }
    }
    if (request) WinHttpCloseHandle(request);
    if (connection) WinHttpCloseHandle(connection);
    if (session) WinHttpCloseHandle(session);

    if (status == 429) throw std::runtime_error("Roblox says too many requests. Wait a minute and try again");
    if (!complete || status != 200) throw std::runtime_error("Could not get data from Roblox. Check the place ID");
    return body;
}

struct Server {
    std::string id;
    std::string playing;
    std::string maxPlayers;
};

// Pull each server's ID and player counts out of the JSON reply.
std::vector<Server> readServers(const std::string& json) {
    const std::regex idPattern(R"x("id"\s*:\s*"([0-9a-fA-F-]{36})")x");
    const std::regex playingPattern(R"x("playing"\s*:\s*(\d+))x");
    const std::regex maxPattern(R"x("maxPlayers"\s*:\s*(\d+))x");

    std::vector<std::smatch> ids(std::sregex_iterator(json.begin(), json.end(), idPattern),
                                 std::sregex_iterator());
    std::vector<Server> servers;
    for (std::size_t i = 0; i < ids.size(); ++i) {
        // This server's details run from its ID to the next server's ID.
        auto start = json.begin() + ids[i].position();
        auto end = i + 1 < ids.size() ? json.begin() + ids[i + 1].position() : json.end();

        Server server{ids[i][1].str(), "?", "?"};
        std::smatch match;
        if (std::regex_search(start, end, match, playingPattern)) server.playing = match[1].str();
        if (std::regex_search(start, end, match, maxPattern)) server.maxPlayers = match[1].str();
        servers.push_back(server);
    }
    return servers;
}

bool isNumber(const std::wstring& text) {
    return !text.empty() && text.find_first_not_of(L"0123456789") == std::wstring::npos;
}

void serverMenu() {
    std::cout << "Place ID: ";
    std::wstring place;
    std::getline(std::wcin, place);
    if (!isNumber(place)) throw std::runtime_error("A place ID is only numbers");

    std::vector<Server> servers =
        readServers(download(L"games.roblox.com", L"/v1/games/" + place + L"/servers/Public?limit=100"));
    if (servers.empty()) {
        std::cout << "No public servers found.\n";
        return;
    }
    for (std::size_t i = 0; i < servers.size(); ++i) {
        std::cout << "  " << i + 1 << ". " << servers[i].id << "   " << servers[i].playing
                  << "/" << servers[i].maxPlayers << " players\n";
    }
    std::cout << "Join which number? (Enter to go back): ";
    std::wstring choice;
    std::getline(std::wcin, choice);
    for (std::size_t i = 0; i < servers.size(); ++i) {
        if (choice != std::to_wstring(i + 1)) continue;
        // The ID is only hex digits and dashes, so copying it character by character is safe.
        std::wstring id(servers[i].id.begin(), servers[i].id.end());
        std::wstring link = L"roblox://experiences/start?placeId=" + place + L"&gameInstanceId=" + id;
        applySaved(findRoblox());
        auto result = ShellExecuteW(nullptr, L"open", link.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        if (reinterpret_cast<INT_PTR>(result) <= 32) throw std::runtime_error("Could not open the join link");
        std::cout << "Joining server.\n";
    }
}

#include "flags.h"
#include "discord.h"
#include "games.h"

void play() {
    fs::path roblox = findRoblox();
    applyFlags(roblox);
    applySaved(roblox);
    auto started = fs::file_time_type::clock::now();
    HANDLE process = launch(roblox);
    std::cout << "Starting Roblox.\n";

    std::string appId = loadDiscordId();
    if (!appId.empty()) watch(process, appId, started);
    CloseHandle(process);
}

// Run one command. Returns false if the command was not understood.
bool run(const std::wstring& command, const std::wstring& file) {
    if (command == L"launch" && file.empty()) {
        play();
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

// The "fonts" folder sits next to sphynx.exe.
std::vector<fs::path> findFonts() {
    wchar_t exe[MAX_PATH];
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    fs::path folder = fs::path(exe).parent_path() / "fonts";

    std::vector<fs::path> fonts;
    if (fs::exists(folder)) {
        for (const auto& entry : fs::directory_iterator(folder)) {
            std::wstring type = entry.path().extension().wstring();
            for (wchar_t& letter : type) letter = static_cast<wchar_t>(towlower(letter));
            if (type == L".ttf" || type == L".otf") fonts.push_back(entry.path());
        }
    }
    return fonts;
}

// Put back only the font, leaving a custom cursor in place.
void defaultFont(const fs::path& roblox) {
    fs::remove(savedFile("font.ttf"));
    fs::path families = fs::path("content") / "fonts" / "families";
    fs::path saved = backupRoot(roblox) / families;
    if (fs::exists(saved)) {
        fs::copy(saved, roblox / families,
                 fs::copy_options::recursive | fs::copy_options::overwrite_existing);
    }
}

void fontMenu() {
    std::vector<fs::path> fonts = findFonts();
    std::size_t custom = fonts.size() + 1;
    std::size_t original = fonts.size() + 2;

    std::cout << "\nFonts\n";
    for (std::size_t i = 0; i < fonts.size(); ++i) {
        std::cout << "  " << i + 1 << ". " << fonts[i].stem().string() << '\n';
    }
    std::cout << "  " << custom << ". My own file\n"
              << "  " << original << ". Roblox default\n"
              << "Choose: ";

    std::wstring choice;
    std::getline(std::wcin, choice);
    for (std::size_t number = 1; number <= original; ++number) {
        if (choice != std::to_wstring(number)) continue;
        if (number == custom) {
            run(L"font", askForFile());
        } else if (number == original) {
            defaultFont(findRoblox());
            std::cout << "Default font restored.\n";
        } else {
            setFont(findRoblox(), fonts[number - 1]);
            std::cout << "Font changed.\n";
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
                     "  5. Server list\n"
                     "  6. FastFlags\n"
                     "  7. Discord status\n"
                     "  8. Rejoin last server\n"
                     "  9. My games\n"
                     "  0. Exit\n"
                     "Choose: ";
        std::wstring choice;
        if (!std::getline(std::wcin, choice) || choice == L"0") return;

        try {
            if (choice == L"1") run(L"launch", L"");
            else if (choice == L"2") cursorMenu();
            else if (choice == L"3") fontMenu();
            else if (choice == L"4") run(L"restore", L"");
            else if (choice == L"5") serverMenu();
            else if (choice == L"6") flagMenu();
            else if (choice == L"7") discordSetup();
            else if (choice == L"8") rejoin();
            else if (choice == L"9") gameMenu();
        } catch (const std::exception& error) {
            std::cerr << "Error: " << error.what() << '\n';
        }
    }
}

#ifndef SPHYNX_GUI  // gui.cpp has its own starting point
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
#endif
