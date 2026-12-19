#include "arms_core.h"
#include "admin_module.h"

static int adminPickAuthority(const char *prompt) {
    if (db.nAuthorities == 0) {
        printf("  No local authorities configured.\n");
        return 0;
    }
    for (;;) {
        printf("  Local Authorities:\n");
        for (int i = 0; i < db.nAuthorities; i++) {
            LocalAuthority *authority = &db.authorities[i];
            if (authority->active)
                printf("    %d. %s (%s)\n", authority->id, authority->name,
                       authorityTypeName(authority->type));
        }
        int id = readInt(prompt);
        if (id == 0) return 0;
        LocalAuthority *authority = authorityById(id);
        if (authority && authority->active) return id;
        printf("  Invalid local authority.\n");
    }
}

static int adminPickWard(int authorityId, const char *prompt, int allowZero) {
    for (;;) {
        int count = 0;
        printf("  Wards under %s:\n", authorityName(authorityId));
        for (int i = 0; i < db.nWards; i++) {
            Ward *ward = &db.wards[i];
            if (ward->active && ward->authorityId == authorityId) {
                printf("    %d. %s\n", ward->id, ward->name);
                count++;
            }
        }
        if (!count) {
            printf("  No wards have been added for this authority.\n");
            return 0;
        }
        int id = readInt(prompt);
        if (id == 0 && allowZero) return 0;
        Ward *ward = wardById(id);
        if (ward && ward->active && ward->authorityId == authorityId) return id;
        printf("  Invalid ward for this authority.\n");
    }
}

static void adminAddAuthority(void) {
    clearScreen();
    title("ADD LOCAL AUTHORITY  (0 = Previous step)");
    if (db.nAuthorities >= MAX_AUTHORITIES) {
        printf("  Local authority limit reached.\n");
        pauseScreen();
        return;
    }
    printf("  1. City Corporation\n");
    printf("  2. Pourashava\n");
    printf("  3. Union Parishad\n");
    int type = readInt("  Authority type (0 = back): ");
    if (type == 0) return;
    if (type < AUTH_CITY_CORPORATION || type > AUTH_UNION_PARISHAD) {
        printf("  Invalid authority type.\n");
        pauseScreen();
        return;
    }
    char name[64];
    readLine("  Authority name: ", name, sizeof(name));
    if (!name[0] || isBack(name)) return;
    LocalAuthority *authority = &db.authorities[db.nAuthorities];
    memset(authority, 0, sizeof(*authority));
    authority->id = db.nAuthorities + 1;
    snprintf(authority->name, sizeof(authority->name), "%s", name);
    authority->type = type;
    authority->active = 1;
    db.nAuthorities++;
    saveDB();
    printf("  Added %s '%s' with ID %d.\n",
           authorityTypeName(type), authority->name, authority->id);
    pauseScreen();
}

static void adminAddWard(void) {
    clearScreen();
    title("ADD WARD  (0 = Previous step)");
    if (db.nWards >= MAX_WARDS) {
        printf("  Ward limit reached.\n");
        pauseScreen();
        return;
    }
    int authorityId = adminPickAuthority("  Authority ID (0 = back): ");
    if (!authorityId) return;
    LocalAuthority *authority = authorityById(authorityId);
    if (authority->type == AUTH_UNION_PARISHAD) {
        int count = 0;
        for (int i = 0; i < db.nWards; i++)
            if (db.wards[i].active && db.wards[i].authorityId == authorityId) count++;
        if (count >= 9) {
            printf("  A Union Parishad already has its nine general wards.\n");
            pauseScreen();
            return;
        }
    }
    char name[40];
    readLine("  Ward name or number: ", name, sizeof(name));
    if (!name[0] || isBack(name)) return;
    Ward *ward = &db.wards[db.nWards];
    memset(ward, 0, sizeof(*ward));
    ward->id = db.nWards + 1;
    snprintf(ward->name, sizeof(ward->name), "%s", name);
    ward->authorityId = authorityId;
    ward->active = 1;
    db.nWards++;
    saveDB();
    printf("  Ward '%s' added under %s.\n", ward->name, authority->name);
    pauseScreen();
}

