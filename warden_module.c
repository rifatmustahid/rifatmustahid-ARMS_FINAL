#include "arms_core.h"
#include "warden_module.h"

static void showGeofenceSummary(int rickId) {
    for (int i = 0; i < MAX_RICK; i++) {
        GeofenceState *state = &db.geofence[i];
        if (state->rick != rickId) continue;
        if (state->active) {
            int minutes = state->outsideSince > 0 ?
                          (int)((nowT() - state->outsideSince) / 60) : 0;
            printf("  GPS Geofence   : OUTSIDE for %d minute(s)%s\n", minutes,
                   state->fineIssued ? " | AUTO FINE ISSUED" : "");
        } else if (state->lastValidFixAt > 0) {
            printf("  GPS Geofence   : No active outside episode\n");
        } else {
            printf("  GPS Geofence   : No GPS history\n");
        }
        return;
    }
    printf("  GPS Geofence   : No GPS history\n");
}

static void fileUnregisteredCase(const StaffAccount *staff, const char *code) {
    printf("  1. Issue Unregistered Vehicle Fine (%.2f BDT)\n", db.licenseFine);
    printf("  0. Cancel\n");
    if (readInt("  Action: ") != 1) return;
    int zoneId = pickZoneForStaff(staff,
                                  "  Current patrol zone ID (0 = cancel): ");
    if (!zoneId) return;
    char note[120];
    snprintf(note, sizeof(note), "Unregistered vehicle '%s' found in %s",
             code, zoneName(zoneId));
    Fine *fine = addFineDetailed(0, FINE_UNREG, zoneId, db.licenseFine,
                                 note, FINE_SOURCE_MANUAL, 0, staff->id);
    if (fine) {
        saveDB();
        printf("  Fine #%d filed for %.2f BDT.\n", fine->id, fine->amount);
    } else {
        printf("  Fine database is full.\n");
    }
    pauseScreen();
}

static void verifyZonePermission(const StaffAccount *staff,
                                 const Rickshaw *rickshaw) {
    int zoneId = pickZoneForStaff(
        staff, "\n  Current checkpoint zone ID (0 = back): ");
    if (!zoneId) return;
    if (rickshaw->homeZone == zoneId) {
        printf("  [PASS] Rickshaw is inside its home operating zone.\n");
    } else if (hasPermission(rickshaw->id, zoneId)) {
        printf("  [PASS] An active operating-zone permit covers %s.\n",
               zoneName(zoneId));
    } else {
        printf("  [VIOLATION] No active permit for %s.\n", zoneName(zoneId));
        char prompt[96];
        snprintf(prompt, sizeof(prompt),
                 "  Issue manual zone fine of %.2f BDT? (1 = Yes, 0 = No): ",
                 db.zoneFine);
        if (readInt(prompt) == 1) {
            char note[120];
            snprintf(note, sizeof(note),
                     "Manual checkpoint violation in %s; home zone: %s",
                     zoneName(zoneId), zoneName(rickshaw->homeZone));
            Fine *fine = addFineDetailed(
                rickshaw->id, FINE_ZONE, zoneId, db.zoneFine, note,
                FINE_SOURCE_MANUAL, 0, staff->id);
            if (fine) {
                saveDB();
                printf("  Fine #%d issued.\n", fine->id);
            }
        }
    }
    pauseScreen();
}

static void fileTrafficCase(const StaffAccount *staff, const Rickshaw *rickshaw) {
    clearScreen();
    title("FILE TRAFFIC FINE / VIOLATION CASE");
    printf("  Target Rickshaw: %s (%s)\n\n", rickshaw->code, rickshaw->driver);
    printf("  1. Unauthorized zone violation   (%.2f BDT)\n", db.zoneFine);
    printf("  2. Expired / invalid license     (%.2f BDT)\n", db.licenseFine);
    printf("  3. Reckless driving / custom case\n");
    printf("  0. Cancel\n");
    int type = readInt("  Case type: ");
    if (type == 0) return;
    int zoneId = pickZoneForStaff(staff, "  Incident zone ID (0 = cancel): ");
    if (!zoneId) return;

    int fineType = FINE_ZONE;
    double amount = db.zoneFine;
    char note[120];
    if (type == 1) {
        snprintf(note, sizeof(note), "Zone violation in %s; home zone: %s",
                 zoneName(zoneId), zoneName(rickshaw->homeZone));
    } else if (type == 2) {
        fineType = FINE_LICENSE;
        amount = db.licenseFine;
        snprintf(note, sizeof(note), "Invalid or expired license in %s",
                 zoneName(zoneId));
    } else if (type == 3) {
        amount = readDouble("  Fine amount in BDT: ");
        if (amount <= 0.0) return;
        char reason[80];
        readLine("  Offence description: ", reason, sizeof(reason));
        snprintf(note, sizeof(note), "%s in %s",
                 reason[0] ? reason : "Traffic offence", zoneName(zoneId));
    } else {
        printf("  Invalid case type.\n");
        pauseScreen();
        return;
    }

    Fine *fine = addFineDetailed(rickshaw->id, fineType, zoneId, amount, note,
                                 FINE_SOURCE_MANUAL, 0, staff->id);
    if (fine) {
        saveDB();
        printf("  Fine #%d filed for %.2f BDT.\n", fine->id, amount);
    } else {
        printf("  Fine database is full.\n");
    }
    pauseScreen();
}

