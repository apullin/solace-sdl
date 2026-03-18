// Solace 3.2 SDL2 Port -- Disk Management Window
//
// Provides ImGui-based disk drive management for the Northstar disk controller.
// Supports 4 drives (A-D) with load, create, save, eject, and property display.

#include "platform.h"
#include <cstdio>
#include <cstring>

extern "C" {
#include "vdisk_svn.h"
#include "vdisk_svnlib.h"
}

// ========================================================================
// Per-drive UI state, updated by UI_DiskNotify and polled each frame
// ========================================================================

static constexpr int NUM_DRIVES = 4;

struct DriveUIState {
    // Cached state from core (updated via notify + polling)
    bool occupied   = false;
    bool selected   = false;
    bool motorOn    = false;

    // Disk properties (valid only when occupied)
    int  sides      = 0;
    int  tracks     = 0;
    int  sectors    = 0;
    int  density    = 0;       // 1=single, 2=double
    bool writeProt  = false;
    char filename[SVD_FILENAME_SIZE] = {};
    char label[SVD_LABEL_SIZE]       = {};

    // UI input buffers
    char loadPath[SVD_FILENAME_SIZE] = {};
    char savePath[SVD_FILENAME_SIZE] = {};

    // New disk creation parameters
    int  newSides    = 2;      // 1 or 2
    int  newDensity  = 2;      // 1=single, 2=double
    bool newWP       = false;
    char newLabel[SVD_LABEL_SIZE] = {};
    bool showNewDisk = false;
    bool showSaveAs  = false;

    // Status message (transient feedback)
    char statusMsg[256] = {};
};

static DriveUIState driveState[NUM_DRIVES];
static bool stateInitialized = false;

// ========================================================================
// Refresh cached properties from the core for one drive
// ========================================================================

static void RefreshDriveState(int driveIdx)
{
    // Core uses 1-based drive numbering
    int unit = driveIdx + 1;
    DriveUIState &ds = driveState[driveIdx];

    int val = 0;
    int stat;

    // Empty / occupied
    stat = GetDiskProp(unit, VDPROP_EMPTY, &val);
    if (stat == VDPROP_OK) {
        ds.occupied = (val == 0);
    } else {
        ds.occupied = false;
    }

    // Selected
    stat = GetDiskProp(unit, VDPROP_SELECTED, &val);
    if (stat == VDPROP_OK) {
        ds.selected = (val != 0);
    } else {
        ds.selected = false;
    }

    // The remaining properties are only valid when a disk is present
    if (!ds.occupied) {
        ds.sides = 0;
        ds.tracks = 0;
        ds.sectors = 0;
        ds.density = 0;
        ds.writeProt = false;
        ds.filename[0] = '\0';
        ds.label[0] = '\0';
        return;
    }

    // Sides
    stat = GetDiskProp(unit, VDPROP_SIDES, &val);
    if (stat == VDPROP_OK) ds.sides = val;

    // Tracks
    stat = GetDiskProp(unit, VDPROP_TRACKS, &val);
    if (stat == VDPROP_OK) ds.tracks = val;

    // Sectors
    stat = GetDiskProp(unit, VDPROP_SECTORS, &val);
    if (stat == VDPROP_OK) ds.sectors = val;

    // Density
    stat = GetDiskProp(unit, VDPROP_DENSITY, &val);
    if (stat == VDPROP_OK) ds.density = val;

    // Write-protect
    stat = GetDiskProp(unit, VDPROP_READONLY, &val);
    if (stat == VDPROP_OK) ds.writeProt = (val != 0);

    // Filename -- GetDiskProp stores a char* cast to int (legacy API)
    stat = GetDiskProp(unit, VDPROP_FILENAME, &val);
    if (stat == VDPROP_OK && val != 0) {
        const char *fn = reinterpret_cast<const char *>(static_cast<intptr_t>(val));
        strncpy(ds.filename, fn, SVD_FILENAME_SIZE - 1);
        ds.filename[SVD_FILENAME_SIZE - 1] = '\0';
    } else {
        ds.filename[0] = '\0';
    }

    // Label
    stat = GetDiskProp(unit, VDPROP_LABEL, &val);
    if (stat == VDPROP_OK && val != 0) {
        const char *lb = reinterpret_cast<const char *>(static_cast<intptr_t>(val));
        strncpy(ds.label, lb, SVD_LABEL_SIZE - 1);
        ds.label[SVD_LABEL_SIZE - 1] = '\0';
    } else {
        ds.label[0] = '\0';
    }
}

