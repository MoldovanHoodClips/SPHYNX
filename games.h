// Rejoin the last server, and three games of your choosing.
#pragma once
#include <algorithm>

// Open a Roblox join link. With no server ID, Roblox picks a server.
void openGame(const std::string& place, const std::string& server = "") {
    applyFlags(findRoblox());
    applySaved(findRoblox());
    std::string link = "roblox://experiences/start?placeId=" + place;
    if (!server.empty()) link += "&gameInstanceId=" + server;
    std::wstring wide(link.begin(), link.end());  // only plain ASCII in here
    auto result = ShellExecuteW(nullptr, L"open", wide.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    if (reinterpret_cast<INT_PTR>(result) <= 32) throw std::runtime_error("Could not open the join link");
    std::cout << "Joining.\n";
}

// Roblox's logs already record every server you join, so read the newest ones.
void rejoin() {
    fs::path folder = localAppData() / "Roblox" / "logs";
    std::vector<std::pair<fs::file_time_type, fs::path>> logs;
    if (fs::exists(folder)) {
        for (const auto& entry : fs::directory_iterator(folder)) {
            if (entry.path().filename().string().find("Player") != std::string::npos) {
                logs.push_back({entry.last_write_time(), entry.path()});
            }
        }
    }
    std::sort(logs.rbegin(), logs.rend());  // newest first

    const std::regex joining(R"x(! Joining game '([0-9a-f-]{36})' place ([0-9]+))x");
    for (const auto& [time, path] : logs) {
        std::ifstream log(path);
        std::string line, server, place;
        while (std::getline(log, line)) {
            std::smatch match;
            if (line.find("! Joining game") != std::string::npos && std::regex_search(line, match, joining)) {
                server = match[1].str();
                place = match[2].str();  // keep going, the last one wins
            }
        }
        if (!place.empty()) {
            openGame(place, server);
            return;
        }
    }
    throw std::runtime_error("No server found in Roblox's logs yet");
}

struct Game {
    std::string place;  // empty means the slot is free
    std::string name;
};

// games.txt has one line per slot: the place ID, a space, then your name for it.
std::vector<Game> loadGames() {
    std::vector<Game> games(3);
    std::ifstream in(sphynxFile("games.txt"));
    std::string line;
    for (std::size_t i = 0; i < games.size() && std::getline(in, line); ++i) {
        std::size_t space = line.find(' ');
        if (space == std::string::npos) continue;
        games[i] = {line.substr(0, space), line.substr(space + 1)};
    }
    return games;
}

void saveGames(const std::vector<Game>& games) {
    std::ofstream out(sphynxFile("games.txt"));
    for (const Game& game : games) out << game.place << ' ' << game.name << '\n';
}

// Accepts a place ID or a game page link.
void storeGame(std::vector<Game>& games, std::size_t slot, std::wstring link, const std::wstring& name) {
    std::size_t start = link.find(L"/games/");
    if (start != std::wstring::npos) {
        link = link.substr(start + 7);
        link = link.substr(0, link.find_first_not_of(L"0123456789"));
    }
    if (!isNumber(link)) throw std::runtime_error("That is not a game link or place ID");

    std::string plain;
    for (wchar_t letter : name) {
        if (letter >= 32 && letter < 127) plain += static_cast<char>(letter);
    }
    std::string place(link.begin(), link.end());
    games[slot] = {place, plain.empty() ? place : plain};
    saveGames(games);
}

void setGame(std::vector<Game>& games, std::size_t slot) {
    std::cout << "Paste the game's link or place ID: ";
    std::wstring link, name;
    std::getline(std::wcin, link);
    std::cout << "Name it: ";
    std::getline(std::wcin, name);
    storeGame(games, slot, link, name);
    std::cout << "Saved.\n";
}

void gameMenu() {
    std::vector<Game> games = loadGames();
    std::cout << "\nMy games\n";
    for (std::size_t i = 0; i < games.size(); ++i) {
        std::cout << "  " << i + 1 << ". " << (games[i].place.empty() ? "(empty)" : games[i].name) << '\n';
    }
    std::cout << "  4. Change a slot\nChoose: ";
    std::wstring choice;
    std::getline(std::wcin, choice);

    if (choice == L"4") {
        std::string slot = askNumber("Which slot", 1, 3);
        if (!slot.empty()) setGame(games, std::stoi(slot) - 1);
        return;
    }
    for (std::size_t i = 0; i < games.size(); ++i) {
        if (choice != std::to_wstring(i + 1)) continue;
        if (games[i].place.empty()) setGame(games, i);
        else openGame(games[i].place);
    }
}