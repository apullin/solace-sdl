// ui_filebrowser.cpp -- ImGui-based file browser for the SDL2 port of Solace.
// Uses POSIX opendir/readdir/closedir (works on macOS and Linux).

#include "platform.h"
#include <cstring>
#include <cstdlib>
#include <cstdio>
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>
#include <algorithm>
#include <vector>
#include <string>

// Internal entry for a directory listing
struct DirEntry {
    std::string name;
    bool isDir;
};

// Persistent scratch space for the browser
static std::vector<DirEntry> s_entries;
static bool s_needsRefresh = true;

// Read the directory listing into s_entries, applying the filter.
static void RefreshListing(FileBrowser* fb) {
    s_entries.clear();

    DIR* dir = opendir(fb->currentDir);
    if (!dir) return;

    struct dirent* ent;
    while ((ent = readdir(dir)) != nullptr) {
        // Skip "." (current dir) but keep ".." for navigating up
        if (strcmp(ent->d_name, ".") == 0) continue;

        // Build full path and stat it
        char fullpath[2048];
        snprintf(fullpath, sizeof(fullpath), "%s/%s", fb->currentDir, ent->d_name);

        struct stat st;
        if (stat(fullpath, &st) != 0) continue;

        bool isDir = S_ISDIR(st.st_mode);

        // For regular files, apply filter if one is set
        if (!isDir && fb->filter[0] != '\0') {
            // Filter is like "*.ent;*.hex" or "*.rom" -- semicolon-separated
            // Check if the filename matches any of the extension patterns.
            const char* fname = ent->d_name;
            size_t fnameLen = strlen(fname);
            bool matches = false;

            // Parse filter patterns
            char filterCopy[256];
            strncpy(filterCopy, fb->filter, sizeof(filterCopy) - 1);
            filterCopy[sizeof(filterCopy) - 1] = '\0';

            char* saveptr = nullptr;
            char* tok = strtok_r(filterCopy, ";", &saveptr);
            while (tok) {
                // Skip leading whitespace and the "*" prefix
                while (*tok == ' ') tok++;
                const char* ext = tok;
                if (ext[0] == '*') ext++;  // skip "*", leaving ".ent"

                if (ext[0] == '.' && fnameLen > strlen(ext)) {
                    // Case-insensitive suffix match
                    const char* fileSuffix = fname + fnameLen - strlen(ext);
                    if (strcasecmp(fileSuffix, ext) == 0) {
                        matches = true;
                        break;
                    }
                } else if (strcmp(tok, "*.*") == 0 || strcmp(tok, "*") == 0) {
                    matches = true;
                    break;
                }
                tok = strtok_r(nullptr, ";", &saveptr);
            }
            if (!matches) continue;
        }

        DirEntry entry;
        entry.name = ent->d_name;
        entry.isDir = isDir;
        s_entries.push_back(entry);
    }
    closedir(dir);

    // Sort: directories first, then alphabetical (case-insensitive)
    std::sort(s_entries.begin(), s_entries.end(),
        [](const DirEntry& a, const DirEntry& b) {
            if (a.isDir != b.isDir) return a.isDir > b.isDir;  // dirs first
            return strcasecmp(a.name.c_str(), b.name.c_str()) < 0;
        });

    s_needsRefresh = false;
}

void FileBrowser_Open(FileBrowser* fb, const char* title, const char* startDir, const char* filter) {
    fb->isOpen = true;
    fb->fileSelected = false;
    fb->selectedFile[0] = '\0';

    if (title)
        strncpy(fb->title, title, sizeof(fb->title) - 1);
    else
        strncpy(fb->title, "Open File", sizeof(fb->title) - 1);
    fb->title[sizeof(fb->title) - 1] = '\0';

    if (filter) {
        strncpy(fb->filter, filter, sizeof(fb->filter) - 1);
        fb->filter[sizeof(fb->filter) - 1] = '\0';
    } else {
        fb->filter[0] = '\0';
    }

    if (startDir && startDir[0]) {
        strncpy(fb->currentDir, startDir, sizeof(fb->currentDir) - 1);
    } else {
        getcwd(fb->currentDir, sizeof(fb->currentDir));
    }
    fb->currentDir[sizeof(fb->currentDir) - 1] = '\0';

    s_needsRefresh = true;
}