// ========================================================================
// Refresh all drives
// ========================================================================

static void RefreshAllDrives()
{
    for (int i = 0; i < NUM_DRIVES; i++) {
        RefreshDriveState(i);
    }
}

// ========================================================================
// Render the properties section for one drive tab
// ========================================================================

static void RenderDriveProperties(int driveIdx)
{
    DriveUIState &ds = driveState[driveIdx];

    if (!ds.occupied) {
        ImGui::TextColored(ImVec4(0.6f, 0.6f, 0.6f, 1.0f), "No disk in drive");
        return;
    }

    // File path
    ImGui::Text("File: %s", ds.filename[0] ? ds.filename : "(unknown)");

    ImGui::Spacing();

    // Properties in a compact table
    if (ImGui::BeginTable("DiskProps", 2, ImGuiTableFlags_SizingStretchProp)) {
        ImGui::TableSetupColumn("Property", ImGuiTableColumnFlags_WidthFixed, 100.0f);
        ImGui::TableSetupColumn("Value");

        ImGui::TableNextRow();
        ImGui::TableNextColumn(); ImGui::Text("Density:");
        ImGui::TableNextColumn();
        if (ds.density == 1)
            ImGui::Text("Single (256B/sector)");
        else if (ds.density == 2)
            ImGui::Text("Double (512B/sector)");
        else
            ImGui::Text("Unknown (%d)", ds.density);

        ImGui::TableNextRow();
        ImGui::TableNextColumn(); ImGui::Text("Sides:");
        ImGui::TableNextColumn();
        ImGui::Text("%s (%d)", (ds.sides == 1) ? "Single" : "Double", ds.sides);

        ImGui::TableNextRow();
        ImGui::TableNextColumn(); ImGui::Text("Tracks:");
        ImGui::TableNextColumn(); ImGui::Text("%d", ds.tracks);

        ImGui::TableNextRow();
        ImGui::TableNextColumn(); ImGui::Text("Sectors:");
        ImGui::TableNextColumn(); ImGui::Text("%d per track", ds.sectors);

        ImGui::EndTable();
    }

    // Write-protect toggle
    ImGui::Spacing();
    bool wp = ds.writeProt;
    if (ImGui::Checkbox("Write Protected", &wp)) {
        if (wp != ds.writeProt) {
            int unit = driveIdx + 1;
            SetDiskProp(unit, VDPROP_READONLY, wp ? 1 : 0);
            ds.writeProt = wp;
        }
    }

    // Label (read-only display, truncated)
    if (ds.label[0]) {
        ImGui::Spacing();
        ImGui::TextWrapped("Label: %.200s", ds.label);
    }
}

// ========================================================================
// Render the status indicators for one drive
// ========================================================================

