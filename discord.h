// Discord Rich Presence: show the game you are playing on your profile.
// Discord listens on a local "named pipe". Each message is two 4-byte numbers
// (type and length) followed by JSON text.
#pragma once
#include <cstdint>
#include <ctime>

class Discord {
public:
    ~Discord() { close(); }

    bool connect(const std::string& appId) {
        for (int i = 0; i < 10; ++i) {
            std::wstring name = L"\\\\.\\pipe\\discord-ipc-" + std::to_wstring(i);
            pipe = CreateFileW(name.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
            if (pipe == INVALID_HANDLE_VALUE) continue;
            if (send(0, "{\"v\":1,\"client_id\":\"" + appId + "\"}")) return true;
            close();
        }
        return false;
    }

    // activity is a JSON object, or "null" to clear the status.
    bool setActivity(const std::string& activity) {
        return send(1, "{\"cmd\":\"SET_ACTIVITY\",\"args\":{\"pid\":" + std::to_string(GetCurrentProcessId()) +
                       ",\"activity\":" + activity + "},\"nonce\":\"" + std::to_string(++nonce) + "\"}");
    }

    void close() {
        if (pipe != INVALID_HANDLE_VALUE) CloseHandle(pipe);
        pipe = INVALID_HANDLE_VALUE;
    }

private:
    HANDLE pipe = INVALID_HANDLE_VALUE;
    int nonce = 0;

    // Send one message and read Discord's reply.
    bool send(std::uint32_t type, const std::string& json) {
        if (pipe == INVALID_HANDLE_VALUE) return false;
        std::uint32_t header[2] = {type, static_cast<std::uint32_t>(json.size())};
        std::string message(reinterpret_cast<const char*>(header), sizeof(header));
        message += json;

        DWORD done = 0;
        if (!WriteFile(pipe, message.data(), static_cast<DWORD>(message.size()), &done, nullptr)) return false;
        if (!readExactly(header, sizeof(header)) || header[1] > 65536) return false;
        std::string reply(header[1], '\0');
        if (!readExactly(reply.data(), header[1])) return false;
        return header[0] != 2;  // type 2 means Discord refused us
    }

    bool readExactly(void* buffer, DWORD size) {
        char* next = static_cast<char*>(buffer);
        while (size > 0) {
            DWORD got = 0;
            if (!ReadFile(pipe, next, size, &got, nullptr) || got == 0) return false;
            next += got;
            size -= got;
        }
        return true;
    }
};

// Roblox writes what it is doing to a log. Return the place you are in, or "".
std::string currentPlace(std::istream& log) {
    const std::regex joining(R"x(! Joining game '[0-9a-f-]{36}' place ([0-9]+))x");
    std::string place, line;
    while (std::getline(log, line)) {
        std::smatch match;
        if (line.find("[FLog::Output] ! Joining game") != std::string::npos &&
            std::regex_search(line, match, joining)) {
            place = match[1].str();
        } else if (line.find("Time to disconnect replication data:") != std::string::npos ||
                   line.find("leaveUGCGameInternal") != std::string::npos) {
            place.clear();
        }
    }
    return place;
}

// The newest log written since Roblox was started.
fs::path newestLog(fs::file_time_type since) {
    fs::path best;
    fs::path folder = localAppData() / "Roblox" / "logs";
    if (!fs::exists(folder)) return best;
    for (const auto& entry : fs::directory_iterator(folder)) {
        if (entry.path().filename().string().find("Player") == std::string::npos) continue;
        if (entry.last_write_time() >= since) {
            since = entry.last_write_time();
            best = entry.path();
        }
    }
    return best;
}

// Returns the name as it appears inside JSON, so it is already safe to reuse.
std::string gameName(const std::string& place) {
    try {
        std::wstring id(place.begin(), place.end());
        std::string reply = download(L"apis.roblox.com", L"/universes/v1/places/" + id + L"/universe");
        std::smatch match;
        if (!std::regex_search(reply, match, std::regex(R"x("universeId"\s*:\s*([0-9]+))x"))) return "a game";
        std::string universe = match[1].str();
        reply = download(L"games.roblox.com",
                         L"/v1/games?universeIds=" + std::wstring(universe.begin(), universe.end()));
        if (std::regex_search(reply, match, std::regex(R"x("name"\s*:\s*"((?:[^"\\]|\\.)*)")x"))) {
            return match[1].str();
        }
    } catch (const std::exception&) {
        // No name is fine. The status still works without it.
    }
    return "a game";
}

std::string loadDiscordId() {
    std::ifstream in(sphynxFile("discord.txt"));
    std::string id;
    std::getline(in, id);
    return id;
}

void discordSetup() {
    std::cout << "Paste your Discord Application ID (Enter to turn the status off): ";
    std::wstring answer;
    std::getline(std::wcin, answer);
    if (answer.empty()) {
        fs::remove(sphynxFile("discord.txt"));
        std::cout << "Discord status is off.\n";
        return;
    }
    if (!isNumber(answer)) throw std::runtime_error("An Application ID is only numbers");
    std::ofstream(sphynxFile("discord.txt")) << std::string(answer.begin(), answer.end());
    std::cout << "Saved. Your status will show when you launch from Sphynx.\n";
}

// Keep the status up to date until Roblox closes.
void watch(HANDLE roblox, const std::string& appId, fs::file_time_type started) {
    Discord discord;
    if (!discord.connect(appId)) {
        std::cout << "Could not connect to Discord. Is it open, and is the ID right?\n";
        return;
    }
    std::cout << "Showing your status. Leave this window open while you play.\n";

    std::string shown;
    while (WaitForSingleObject(roblox, 3000) == WAIT_TIMEOUT) {
        std::ifstream log(newestLog(started));
        std::string place = currentPlace(log);
        if (place == shown) continue;

        std::string activity = "null";
        if (!place.empty()) {
            activity = "{\"details\":\"Playing " + gameName(place) + "\",\"timestamps\":{\"start\":" +
                       std::to_string(std::time(nullptr)) + "}}";
        }
        if (!discord.setActivity(activity)) {
            std::cout << "Lost the connection to Discord.\n";
            return;
        }
        shown = place;
    }
}