static void adminAddOperatingZone(void) {
    clearScreen();
    title("ADD CIRCULAR OPERATING ZONE  (0 = Previous step)");
    if (db.nZones >= MAX_ZONES) {
        printf("  Operating zone limit reached.\n");
        pauseScreen();
        return;
    }
    int authorityId = adminPickAuthority("  Authority ID (0 = back): ");
    if (!authorityId) return;
    int wardId = adminPickWard(authorityId, "  Ward ID (0 = back): ", 0);
    if (!wardId) return;
    char name[40];
    readLine("  Operating zone name: ", name, sizeof(name));
    if (!name[0] || isBack(name)) return;
    double radius = readDouble("  Radius in metres (0 = configure later): ");
    double latitude = 0.0, longitude = 0.0, buffer = 50.0;
    if (radius > 0.0) {
        latitude = readDouble("  Centre latitude: ");
        longitude = readDouble("  Centre longitude: ");
        buffer = readDouble("  GPS boundary buffer in metres (recommended 50): ");
        if (latitude < -90.0 || latitude > 90.0 ||
            longitude < -180.0 || longitude > 180.0 || buffer < 0.0) {
            printf("  Invalid geofence values.\n");
            pauseScreen();
            return;
        }
    }
    Zone *zone = &db.zones[db.nZones];
    memset(zone, 0, sizeof(*zone));
    zone->id = db.nZones + 1;
    snprintf(zone->name, sizeof(zone->name), "%s", name);
    zone->authorityId = authorityId;
    zone->wardId = wardId;
    zone->centerLatitude = latitude;
    zone->centerLongitude = longitude;
    zone->radiusMeters = radius;
    zone->boundaryBufferMeters = buffer;
    zone->geofenceEnabled = radius > 0.0;
    zone->active = 1;
    db.nZones++;
    saveDB();
    printf("  Operating zone '%s' created with ID %d.\n", zone->name, zone->id);
    pauseScreen();
}

static void adminConfigureZoneGeofence(void) {
    clearScreen();
    title("CONFIGURE ZONE GPS CIRCLE  (0 = Previous step)");
    int zoneId = pickZone("  Zone ID (0 = back): ");
    if (!zoneId) return;
    Zone *zone = zoneById(zoneId);
    printf("  Current centre: %.6f, %.6f | Radius: %.1f m | Buffer: %.1f m\n",
           zone->centerLatitude, zone->centerLongitude,
           zone->radiusMeters, zone->boundaryBufferMeters);
    double latitude = readDouble("  New centre latitude: ");
    double longitude = readDouble("  New centre longitude: ");
    double radius = readDouble("  Radius in metres: ");
    double buffer = readDouble("  GPS boundary buffer in metres: ");
    if (latitude < -90.0 || latitude > 90.0 ||
        longitude < -180.0 || longitude > 180.0 ||
        radius <= 0.0 || buffer < 0.0) {
        printf("  Invalid geofence values.\n");
        pauseScreen();
        return;
    }
    zone->centerLatitude = latitude;
    zone->centerLongitude = longitude;
    zone->radiusMeters = radius;
    zone->boundaryBufferMeters = buffer;
    zone->geofenceEnabled = 1;
    saveDB();
    printf("  GPS circle enabled for %s.\n", zone->name);
    pauseScreen();
}

static void adminListJurisdictions(void) {
    clearScreen();
    title("LOCAL AUTHORITIES, WARDS & OPERATING ZONES");
    for (int i = 0; i < db.nAuthorities; i++) {
        LocalAuthority *authority = &db.authorities[i];
        printf("  [%d] %s | %s\n", authority->id, authority->name,
               authorityTypeName(authority->type));
        for (int w = 0; w < db.nWards; w++) {
            Ward *ward = &db.wards[w];
            if (ward->authorityId != authority->id) continue;
            printf("       Ward #%d: %s\n", ward->id, ward->name);
            for (int z = 0; z < db.nZones; z++) {
                Zone *zone = &db.zones[z];
                if (zone->wardId == ward->id)
                    printf("          Zone #%d: %s | GPS %s | radius %.0f m\n",
                           zone->id, zone->name,
                           zone->geofenceEnabled ? "ON" : "SETUP REQUIRED",
                           zone->radiusMeters);
            }
        }
        line();
    }
    printf("  Authorities: %d | Wards: %d | Operating Zones: %d\n",
           db.nAuthorities, db.nWards, db.nZones);
    pauseScreen();
}

static int usernameExists(const char *username) {
    for (int i = 0; i < db.nStaff; i++)
        if (strcmp(db.staff[i].username, username) == 0) return 1;
    return 0;
}