static void RenderDriveStatus(int driveIdx)
{
    DriveUIState &ds = driveState[driveIdx];

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();

    // Motor status
    ImVec4 motorColor = ds.motorOn
        ? ImVec4(0.2f, 1.0f, 0.2f, 1.0f)
        : ImVec4(0.5f, 0.5f, 0.5f, 1.0f);
    ImGui::TextColored(motorColor, "Motor: %s", ds.motorOn ? "ON" : "OFF");

    ImGui::SameLine(0.0f, 20.0f);

    // Selected status
    ImVec4 selColor = ds.selected
        ? ImVec4(1.0f, 1.0f, 0.2f, 1.0f)
        : ImVec4(0.5f, 0.5f, 0.5f, 1.0f);
    ImGui::TextColored(selColor, "Selected: %s", ds.selected ? "YES" : "NO");

    ImGui::SameLine(0.0f, 20.0f);

    // Occupied status
    ImVec4 occColor = ds.occupied
        ? ImVec4(0.3f, 0.7f, 1.0f, 1.0f)
        : ImVec4(0.5f, 0.5f, 0.5f, 1.0f);
    ImGui::TextColored(occColor, "%s", ds.occupied ? "Disk Loaded" : "Empty");
}

// ========================================================================
// Render "New Disk" creation sub-panel
// ========================================================================

static void RenderNewDiskPanel(int driveIdx)
{
    DriveUIState &ds = driveState[driveIdx];

    ImGui::Indent();

    // Density selection
    ImGui::Text("Density:");
    ImGui::SameLine();
    ImGui::RadioButton("Single##newden", &ds.newDensity, 1);
    ImGui::SameLine();
    ImGui::RadioButton("Double##newden", &ds.newDensity, 2);

    // Sides selection
    ImGui::Text("Sides:  ");
    ImGui::SameLine();
    ImGui::RadioButton("Single##newsid", &ds.newSides, 1);
    ImGui::SameLine();
    ImGui::RadioButton("Double##newsid", &ds.newSides, 2);

    // Write-protect
    ImGui::Checkbox("Write Protected##newwp", &ds.newWP);

    // File path for saving
    ImGui::SetNextItemWidth(-100.0f);
    ImGui::InputText("##newsavepath", ds.savePath, sizeof(ds.savePath));
    ImGui::SameLine();
    if (ImGui::Button("Create")) {
        if (ds.savePath[0] == '\0') {
            snprintf(ds.statusMsg, sizeof(ds.statusMsg),
                     "Enter a file path for the new disk image");
        } else {
            // Check if this file is already in use
            int inUse = DiskInUse(ds.savePath);
            if (inUse != 0) {
                snprintf(ds.statusMsg, sizeof(ds.statusMsg),
                         "File already in use in drive %c", 'A' + inUse - 1);
            } else {
                // Format a new blank Northstar disk:
                // 35 tracks, 10 sectors, specified density and sides
                char emptyLabel[SVD_LABEL_SIZE] = {};
                strncpy(emptyLabel, ds.newLabel, SVD_LABEL_SIZE - 1);
                int stat = svn_format(ds.savePath,
                                      ds.newSides, 35, 10,
                                      ds.newDensity,
                                      ds.newWP ? 1 : 0,
                                      emptyLabel,
                                      (char)0xE5);
                if (stat != SVD_OK) {
                    snprintf(ds.statusMsg, sizeof(ds.statusMsg),
                             "Error creating disk: %s", vdisk_errstring(stat));
                } else {
                    // Now insert the newly created disk into this drive
                    // First eject any existing disk
                    int unit = driveIdx + 1;
                    int empty = 0;
                    GetDiskProp(unit, VDPROP_EMPTY, &empty);
                    if (!empty) {
                        svd_remove_disk(unit);
                    }
                    stat = svd_insert_disk(unit, ds.savePath);
                    if (stat != SVD_OK) {
                        snprintf(ds.statusMsg, sizeof(ds.statusMsg),
                                 "Disk created but failed to insert: %s",
                                 vdisk_errstring(stat));
                    } else {
                        snprintf(ds.statusMsg, sizeof(ds.statusMsg),
                                 "New disk created and loaded");
                        ds.showNewDisk = false;
                        RefreshDriveState(driveIdx);
                    }
                }
            }
        }
    }

    ImGui::Unindent();
}