void FileBrowser_Render(FileBrowser* fb) {
    if (!fb->isOpen) return;

    // Open as a modal popup
    const char* popupId = fb->title;
    if (!ImGui::IsPopupOpen(popupId)) {
        ImGui::OpenPopup(popupId);
    }

    ImGui::SetNextWindowSize(ImVec2(600, 450), ImGuiCond_FirstUseEver);
    if (!ImGui::BeginPopupModal(popupId, &fb->isOpen, ImGuiWindowFlags_NoScrollbar)) {
        return;
    }

    // Refresh listing if needed
    if (s_needsRefresh) {
        RefreshListing(fb);
    }

    // Current directory path (read-only display)
    ImGui::Text("Directory: %s", fb->currentDir);
    ImGui::Separator();

    // File listing
    float footerHeight = ImGui::GetFrameHeightWithSpacing() * 2 + 8;
    ImGui::BeginChild("FileList", ImVec2(0, -footerHeight), true);

    for (size_t i = 0; i < s_entries.size(); i++) {
        const DirEntry& entry = s_entries[i];
        char label[512];

        if (entry.isDir) {
            snprintf(label, sizeof(label), "[DIR] %s", entry.name.c_str());
        } else {
            snprintf(label, sizeof(label), "      %s", entry.name.c_str());
        }

        bool isSelected = (strcmp(fb->selectedFile, entry.name.c_str()) == 0);

        if (ImGui::Selectable(label, isSelected, ImGuiSelectableFlags_AllowDoubleClick)) {
            if (entry.isDir) {
                // Navigate into directory
                if (entry.name == "..") {
                    // Go up one level
                    char* sep = strrchr(fb->currentDir, '/');
                    if (sep && sep != fb->currentDir) {
                        *sep = '\0';
                    } else if (sep == fb->currentDir) {
                        fb->currentDir[1] = '\0';  // root "/"
                    }
                } else {
                    // Append directory name
                    size_t len = strlen(fb->currentDir);
                    if (len > 0 && fb->currentDir[len - 1] != '/') {
                        strncat(fb->currentDir, "/", sizeof(fb->currentDir) - len - 1);
                    }
                    strncat(fb->currentDir, entry.name.c_str(),
                            sizeof(fb->currentDir) - strlen(fb->currentDir) - 1);
                }
                fb->selectedFile[0] = '\0';
                s_needsRefresh = true;
            } else {
                // Select file
                strncpy(fb->selectedFile, entry.name.c_str(), sizeof(fb->selectedFile) - 1);
                fb->selectedFile[sizeof(fb->selectedFile) - 1] = '\0';

                // Double-click confirms
                if (ImGui::IsMouseDoubleClicked(0)) {
                    fb->fileSelected = true;
                    fb->isOpen = false;
                    // Build full path in selectedFile
                    char fullpath[2048];
                    snprintf(fullpath, sizeof(fullpath), "%s/%s", fb->currentDir, fb->selectedFile);
                    strncpy(fb->selectedFile, fullpath, sizeof(fb->selectedFile) - 1);
                    fb->selectedFile[sizeof(fb->selectedFile) - 1] = '\0';
                    ImGui::EndChild();
                    ImGui::EndPopup();
                    return;
                }
            }
        }
    }
    ImGui::EndChild();

    // Selected file display
    ImGui::Text("Selected: %s", fb->selectedFile);

    // OK / Cancel buttons
    float buttonWidth = 120;
    float spacing = 10;
    float totalWidth = buttonWidth * 2 + spacing;
    ImGui::SetCursorPosX((ImGui::GetWindowWidth() - totalWidth) * 0.5f);

    bool hasSelection = fb->selectedFile[0] != '\0';
    if (!hasSelection) ImGui::BeginDisabled();
    if (ImGui::Button("OK", ImVec2(buttonWidth, 0))) {
        fb->fileSelected = true;
        fb->isOpen = false;
        // Build full path
        char fullpath[2048];
        snprintf(fullpath, sizeof(fullpath), "%s/%s", fb->currentDir, fb->selectedFile);
        strncpy(fb->selectedFile, fullpath, sizeof(fb->selectedFile) - 1);
        fb->selectedFile[sizeof(fb->selectedFile) - 1] = '\0';
        ImGui::EndPopup();
        if (!hasSelection) ImGui::EndDisabled();
        return;
    }
    if (!hasSelection) ImGui::EndDisabled();

    ImGui::SameLine(0, spacing);
    if (ImGui::Button("Cancel", ImVec2(buttonWidth, 0))) {
        fb->isOpen = false;
        fb->selectedFile[0] = '\0';
        fb->fileSelected = false;
        ImGui::EndPopup();
        return;
    }

    ImGui::EndPopup();
}
