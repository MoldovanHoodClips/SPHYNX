// Playtime: add up time in games, using the timestamps in Roblox's logs.
#pragma once
#include <cstdio>

struct Session {
    std::string place;
    long long seconds = 0;
};

// Keyed by the time you joined, so reading the same log twice can't count it twice.
using Sessions = std::map<std::string, Session>;

// Turn "2026-12-31T18:05:09..." at the start of a log line into seconds. -1 if there is none.
long long logTime(const std::string& line) {
    int year, month, day, hour, minute, second;
    if (std::sscanf(line.c_str(), "%4d-%2d-%2dT%2d:%2d:%2d", &year, &month, &day, &hour, &minute, &second) != 6) {
        return -1;
    }
    // Count days since 1970 (years start in March here, which puts leap days last).
    year -= month <= 2;
    long long era = year / 400;
    long long yearOfEra = year - era * 400;
    long long dayOfYear = (153 * (month > 2 ? month - 3 : month + 9) + 2) / 5 + day - 1;
    long long days = era * 146097 + yearOfEra * 365 + yearOfEra / 4 - yearOfEra / 100 + dayOfYear - 719468;
    return days * 86400 + hour * 3600 + minute * 60 + second;
}

void readSessions(std::istream& log, Sessions& sessions) {
    const std::regex joining(R"x(! Joining game '[0-9a-f-]{36}' place ([0-9]+))x");
    std::string line, key, place;
    long long joined = -1, last = -1;

    auto finish = [&](long long end) {
        if (joined >= 0 && end >= joined) {
            Session& session = sessions[key];
            session.place = place;
            if (end - joined > session.seconds) session.seconds = end - joined;
        }
        joined = -1;
    };

    while (std::getline(log, line)) {
        long long now = logTime(line);
        if (now < 0) continue;
        last = now;
        std::smatch match;
        if (line.find("! Joining game") != std::string::npos && std::regex_search(line, match, joining)) {
            finish(now);  // teleporting ends the previous game
            place = match[1].str();
            key = line.substr(0, line.find(','));
            joined = now;
        } else if (line.find("Time to disconnect replication data:") != std::string::npos ||
                   line.find("leaveUGCGameInternal") != std::string::npos) {
            finish(now);
        }
    }
    finish(last);  // still playing, or Roblox closed without saying goodbye
}

// Read what Sphynx saved before, add anything new in the logs, and save it again.
// Saving matters because Roblox deletes old logs.
Sessions updatePlaytime() {
    Sessions sessions;
    std::ifstream in(sphynxFile("playtime.txt"));
    std::string key, place;
    long long seconds;
    while (in >> key >> place >> seconds) sessions[key] = {place, seconds};
    in.close();

    fs::path logs = localAppData() / "Roblox" / "logs";
    if (fs::exists(logs)) {
        for (const auto& entry : fs::directory_iterator(logs)) {
            if (entry.path().filename().string().find("Player") == std::string::npos) continue;
            std::ifstream log(entry.path());
            readSessions(log, sessions);
        }
    }

    std::ofstream out(sphynxFile("playtime.txt"));
    for (const auto& [when, session] : sessions) {
        out << when << ' ' << session.place << ' ' << session.seconds << '\n';
    }
    return sessions;
}

long long totalSeconds(const Sessions& sessions) {
    long long total = 0;
    for (const auto& entry : sessions) total += entry.second.seconds;
    return total;
}

std::wstring duration(long long seconds) {
    return std::to_wstring(seconds / 3600) + L"h " + std::to_wstring(seconds % 3600 / 60) + L"m";
}
