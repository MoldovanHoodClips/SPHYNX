// FastFlags: settings Roblox reads from ClientSettings/ClientAppSettings.json.
// Roblox only honors an approved list, so the menu offers flags from that list.
// Your choices are saved by Sphynx, so they survive Roblox updates.
#pragma once
#include <map>

using Flags = std::map<std::string, std::string>;

fs::path sphynxFile(const char* name) {
    fs::create_directories(localAppData() / "Sphynx");
    return localAppData() / "Sphynx" / name;
}

// flags.txt holds one "name=value" per line.
Flags loadFlags() {
    Flags flags;
    std::ifstream in(sphynxFile("flags.txt"));
    std::string line;
    while (std::getline(in, line)) {
        std::size_t equals = line.find('=');
        if (equals != std::string::npos) flags[line.substr(0, equals)] = line.substr(equals + 1);
    }
    return flags;
}

void saveFlags(const Flags& flags) {
    std::ofstream out(sphynxFile("flags.txt"));
    for (const auto& [name, value] : flags) out << name << '=' << value << '\n';
}

void applyFlags(const fs::path& roblox) {
    Flags flags = loadFlags();
    if (flags.empty()) return;

    fs::path file = roblox / "ClientSettings" / "ClientAppSettings.json";
    fs::create_directories(file.parent_path());
    // Keep a copy of any settings file that was there before Sphynx.
    // The "marker" file tells us the current one is already ours.
    fs::path old = file.parent_path() / "ClientAppSettings.json.old";
    fs::path marker = file.parent_path() / "sphynx.marker";
    if (fs::exists(file) && !fs::exists(marker) && !fs::exists(old)) fs::copy_file(file, old);
    std::ofstream{marker};

    std::ofstream out(file);
    out << "{\n";
    std::size_t left = flags.size();
    for (const auto& [name, value] : flags) {
        out << "  \"" << name << "\": \"" << value << '"' << (--left ? "," : "") << '\n';
    }
    out << "}\n";
    if (!out) throw std::runtime_error("Could not write the FastFlags file");
}

void clearFlags(const fs::path& roblox) {
    fs::remove(sphynxFile("flags.txt"));
    fs::path file = roblox / "ClientSettings" / "ClientAppSettings.json";
    fs::path old = roblox / "ClientSettings" / "ClientAppSettings.json.old";
    // Only remove a file that Sphynx wrote.
    if (!fs::remove(roblox / "ClientSettings" / "sphynx.marker")) return;
    fs::remove(file);
    if (fs::exists(old)) fs::rename(old, file);
}

// Ask until we get one of the allowed numbers. Returns "" to cancel.
std::string askNumber(const char* question, int low, int high) {
    std::cout << question << " (" << low << "-" << high << ", Enter to cancel): ";
    std::wstring answer;
    std::getline(std::wcin, answer);
    for (int number = low; number <= high; ++number) {
        if (answer == std::to_wstring(number)) return std::to_string(number);
    }
    return "";
}

void flagMenu() {
    Flags flags = loadFlags();
    std::cout << "\nFastFlags\n"
                 "  1. Anti-aliasing\n"
                 "  2. Texture quality\n"
                 "  3. Graphics quality level\n"
                 "  4. Turn off grass\n"
                 "  5. Gray sky\n"
                 "  6. Graphics engine\n"
                 "  7. Show my flags\n"
                 "  8. Clear all flags\n"
                 "Choose: ";
    std::wstring choice;
    std::getline(std::wcin, choice);

    std::string value;
    if (choice == L"1") {
        value = askNumber("Samples: 1, 2 or 4", 1, 4);
        if (value.empty() || value == "3") return;
        flags["FIntDebugForceMSAASamples"] = value;
    } else if (choice == L"2") {
        value = askNumber("Texture quality, higher is sharper", 0, 3);
        if (value.empty()) return;
        flags["DFFlagTextureQualityOverrideEnabled"] = "True";
        flags["DFIntTextureQualityOverride"] = value;
    } else if (choice == L"3") {
        value = askNumber("Graphics level", 1, 21);
        if (value.empty()) return;
        flags["DFIntDebugFRMQualityLevelOverride"] = value;
    } else if (choice == L"4") {
        flags["FIntFRMMinGrassDistance"] = "0";
        flags["FIntFRMMaxGrassDistance"] = "0";
    } else if (choice == L"5") {
        flags["FFlagDebugSkyGray"] = "True";
    } else if (choice == L"6") {
        value = askNumber("1 = Direct3D 11, 2 = Vulkan, 3 = OpenGL", 1, 3);
        if (value.empty()) return;
        // Only one engine can be preferred at a time.
        flags.erase("FFlagDebugGraphicsPreferD3D11");
        flags.erase("FFlagDebugGraphicsPreferVulkan");
        flags.erase("FFlagDebugGraphicsPreferOpenGL");
        const char* engine = value == "1" ? "D3D11" : value == "2" ? "Vulkan" : "OpenGL";
        flags["FFlagDebugGraphicsPrefer" + std::string(engine)] = "True";
    } else if (choice == L"7") {
        for (const auto& [name, saved] : flags) std::cout << "  " << name << " = " << saved << '\n';
        if (flags.empty()) std::cout << "No flags set.\n";
        return;
    } else if (choice == L"8") {
        clearFlags(findRoblox());
        std::cout << "Flags cleared.\n";
        return;
    } else {
        return;
    }
    saveFlags(flags);
    applyFlags(findRoblox());
    std::cout << "Saved. Restart Roblox to use it.\n";
}