static void adminAddStaff(void) {
    clearScreen();
    title("ADD JURISDICTION STAFF ACCOUNT  (0 = Previous step)");
    if (db.nStaff >= MAX_STAFF) {
        printf("  Staff account limit reached.\n");
        pauseScreen();
        return;
    }
    char username[32], password[40], fullName[40];
    readLine("  Username: ", username, sizeof(username));
    if (!username[0] || isBack(username)) return;
    if (usernameExists(username)) {
        printf("  That username already exists.\n");
        pauseScreen();
        return;
    }
    readLine("  Staff name/title: ", fullName, sizeof(fullName));
    readPassword("  Initial password: ", password, sizeof(password));
    if (!password[0]) return;
    printf("  1. Authority Administrator\n");
    printf("  2. Permit Officer\n");
    printf("  3. Ward Officer\n");
    printf("  4. Warden / Enforcement\n");
    printf("  5. Auditor\n");
    int role = readInt("  Role: ");
    if (role < ROLE_AUTHORITY_ADMIN || role > ROLE_AUDITOR) {
        printf("  Invalid role.\n");
        pauseScreen();
        return;
    }
    int authorityId = adminPickAuthority("  Authority scope (0 = back): ");
    if (!authorityId) return;
    int wardId = 0, zoneId = 0;
    if (role == ROLE_WARD_OFFICER || role == ROLE_WARDEN || role == ROLE_AUDITOR) {
        wardId = adminPickWard(authorityId,
                               "  Ward scope (0 = all wards in authority): ", 1);
    }
    if (role == ROLE_WARDEN && wardId > 0) {
        listZones();
        int selected = readInt("  Zone scope (0 = all zones in ward): ");
        if (selected > 0) {
            Zone *zone = zoneById(selected);
            if (!zone || zone->authorityId != authorityId || zone->wardId != wardId) {
                printf("  Zone is outside the selected ward.\n");
                pauseScreen();
                return;
            }
            zoneId = selected;
        }
    }
    StaffAccount *staff = &db.staff[db.nStaff];
    memset(staff, 0, sizeof(*staff));
    staff->id = db.nStaff + 1;
    snprintf(staff->username, sizeof(staff->username), "%s", username);
    md5Hash(password, staff->pass);
    snprintf(staff->fullName, sizeof(staff->fullName), "%s", fullName);
    staff->role = role;
    staff->authorityId = authorityId;
    staff->wardId = wardId;
    staff->zoneId = zoneId;
    staff->active = 1;
    db.nStaff++;
    saveDB();
    printf("  Staff account created for %s.\n", staff->fullName);
    pauseScreen();
}

static void adminListStaff(void) {
    clearScreen();
    title("JURISDICTION STAFF ACCOUNTS");
    for (int i = 0; i < db.nStaff; i++) {
        StaffAccount *staff = &db.staff[i];
        printf("  #%d %-16s | %-24s | %s\n", staff->id, staff->username,
               staff->fullName, staffRoleName(staff->role));
        printf("       %s", authorityName(staff->authorityId));
        if (staff->wardId) printf(" | %s", wardName(staff->wardId));
        if (staff->zoneId) printf(" | %s", zoneName(staff->zoneId));
        printf(" | %s\n", staff->active ? "ACTIVE" : "DISABLED");
    }
    pauseScreen();
}

static void adminListZones(void) {
    clearScreen();
    title("ALL OPERATING ZONES & CHARGING HUBS");
    printf("  %-4s %-18s %-18s %-14s %-6s %-6s %s\n",
           "ID", "Zone", "Authority", "Ward", "Ricks", "Hubs", "GPS");
    line();
    for (int i = 0; i < db.nZones; i++) {
        int zid = db.zones[i].id;
        int rickCount = 0, stCount = 0;
        for (int r = 0; r < db.nRick; r++)
            if (db.rick[r].homeZone == zid) rickCount++;
        for (int s = 0; s < db.nStations; s++)
            if (db.stations[s].zone == zid) stCount++;
        printf("  %-4d %-18s %-18s %-14s %-6d %-6d %s\n", zid,
               db.zones[i].name, authorityName(db.zones[i].authorityId),
               wardName(db.zones[i].wardId), rickCount, stCount,
               db.zones[i].geofenceEnabled ? "ON" : "SETUP");
    }
    line();
    printf("  Total Zones: %d | Total Charging Stations: %d\n", db.nZones, db.nStations);
    if (db.nStations > 0) {
        printf("\n  Charging Stations Directory:\n");
        for (int s = 0; s < db.nStations; s++) {
            printf("   [%d] %s (%s Zone)\n",
                   db.stations[s].id, db.stations[s].name, zoneName(db.stations[s].zone));
        }
    }
    pauseScreen();
}

