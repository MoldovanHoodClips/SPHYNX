// Profiles: a named copy of your cursor, font and FastFlags.
#pragma once

const char* const PROFILE_FILES[] = {"ArrowCursor.png", "ArrowFarCursor.png", "font.ttf", "flags.txt"};

// Where Sphynx keeps the current version of each of those files.
fs::path currentFile(const std::string& name) {
    return name == "flags.txt" ? sphynxFile("flags.txt") : savedFile(name.c_str());
}

fs::path profileFolder(const std::wstring& name) {
    bool plain = !name.empty() && name.find_first_not_of(
        L"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 -_") == std::wstring::npos;
    if (!plain || name.back() == L' ') {
        throw std::runtime_error("Give the profile a name using letters, numbers, spaces, - or _");
    }
    return localAppData() / "Sphynx" / "profiles" / name;
}

std::vector<std::wstring> listProfiles() {
    std::vector<std::wstring> names;
    fs::path folder = localAppData() / "Sphynx" / "profiles";
    if (fs::exists(folder)) {
        for (const auto& entry : fs::directory_iterator(folder)) {
            if (entry.is_directory()) names.push_back(entry.path().filename().wstring());
        }
    }
    return names;
}

// Copy a file, or remove the target if there is nothing to copy.
void mirror(const fs::path& source, const fs::path& target) {
    if (fs::exists(source)) {
        fs::create_directories(target.parent_path());
        fs::copy_file(source, target, fs::copy_options::overwrite_existing);
    } else {
        fs::remove(target);
    }
}

void saveProfile(const std::wstring& name) {
    fs::path folder = profileFolder(name);
    fs::create_directories(folder);
    for (const char* file : PROFILE_FILES) mirror(currentFile(file), folder / file);
}

void loadProfile(const std::wstring& name) {
    fs::path folder = profileFolder(name);
    if (!fs::exists(folder)) throw std::runtime_error("There is no profile with that name");
    fs::path roblox = findRoblox();

    // Go back to Roblox's own look first, then put the profile on top.
    defaultCursor(roblox);
    defaultFont(roblox);
    clearFlags(roblox);
    for (const char* file : PROFILE_FILES) mirror(folder / file, currentFile(file));
    applySaved(roblox);
    applyFlags(roblox);
}