// ========================================================================
// Render "Save As" sub-panel (copy current disk to new file)
// ========================================================================

static void RenderSaveAsPanel(int driveIdx)
{
    DriveUIState &ds = driveState[driveIdx];

    if (!ds.occupied) {
        ImGui::Text("No disk to save.");
        ds.showSaveAs = false;
        return;
    }

    ImGui::Indent();

    ImGui::Text("Save current disk image to a new file:");
    ImGui::SetNextItemWidth(-80.0f);
    ImGui::InputText("##saveaspath", ds.savePath, sizeof(ds.savePath));
    ImGui::SameLine();
    if (ImGui::Button("Save")) {
        if (ds.savePath[0] == '\0') {
            snprintf(ds.statusMsg, sizeof(ds.statusMsg),
                     "Enter a destination file path");
        } else {
            // Read current disk info and write to new file
            int unit = driveIdx + 1;
            int format, sides, tracks, sectors, density, wp, maxss;
            char label[SVD_LABEL_SIZE] = {};

            int stat = svdlib_read_disk_info(ds.filename,
                                             &format, &sides, &tracks,
                                             &sectors, &density, &wp,
                                             label, &maxss);
            if (stat != SVD_OK) {
                snprintf(ds.statusMsg, sizeof(ds.statusMsg),
                         "Error reading source disk: %s", vdisk_errstring(stat));
            } else {
                // Create a copy: format a new disk, then copy sectors
                stat = svn_format(ds.savePath, sides, tracks, sectors,
                                  density, wp, label, (char)0xE5);
                if (stat != SVD_OK) {
                    snprintf(ds.statusMsg, sizeof(ds.statusMsg),
                             "Error creating target: %s", vdisk_errstring(stat));
                } else {
                    // Copy all sectors from source to destination
                    svd_t srcDisk, dstDisk;
                    stat = svnlib_open(ds.filename, 1, &srcDisk);
                    if (stat != SVD_OK) {
                        snprintf(ds.statusMsg, sizeof(ds.statusMsg),
                                 "Error opening source for copy: %s",
                                 vdisk_errstring(stat));
                    } else {
                        stat = svnlib_open(ds.savePath, 1, &dstDisk);
                        if (stat != SVD_OK) {
                            svnlib_flush(&srcDisk);
                            snprintf(ds.statusMsg, sizeof(ds.statusMsg),
                                     "Error opening dest for copy: %s",
                                     vdisk_errstring(stat));
                        } else {
                            // Copy sector by sector
                            bool copyOk = true;
                            for (int side = 0; side < sides && copyOk; side++) {
                                for (int trk = 0; trk < tracks && copyOk; trk++) {
                                    for (int sec = 0; sec < sectors && copyOk; sec++) {
                                        unsigned char secbuf[1024];
                                        int secDen = 0, secBytes = 0;
                                        stat = svnlib_read_raw_sector(
                                            &srcDisk, side, trk, sec,
                                            &secDen, &secBytes, secbuf);
                                        if (stat != SVD_OK) {
                                            copyOk = false;
                                            break;
                                        }
                                        stat = svnlib_write_raw_sector(
                                            &dstDisk, side, trk, sec,
                                            secDen, secBytes, secbuf);
                                        if (stat != SVD_OK) {
                                            copyOk = false;
                                            break;
                                        }
                                    }
                                }
                            }
                            svnlib_flush(&dstDisk);
                            svnlib_flush(&srcDisk);

                            if (copyOk) {
                                snprintf(ds.statusMsg, sizeof(ds.statusMsg),
                                         "Disk saved to: %s", ds.savePath);
                                ds.showSaveAs = false;
                            } else {
                                snprintf(ds.statusMsg, sizeof(ds.statusMsg),
                                         "Error during sector copy: %s",
                                         vdisk_errstring(stat));
                            }
                        }
                    }
                }
            }
        }
    }

    ImGui::Unindent();
}