static void adminAddStation(void) {
    clearScreen();
    title("ADD CHARGING STATION  (0 = Previous step)");
    if (db.nStations >= MAX_STATIONS) { printf("  Station limit reached.\n"); pauseScreen(); return; }
    char n[40];
    readLine("  Station name (0 = back): ", n, sizeof n);
    if (!n[0] || isBack(n)) return;
    int zone = pickZone("  Zone id of station (0 = back): ");
    if (zone == 0) return;
    Station *s = &db.stations[db.nStations];
    s->id = db.nStations + 1;
    strcpy(s->name, n);
    s->zone = zone;
    db.nStations++;
    saveDB();
    printf("  Station added with id %d.\n", s->id);
    pauseScreen();
}

static int readUniqueESP32DeviceId(const char *prompt, char *destination,
                                   int currentRickshawId) {
    for (;;) {
        char deviceId[ESP32_DEVICE_ID_SIZE];
        readLine(prompt, deviceId, sizeof(deviceId));
        if (isBack(deviceId)) return 0;
        normalizeESP32DeviceId(deviceId);

        if (!validESP32DeviceId(deviceId)) {
            printf("  Invalid ESP32 ID. Required format: ESP32-A1B2C3D4E5F6\n");
            printf("  Copy the DEVICE value printed by the ARMS Arduino sketch.\n");
            continue;
        }

        Rickshaw *assigned = findRickByDeviceId(deviceId);
        if (!esp32DeviceAvailableForRickshaw(deviceId, currentRickshawId)) {
            printf("  [DENIED] That ESP32 is already assigned to %s.\n",
                   assigned ? assigned->code : "another rickshaw");
            continue;
        }

        snprintf(destination, ESP32_DEVICE_ID_SIZE, "%s", deviceId);
        return 1;
    }
}