static void showRickshawFineHistory(const Rickshaw *rickshaw) {
    clearScreen();
    title("VIOLATION & FINE RECORD");
    int count = 0;
    for (int i = 0; i < db.nFines; i++) {
        if (db.fines[i].rick == rickshaw->id) {
            printFine(&db.fines[i]);
            count++;
        }
    }
    if (!count) printf("  (No fines recorded for %s)\n", rickshaw->code);
    pauseScreen();
}

void wardenCheckpoint(void) {
    char username[32], password[40];
    clearScreen();
    title("WARDEN / ENFORCEMENT LOGIN  (0 = Previous step)");
    readLine("  Username (0 = back): ", username, sizeof(username));
    if (!username[0] || isBack(username)) return;
    readPassword("  Password (0 = back): ", password, sizeof(password));
    if (!password[0] || isBack(password)) return;
    StaffAccount *staff = authenticateStaff(username, password);
    if (!staff || !staffCanEnforce(staff)) {
        printf("  Invalid enforcement credentials.\n");
        pauseScreen();
        return;
    }

    for (;;) {
        clearScreen();
        applyLateFines();
        title("TRAFFIC WARDEN / POLICE CHECKPOINT  (0 = Previous step)");
        printf("  Officer: %s | %s\n", staff->fullName,
               authorityName(staff->authorityId));
        if (staff->wardId) printf("  Ward scope: %s\n", wardName(staff->wardId));
        if (staff->zoneId) printf("  Zone scope: %s\n", zoneName(staff->zoneId));
        char code[32];
        readLine("\n  Enter Rickshaw ID (0 = back): ", code, sizeof(code));
        if (!code[0] || isBack(code)) return;
        Rickshaw *rickshaw = findRick(code);
        if (!rickshaw) {
            clearScreen();
            title("UNREGISTERED VEHICLE ALERT");
            printf("  '%s' is absent from the ARMS registration database.\n\n", code);
            fileUnregisteredCase(staff, code);
            continue;
        }

        for (;;) {
            clearScreen();
            char expiry[32];
            fmtTime(rickshaw->licenseExpiry, expiry);
            double unpaidAmount = 0.0;
            int unpaidCount = countUnpaidFines(rickshaw->id, &unpaidAmount);
            title("TRAFFIC VERIFICATION & ACTION DESK");
            printf("  Rickshaw ID    : %s [%s]\n", rickshaw->code,
                   rickshaw->active ? "ACTIVE" : "SUSPENDED");
            printf("  Assigned ESP32 : %s\n",
                   rickshaw->esp32DeviceId[0] ?
                   rickshaw->esp32DeviceId : "NOT ASSIGNED");
            printf("  Owner          : %s (Phone: %s)\n",
                   rickshaw->owner, rickshaw->phone);
            printf("  Driver         : %s (NID: %s)\n",
                   rickshaw->driver, rickshaw->driverNid);
            printf("  Home Zone      : %s\n", zoneName(rickshaw->homeZone));
            printf("  License        : %s (Expires: %s)\n",
                   licenseValid(rickshaw) ? "VALID" : "EXPIRED", expiry);
            printf("  Monthly Bills  : %s\n",
                   hasOverdueBill(rickshaw->id) ? "OVERDUE" : "Clear");
            printf("  Unpaid Fines   : %d (%.2f BDT)\n", unpaidCount, unpaidAmount);
            showGeofenceSummary(rickshaw->id);
            line();
            printf("  1. Verify current-zone permit\n");
            printf("  2. File manual traffic case\n");
            printf("  3. View full fine history\n");
            printf("  0. Scan next rickshaw\n");
            int choice = readInt("  Action: ");
            if (choice == 0) break;
            if (choice == 1) verifyZonePermission(staff, rickshaw);
            else if (choice == 2) fileTrafficCase(staff, rickshaw);
            else if (choice == 3) showRickshawFineHistory(rickshaw);
            else { printf("  Invalid choice.\n"); pauseScreen(); }
        }
    }
}