// ========================================================================
// Render file operations for one drive tab
// ========================================================================

static void RenderDriveFileOps(int driveIdx)
{
    DriveUIState &ds = driveState[driveIdx];
    int unit = driveIdx + 1;

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Text("File Operations");
    ImGui::Spacing();

    // --- Load Image ---
    ImGui::SetNextItemWidth(-140.0f);
    ImGui::InputText("##loadpath", ds.loadPath, sizeof(ds.loadPath));
    ImGui::SameLine();
    if (ImGui::Button("Load Image")) {
        if (ds.loadPath[0] == '\0') {
            snprintf(ds.statusMsg, sizeof(ds.statusMsg),
                     "Enter a file path to load");
        } else {
            // Check if already in use
            int inUse = DiskInUse(ds.loadPath);
            if (inUse != 0) {
                snprintf(ds.statusMsg, sizeof(ds.statusMsg),
                         "Disk already in use in drive %c", 'A' + inUse - 1);
            } else {
                // Eject current disk if present
                int empty = 0;
                GetDiskProp(unit, VDPROP_EMPTY, &empty);
                if (!empty) {
                    svd_remove_disk(unit);
                }
                int stat = svd_insert_disk(unit, ds.loadPath);
                if (stat != SVD_OK) {
                    snprintf(ds.statusMsg, sizeof(ds.statusMsg),
                             "Error loading disk: %s", vdisk_errstring(stat));
                } else {
                    snprintf(ds.statusMsg, sizeof(ds.statusMsg),
                             "Disk loaded successfully");
                    RefreshDriveState(driveIdx);
                }
            }
        }
    }

    // --- Button row: New Disk / Save As / Eject ---
    if (ImGui::Button("New Disk")) {
        ds.showNewDisk = !ds.showNewDisk;
        ds.showSaveAs = false;
        // Initialize default new-disk params
        ds.newSides = 2;
        ds.newDensity = 2;
        ds.newWP = false;
        ds.savePath[0] = '\0';
        ds.newLabel[0] = '\0';
    }
    ImGui::SameLine();
    if (ImGui::Button("Save As...")) {
        if (!ds.occupied) {
            snprintf(ds.statusMsg, sizeof(ds.statusMsg),
                     "No disk to save");
        } else {
            ds.showSaveAs = !ds.showSaveAs;
            ds.showNewDisk = false;
            ds.savePath[0] = '\0';
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("Eject")) {
        if (ds.occupied) {
            svd_remove_disk(unit);
            snprintf(ds.statusMsg, sizeof(ds.statusMsg), "Disk ejected");
            RefreshDriveState(driveIdx);
        } else {
            snprintf(ds.statusMsg, sizeof(ds.statusMsg),
                     "Drive is already empty");
        }
    }

    // --- New Disk sub-panel ---
    if (ds.showNewDisk) {
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Text("Create New Northstar Disk Image");
        RenderNewDiskPanel(driveIdx);
    }

    // --- Save As sub-panel ---
    if (ds.showSaveAs) {
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Text("Save Disk Image As...");
        RenderSaveAsPanel(driveIdx);
    }
}

// ========================================================================
// Main Disk_Render -- called each frame from the main loop
// ========================================================================

void Disk_Render()
{
    if (!g_platform.showDisk) return;

    // One-time initialization: poll all drive states
    if (!stateInitialized) {
        RefreshAllDrives();
        stateInitialized = true;
    }

    ImGui::SetNextWindowSize(ImVec2(520, 440), ImGuiCond_FirstUseEver);
    if (ImGui::Begin("Disk Management", &g_platform.showDisk)) {

        // Controller status line
        {
            int installed = 0;
            int numDrives = 0;
            GetDiskControllerProp(VDCPROP_INSTALLED, &installed);
            GetDiskControllerProp(VDCPROP_DRIVES, &numDrives);
            if (installed) {
                ImGui::Text("Northstar Disk Controller: Installed (%d drive%s)",
                            numDrives, numDrives != 1 ? "s" : "");
            } else {
                ImGui::TextColored(ImVec4(1.0f, 0.4f, 0.4f, 1.0f),
                                   "Northstar Disk Controller: Not Installed");
            }
        }
        ImGui::Separator();

        // Tab bar: one tab per drive
        if (ImGui::BeginTabBar("DriveTabs")) {

            // Determine how many drives the controller supports
            int numDrives = 4;
            GetDiskControllerProp(VDCPROP_DRIVES, &numDrives);
            if (numDrives > NUM_DRIVES) numDrives = NUM_DRIVES;

            for (int driveIdx = 0; driveIdx < numDrives; driveIdx++) {

                char tabLabel[32];
                DriveUIState &ds = driveState[driveIdx];

                // Include an indicator in the tab label
                if (ds.occupied) {
                    if (ds.motorOn)
                        snprintf(tabLabel, sizeof(tabLabel), "Drive %c [*]",
                                 'A' + driveIdx);
                    else
                        snprintf(tabLabel, sizeof(tabLabel), "Drive %c [=]",
                                 'A' + driveIdx);
                } else {
                    snprintf(tabLabel, sizeof(tabLabel), "Drive %c [ ]",
                             'A' + driveIdx);
                }

                // Push unique ID to avoid collisions between tabs
                ImGui::PushID(driveIdx);

                if (ImGui::BeginTabItem(tabLabel)) {

                    // Status indicators
                    RenderDriveStatus(driveIdx);

                    ImGui::Spacing();
                    ImGui::Separator();
                    ImGui::Spacing();

                    // Disk properties
                    RenderDriveProperties(driveIdx);

                    // File operations
                    RenderDriveFileOps(driveIdx);

                    // Status message
                    if (ds.statusMsg[0]) {
                        ImGui::Spacing();
                        ImGui::Separator();
                        ImGui::TextColored(ImVec4(1.0f, 1.0f, 0.4f, 1.0f),
                                           "%s", ds.statusMsg);
                    }

                    ImGui::EndTabItem();
                }

                ImGui::PopID();
            }

            ImGui::EndTabBar();
        }
    }
    ImGui::End();
}

// ========================================================================
// UI_DiskNotify -- callback from the core emulator
//
// Called from vdisk_svn.c whenever drive state changes.
// unit: 1-4 for drive events, 0 for controller-wide events.
// notify: one of SVD_NOTIFY_* constants.
// ========================================================================

extern "C" void UI_DiskNotify(int unit, int notify)
{
    switch (notify) {

        case SVD_NOTIFY_EMPTY:
            if (unit >= 1 && unit <= NUM_DRIVES) {
                DriveUIState &ds = driveState[unit - 1];
                ds.occupied = false;
                ds.motorOn  = false;
                ds.selected = false;
                ds.filename[0] = '\0';
                ds.label[0] = '\0';
                ds.sides = 0;
                ds.tracks = 0;
                ds.sectors = 0;
                ds.density = 0;
                ds.writeProt = false;
            }
            break;

        case SVD_NOTIFY_OCCUPIED:
            if (unit >= 1 && unit <= NUM_DRIVES) {
                RefreshDriveState(unit - 1);
            }
            break;

        case SVD_NOTIFY_DISKOFF:
            if (unit >= 1 && unit <= NUM_DRIVES) {
                driveState[unit - 1].motorOn = false;
                driveState[unit - 1].selected = false;
            }
            break;

        case SVD_NOTIFY_DISKON:
            if (unit >= 1 && unit <= NUM_DRIVES) {
                driveState[unit - 1].motorOn = true;
                driveState[unit - 1].selected = true;
            }
            break;

        case SVD_NOTIFY_CONTROLLER:
            // Major controller state change -- refresh everything
            RefreshAllDrives();
            break;
    }
}