static void adminRegisterRickshaw(void) {
    clearScreen();
    if (db.nRick >= MAX_RICK) { printf("  Rickshaw limit reached.\n"); pauseScreen(); return; }

    Rickshaw r;
    memset(&r, 0, sizeof r);
    r.id = db.nRick + 1;
    snprintf(r.code, sizeof r.code, "AR-%04d", r.id);
    int years = 1;
    int step = 1;

    while (step <= 9) {
        clearScreen();
        title("REGISTER NEW AUTO RICKSHAW  (0 = Previous step)");
        if (step > 1) printf("  Owner name        : %s\n", r.owner);
        if (step > 2) printf("  Owner NID         : %s\n", r.ownerNid);
        if (step > 3) printf("  Owner phone       : %s\n", r.phone);
        if (step > 4) printf("  Driver name       : %s\n", r.driver);
        if (step > 5) printf("  Driver NID        : %s\n", r.driverNid);
        if (step > 6) printf("  Set 4-digit PIN   : %s\n", r.pin);
        if (step > 7) printf("  Home zone         : %s\n", zoneName(r.homeZone));
        if (step > 8) printf("  Assigned ESP32    : %s\n", r.esp32DeviceId);

        if (step == 1) {
            readLine("  Owner name        : ", r.owner, sizeof r.owner);
            if (isBack(r.owner)) return;
            if (!r.owner[0]) continue;
            step++;
        } else if (step == 2) {
            readLine("  Owner NID         : ", r.ownerNid, sizeof r.ownerNid);
            if (isBack(r.ownerNid)) { step--; continue; }
            step++;
        } else if (step == 3) {
            readLine("  Owner phone       : ", r.phone, sizeof r.phone);
            if (isBack(r.phone)) { step--; continue; }
            step++;
        } else if (step == 4) {
            readLine("  Driver name       : ", r.driver, sizeof r.driver);
            if (isBack(r.driver)) { step--; continue; }
            if (!r.driver[0]) continue;
            step++;
        } else if (step == 5) {
            readLine("  Driver NID        : ", r.driverNid, sizeof r.driverNid);
            if (isBack(r.driverNid)) { step--; continue; }
            step++;
        } else if (step == 6) {
            readLine("  Set 4-digit PIN   : ", r.pin, sizeof r.pin);
            if (isBack(r.pin)) { step--; continue; }
            step++;
        } else if (step == 7) {
            int z = pickZone("  Home zone id      : ");
            if (z == 0) { step--; continue; }
            r.homeZone = z;
            step++;
        } else if (step == 8) {
            if (!readUniqueESP32DeviceId(
                    "  ESP32 Device ID    : ", r.esp32DeviceId, r.id)) {
                step--;
                continue;
            }
            step++;
        } else if (step == 9) {
            int y = readInt("  License years (1-5): ");
            if (y == 0) { step--; continue; }
            if (y < 1) y = 1;
            if (y > 5) y = 5;
            years = y;
            step++;
        }
    }

    for (;;) {
        clearScreen();
        title("REVIEW & CONFIRM RICKSHAW REGISTRATION");
        printf("  Assigned Rickshaw ID : %s\n", r.code);
        line();
        printf("  1. Owner Name        : %s\n", r.owner);
        printf("  2. Owner NID         : %s\n", r.ownerNid);
        printf("  3. Owner Phone       : %s\n", r.phone);
        printf("  4. Driver Name       : %s\n", r.driver);
        printf("  5. Driver NID        : %s\n", r.driverNid);
        printf("  6. 4-Digit PIN       : %s\n", r.pin);
        printf("  7. Home Zone         : %s\n", zoneName(r.homeZone));
        printf("  8. Assigned ESP32    : %s\n", r.esp32DeviceId);
        printf("  9. License Duration  : %d year(s) (Fee: %.2f BDT)\n", years, db.licenseFee * years);
        line();
        printf(" 10. Confirm & Save Registration\n");
        printf("  0. Cancel (Back to Admin Panel)\n");

        int edit = readInt("  Choice: ");
        if (edit == 0) return;
        if (edit == 10) break;
        if (edit == 1) readLine("  Owner name        : ", r.owner, sizeof r.owner);
        else if (edit == 2) readLine("  Owner NID         : ", r.ownerNid, sizeof r.ownerNid);
        else if (edit == 3) readLine("  Owner phone       : ", r.phone, sizeof r.phone);
        else if (edit == 4) readLine("  Driver name       : ", r.driver, sizeof r.driver);
        else if (edit == 5) readLine("  Driver NID        : ", r.driverNid, sizeof r.driverNid);
        else if (edit == 6) readLine("  Set 4-digit PIN   : ", r.pin, sizeof r.pin);
        else if (edit == 7) {
            int z = pickZone("  Home zone id      : ");
            if (z != 0) r.homeZone = z;
        } else if (edit == 8) {
            readUniqueESP32DeviceId(
                "  ESP32 Device ID    : ", r.esp32DeviceId, r.id);
        } else if (edit == 9) {
            int y = readInt("  License years (1-5): ");
            if (y >= 1 && y <= 5) years = y;
        }
    }

    /* Hash PIN with MD5 before saving to database */
    char hashedPin[33];
    md5Hash(r.pin, hashedPin);
    strcpy(r.pin, hashedPin);

    r.licenseExpiry = nowT() + (time_t)years * 365 * 86400;
    r.active = 1;
    double fee = db.licenseFee * years;
    db.licenseRevenue += fee;
    db.rick[db.nRick++] = r;
    saveDB();
    line();
    printf("  Registered! Rickshaw ID (motor/battery ID): %s\n", r.code);
    printf("  Assigned ESP32: %s\n", r.esp32DeviceId);
    printf("  License fee collected: %.2f BDT (%d yr)\n", fee, years);
    line();
    pauseScreen();
}

static void printRickRow(const Rickshaw *r) {
    char e[32];
    fmtTime(r->licenseExpiry, e);
    printf("  %-8s %-18s %-14s %-12s %-16s %s\n",
           r->code,
           r->esp32DeviceId[0] ? r->esp32DeviceId : "NOT ASSIGNED",
           r->owner, zoneName(r->homeZone), e,
           !r->active ? "SUSPENDED" : (licenseValid(r) ? "VALID" : "EXPIRED"));
}

static void adminListRickshaws(void) {
    clearScreen();
    title("ALL REGISTERED RICKSHAWS");
    printf("  %-8s %-18s %-14s %-12s %-16s %s\n",
           "ID", "ESP32 Device", "Owner", "Zone", "License till", "Status");
    line();
    for (int i = 0; i < db.nRick; i++) printRickRow(&db.rick[i]);
    printf("  Total: %d\n", db.nRick);
    pauseScreen();
}

static void adminBindESP32(void) {
    clearScreen();
    title("BIND / REPLACE RICKSHAW ESP32  (0 = Previous step)");

    char code[32];
    readLine("  Rickshaw ID (0 = back): ", code, sizeof(code));
    if (!code[0] || isBack(code)) return;

    Rickshaw *rickshaw = findRick(code);
    if (!rickshaw) {
        printf("  Rickshaw not found.\n");
        pauseScreen();
        return;
    }

    printf("  Rickshaw       : %s\n", rickshaw->code);
    printf("  Current ESP32  : %s\n",
           rickshaw->esp32DeviceId[0] ? rickshaw->esp32DeviceId : "NOT ASSIGNED");

    char replacement[ESP32_DEVICE_ID_SIZE];
    if (!readUniqueESP32DeviceId(
            "  New ESP32 ID    : ", replacement, rickshaw->id)) return;

    printf("\n  Bind %s to %s?\n", replacement, rickshaw->code);
    if (readInt("  Confirm (1 = Yes, 0 = Back): ") != 1) return;

    snprintf(rickshaw->esp32DeviceId, sizeof(rickshaw->esp32DeviceId),
             "%s", replacement);
    saveDB();
    printf("  ESP32 binding saved. GPS tracking now accepts only %s.\n",
           rickshaw->esp32DeviceId);
    pauseScreen();
}

static void adminToggleSuspend(void) {
    clearScreen();
    title("SUSPEND / RE-ACTIVATE RICKSHAW  (0 = Previous step)");
    char c[32];
    readLine("  Rickshaw ID (0 = back): ", c, sizeof c);
    if (!c[0] || isBack(c)) return;
    Rickshaw *r = findRick(c);
    if (!r) { printf("  Not found.\n"); pauseScreen(); return; }
    r->active = !r->active;
    saveDB();
    printf("  %s is now %s.\n", r->code, r->active ? "ACTIVE" : "SUSPENDED");
    pauseScreen();
}

static void adminGenerateBills(void) {
    clearScreen();
    title("GENERATE MONTHLY BILLS  (0 = Previous step)");
    int def = curMonth();
    char prompt[96];
    snprintf(prompt, sizeof prompt, "  Month to bill (YYYYMM, e.g. %d, 0 = back): ", def);
    int m = readInt(prompt);
    if (m == 0) return;
    if (m < 200001 || m > 299912 || m % 100 < 1 || m % 100 > 12) {
        printf("  Invalid month.\n");
        pauseScreen();
        return;
    }
    int created = 0;
    for (int i = 0; i < db.nRick; i++) {
        Rickshaw *r = &db.rick[i];
        double kwh = 0, cost = 0;
        int exists = 0;
        for (int j = 0; j < db.nBills; j++)
            if (db.bills[j].rick == r->id && db.bills[j].month == m) exists = 1;
        if (exists) continue;
        for (int j = 0; j < db.nSess; j++)
            if (db.sess[j].rick == r->id && db.sess[j].month == m) { kwh += db.sess[j].kwh; cost += db.sess[j].cost; }
        if (cost <= 0 || db.nBills >= MAX_BILLS) continue;
        Bill *b = &db.bills[db.nBills];
        memset(b, 0, sizeof *b);
        b->id = db.nBills + 1;
        b->rick = r->id; b->month = m; b->kwh = kwh; b->amount = cost;
        b->due = nowT() + (time_t)db.dueDays * 86400;
        db.nBills++;
        created++;
    }
    saveDB();
    printf("  %d bill(s) generated for %d. Payment due in %d days.\n", created, m, db.dueDays);
    pauseScreen();
}

static void adminListBills(void) {
    clearScreen();
    title("ALL BILLS");
    for (int i = 0; i < db.nBills; i++) printBill(&db.bills[i]);
    if (!db.nBills) printf("  (no bills yet)\n");
    pauseScreen();
}

static void adminListFines(void) {
    clearScreen();
    title("ALL FINES / VIOLATIONS");
    for (int i = 0; i < db.nFines; i++) printFine(&db.fines[i]);
    if (!db.nFines) printf("  (no fines yet)\n");
    pauseScreen();
}

static void adminReport(void) {
    clearScreen();
    double billOut = 0, fineOut = 0, kwh = 0;
    int unpaidBills = 0, unpaidFines = 0, expired = 0;
    for (int i = 0; i < db.nBills; i++) if (!db.bills[i].paid) { billOut += db.bills[i].amount; unpaidBills++; }
    for (int i = 0; i < db.nFines; i++) if (!db.fines[i].paid) { fineOut += db.fines[i].amount; unpaidFines++; }
    for (int i = 0; i < db.nSess; i++) kwh += db.sess[i].kwh;
    for (int i = 0; i < db.nRick; i++) if (!licenseValid(&db.rick[i])) expired++;
    title("GOVERNMENT REVENUE & SYSTEM REPORT");
    printf("  Registered rickshaws       : %d (not licensed now: %d)\n", db.nRick, expired);
    printf("  Total energy supplied      : %.1f kWh\n", kwh);
    line();
    printf("  License revenue            : %12.2f BDT\n", db.licenseRevenue);
    printf("  Charging bill revenue      : %12.2f BDT\n", db.billRevenue);
    printf("  Fine revenue               : %12.2f BDT\n", db.fineRevenue);
    printf("  TOTAL COLLECTED            : %12.2f BDT\n", db.licenseRevenue + db.billRevenue + db.fineRevenue);
    line();
    printf("  Outstanding bills          : %12.2f BDT (%d)\n", billOut, unpaidBills);
    printf("  Outstanding fines          : %12.2f BDT (%d)\n", fineOut, unpaidFines);
    line();
    printf("  Violations per zone (manual and GPS zone fines):\n");
    for (int z = 0; z < db.nZones; z++) {
        int c = 0;
        for (int i = 0; i < db.nFines; i++)
            if ((db.fines[i].type == FINE_ZONE || db.fines[i].type == FINE_GEOFENCE) &&
                db.fines[i].zone == db.zones[z].id) c++;
        printf("     %-12s : %d\n", db.zones[z].name, c);
    }
    pauseScreen();
}

void adminMenu(void) {
    clearScreen();
    title("ADMIN LOGIN  (0 = Previous step)");
    char pw[40], hashed[33];
    readPassword("  Admin password (0 = back): ", pw, sizeof pw);
    if (isBack(pw)) return;
    md5Hash(pw, hashed);
    if (strcmp(hashed, db.adminPass) != 0) {
        printf("  Wrong password.\n");
        pauseScreen();
        return;
    }
    for (;;) {
        clearScreen();
        int n = applyLateFines();
        title("ADMIN PANEL (Government / Authority)");
        if (n) printf("  >> %d late-payment fine(s) issued automatically.\n", n);
        printf("   1. Register new rickshaw\n");
        printf("   2. List all rickshaws\n");
        printf("   3. Suspend / re-activate rickshaw\n");
        printf("   4. Add local authority\n");
        printf("   5. Add ward\n");
        printf("   6. Add circular operating zone\n");
        printf("   7. Configure zone GPS circle\n");
        printf("   8. View authority / ward / zone hierarchy\n");
        printf("   9. Add jurisdiction staff account\n");
        printf("  10. View jurisdiction staff accounts\n");
        printf("  11. View all zones & stations\n");
        printf("  12. Add charging station\n");
        printf("  13. Generate monthly bills\n");
        printf("  14. View all bills\n");
        printf("  15. View all fines / violations\n");
        printf("  16. Revenue & system report\n");
        printf("  17. Bind / replace rickshaw ESP32\n");
        printf("   0. <- Logout (Previous step)\n");
        int c = readInt("  Choice: ");
        switch (c) {
            case 1: adminRegisterRickshaw(); break;
            case 2: adminListRickshaws(); break;
            case 3: adminToggleSuspend(); break;
            case 4: adminAddAuthority(); break;
            case 5: adminAddWard(); break;
            case 6: adminAddOperatingZone(); break;
            case 7: adminConfigureZoneGeofence(); break;
            case 8: adminListJurisdictions(); break;
            case 9: adminAddStaff(); break;
            case 10: adminListStaff(); break;
            case 11: adminListZones(); break;
            case 12: adminAddStation(); break;
            case 13: adminGenerateBills(); break;
            case 14: adminListBills(); break;
            case 15: adminListFines(); break;
            case 16: adminReport(); break;
            case 17: adminBindESP32(); break;
            case 0: return;
            default: printf("  Invalid choice.\n"); pauseScreen();
        }
    }
}
