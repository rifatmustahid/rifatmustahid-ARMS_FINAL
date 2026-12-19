#define _CRT_SECURE_NO_WARNINGS

#include "arms_core.h"

#include <errno.h>
#include <math.h>
#include <stdint.h>

#ifdef _WIN32
#include <conio.h>
#endif

#define PI_VALUE 3.14159265358979323846

DB db;
static int databaseSafeToSave = 1;

/* Legacy v1 database declarations. These layouts must remain unchanged. */
#define LEGACY_MAX_ZONES      30
#define LEGACY_MAX_UNIONS     30
#define LEGACY_MAX_WARDS      100
#define LEGACY_MAX_STATIONS   30
#define LEGACY_MAX_RICK       500
#define LEGACY_MAX_PERM       1000
#define LEGACY_MAX_SESS       5000
#define LEGACY_MAX_BILLS      2000
#define LEGACY_MAX_FINES      3000
#define LEGACY_MAX_UNION_TX   2000
#define LEGACY_MAX_COMPLAINTS 1000

typedef struct { int id; char name[40]; } LegacyZone;
typedef struct { int id; char name[40]; int zoneId; } LegacyUnion;
typedef struct { int id; char name[40]; int unionId; } LegacyWard;
typedef struct { int id; char name[40]; int zone; } LegacyStation;

typedef struct {
    int id;
    char code[16];
    char owner[40], ownerNid[20], phone[20];
    char driver[40], driverNid[20];
    char pin[40];
    int homeZone;
    time_t licenseExpiry;
    int active;
} LegacyRickshaw;

typedef struct {
    int id, rick, zone;
    int hours;
    int status;
    char reason[60];
    time_t requestedAt, approvedAt;
} LegacyPermission;

typedef struct {
    int id, rick, station, month;
    double kwh, cost;
    time_t t;
} LegacySession;

typedef struct {
    int id, rick, month, paid, lateFined;
    double kwh, amount;
    time_t due, paidAt;
} LegacyBill;

typedef struct {
    int id, rick, type, zone, paid;
    double amount;
    char note[80];
    time_t t, paidAt;
} LegacyFine;

typedef struct {
    int id, rick, type;
    double amount;
    char note[80];
    time_t t;
} LegacyUnionTx;

typedef struct {
    int id, rick, resolved;
    char passenger[32];
    char issue[80];
    time_t t;
} LegacyComplaint;

typedef struct {
    unsigned magic;
    char adminPass[40];
    char unionUser[32];
    char unionPass[40];
    double unionFundBalance;
    double ratePerKwh;
    double zoneFine;
    double licenseFee;
    double licenseFine;
    double lateFeePercent;
    int dueDays;
    double licenseRevenue, billRevenue, fineRevenue;
    long dayOffset;
    int nZones, nUnions, nWards, nStations, nRick, nPerm;
    int nSess, nBills, nFines, nUnionTx, nComplaints;
    LegacyZone zones[LEGACY_MAX_ZONES];
    LegacyUnion unions[LEGACY_MAX_UNIONS];
    LegacyWard wards[LEGACY_MAX_WARDS];
    LegacyStation stations[LEGACY_MAX_STATIONS];
    LegacyRickshaw rick[LEGACY_MAX_RICK];
    LegacyPermission perm[LEGACY_MAX_PERM];
    LegacySession sess[LEGACY_MAX_SESS];
    LegacyBill bills[LEGACY_MAX_BILLS];
    LegacyFine fines[LEGACY_MAX_FINES];
    LegacyUnionTx unionTx[LEGACY_MAX_UNION_TX];
    LegacyComplaint complaints[LEGACY_MAX_COMPLAINTS];
} LegacyDB;

_Static_assert(sizeof(LegacyDB) == 1273248,
               "Legacy database layout changed unexpectedly");

/* v2 database declarations. v2 introduced jurisdictions and geofencing but
 * did not bind a physical ESP32 to each rickshaw. Keep this exact layout so
 * installed v2 databases can be upgraded without losing any records. */
typedef struct {
    int id;
    char code[16];
    char owner[40], ownerNid[20], phone[20];
    char driver[40], driverNid[20];
    char pin[40];
    int homeZone;
    time_t licenseExpiry;
    int active;
} DatabaseV2Rickshaw;

typedef struct {
    unsigned magic;
    unsigned version;
    char adminPass[40];
    double ratePerKwh;
    double zoneFine;
    double geofenceFine;
    double licenseFee;
    double licenseFine;
    double lateFeePercent;
    int dueDays;
    int geofenceGraceMinutes;
    int geofenceRequiredFixes;
    int geofenceMaxGapSeconds;
    int geofenceMinSatellites;
    double licenseRevenue, billRevenue, fineRevenue;
    long dayOffset;
    int nAuthorities, nZones, nWards, nStaff, nStations;
    int nRick, nPerm, nSess, nBills, nFines;
    int nUnionTx, nComplaints, nViolations;
    LocalAuthority authorities[MAX_AUTHORITIES];
    Zone zones[MAX_ZONES];
    Ward wards[MAX_WARDS];
    StaffAccount staff[MAX_STAFF];
    Station stations[MAX_STATIONS];
    DatabaseV2Rickshaw rick[MAX_RICK];
    Permission perm[MAX_PERM];
    Session sess[MAX_SESS];
    Bill bills[MAX_BILLS];
    Fine fines[MAX_FINES];
    UnionTx unionTx[MAX_UNION_TX];
    Complaint complaints[MAX_COMPLAINTS];
    GeofenceState geofence[MAX_RICK];
    GeofenceViolation violations[MAX_VIOLATIONS];
} DatabaseV2;

_Static_assert(sizeof(DatabaseV2) == 2540200,
               "ARMS v2 database layout changed unexpectedly");

static uint32_t md5Rotate(uint32_t x, unsigned n) {
    return (x << n) | (x >> (32 - n));
}

void md5Hash(const char *input, char outHex[33]) {
    static const uint32_t k[64] = {
        0xd76aa478, 0xe8c7b756, 0x242070db, 0xc1bdceee,
        0xf57c0faf, 0x4787c62a, 0xa8304613, 0xfd469501,
        0x698098d8, 0x8b44f7af, 0xffff5bb1, 0x895cd7be,
        0x6b901122, 0xfd987193, 0xa679438e, 0x49b40821,
        0xf61e2562, 0xc040b340, 0x265e5a51, 0xe9b6c7aa,
        0xd62f105d, 0x02441453, 0xd8a1e681, 0xe7d3fbc8,
        0x21e1cde6, 0xc33707d6, 0xf4d50d87, 0x455a14ed,
        0xa9e3e905, 0xfcefa3f8, 0x676f02d9, 0x8d2a4c8a,
        0xfffa3942, 0x8771f681, 0x6d9d6122, 0xfde5380c,
        0xa4beea44, 0x4bdecfa9, 0xf6bb4b60, 0xbebfbc70,
        0x289b7ec6, 0xeaa127fa, 0xd4ef3085, 0x04881d05,
        0xd9d4d039, 0xe6db99e5, 0x1fa27cf8, 0xc4ac5665,
        0xf4292244, 0x432aff97, 0xab9423a7, 0xfc93a039,
        0x655b59c3, 0x8f0ccc92, 0xffeff47d, 0x85845dd1,
        0x6fa87e4f, 0xfe2ce6e0, 0xa3014314, 0x4e0811a1,
        0xf7537e82, 0xbd3af235, 0x2ad7d2bb, 0xeb86d391
    };
    static const unsigned shifts[64] = {
        7,12,17,22, 7,12,17,22, 7,12,17,22, 7,12,17,22,
        5,9,14,20, 5,9,14,20, 5,9,14,20, 5,9,14,20,
        4,11,16,23, 4,11,16,23, 4,11,16,23, 4,11,16,23,
        6,10,15,21, 6,10,15,21, 6,10,15,21, 6,10,15,21
    };
    size_t length = strlen(input);
    size_t padded = ((length + 8) / 64 + 1) * 64;
    unsigned char *data = calloc(padded, 1);
    uint32_t hash[4] = {
        0x67452301, 0xefcdab89, 0x98badcfe, 0x10325476
    };

    if (!data) {
        outHex[0] = '\0';
        return;
    }

    memcpy(data, input, length);
    data[length] = 0x80;
    uint64_t bitLength = (uint64_t)length * 8;
    for (int i = 0; i < 8; i++)
        data[padded - 8 + i] = (unsigned char)(bitLength >> (8 * i));

    for (size_t offset = 0; offset < padded; offset += 64) {
        uint32_t words[16];
        for (int i = 0; i < 16; i++) {
            size_t p = offset + (size_t)i * 4;
            words[i] = (uint32_t)data[p] |
                       ((uint32_t)data[p + 1] << 8) |
                       ((uint32_t)data[p + 2] << 16) |
                       ((uint32_t)data[p + 3] << 24);
        }

        uint32_t a = hash[0], b = hash[1], c = hash[2], d = hash[3];
        for (int i = 0; i < 64; i++) {
            uint32_t f;
            int wordIndex;
            if (i < 16) {
                f = (b & c) | (~b & d);
                wordIndex = i;
            } else if (i < 32) {
                f = (d & b) | (~d & c);
                wordIndex = (5 * i + 1) % 16;
            } else if (i < 48) {
                f = b ^ c ^ d;
                wordIndex = (3 * i + 5) % 16;
            } else {
                f = c ^ (b | ~d);
                wordIndex = (7 * i) % 16;
            }

            uint32_t previousD = d;
            d = c;
            c = b;
            b += md5Rotate(a + f + k[i] + words[wordIndex], shifts[i]);
            a = previousD;
        }
        hash[0] += a;
        hash[1] += b;
        hash[2] += c;
        hash[3] += d;
    }

    free(data);
    for (int i = 0; i < 4; i++) {
        for (int j = 0; j < 4; j++) {
            unsigned char value = (unsigned char)(hash[i] >> (8 * j));
            sprintf(outHex + (i * 4 + j) * 2, "%02x", value);
        }
    }
    outHex[32] = '\0';
}

time_t nowT(void) {
    return time(NULL) + (time_t)db.dayOffset * 86400;
}

void fmtTime(time_t value, char *buffer) {
    struct tm *timeValue = localtime(&value);
    if (!timeValue) {
        strcpy(buffer, "Unknown");
        return;
    }
    strftime(buffer, 32, "%Y-%m-%d %H:%M", timeValue);
}

int curMonth(void) {
    time_t current = nowT();
    struct tm *timeValue = localtime(&current);
    if (!timeValue) return 0;
    return (timeValue->tm_year + 1900) * 100 + timeValue->tm_mon + 1;
}

void readLine(const char *prompt, char *buffer, int size) {
    if (size <= 0) return;
    printf("%s", prompt);
    fflush(stdout);
    if (!fgets(buffer, size, stdin)) {
        buffer[0] = '\0';
        return;
    }
    char *newline = strpbrk(buffer, "\r\n");
    if (newline) {
        *newline = '\0';
    } else {
        int character;
        while ((character = getchar()) != '\n' && character != EOF) {
        }
    }
}

void readPassword(const char *prompt, char *buffer, int size) {
#ifdef _WIN32
    int count = 0;
    if (size <= 0) return;
    printf("%s", prompt);
    fflush(stdout);
    for (;;) {
        int character = _getch();
        if (character == '\r' || character == '\n') break;
        if (character == 8) {
            if (count > 0) {
                count--;
                printf("\b \b");
            }
        } else if (character >= 32 && character <= 126 && count < size - 1) {
            buffer[count++] = (char)character;
            putchar('*');
        }
    }
    buffer[count] = '\0';
    putchar('\n');
#else
    readLine(prompt, buffer, size);
#endif
}

int readInt(const char *prompt) {
    char input[64], extra;
    int value;
    for (;;) {
        readLine(prompt, input, sizeof(input));
        if (sscanf(input, " %d %c", &value, &extra) == 1) return value;
        printf("  Please enter a valid number.\n");
    }
}

double readDouble(const char *prompt) {
    char input[64], extra;
    double value;
    for (;;) {
        readLine(prompt, input, sizeof(input));
        if (sscanf(input, " %lf %c", &value, &extra) == 1 && isfinite(value))
            return value;
        printf("  Please enter a valid number.\n");
    }
}

int isBack(const char *value) {
    return value && strcmp(value, "0") == 0;
}

void upper(char *value) {
    if (!value) return;
    while (*value) {
        *value = (char)toupper((unsigned char)*value);
        value++;
    }
}

void line(void) {
    printf("  ------------------------------------------------------------\n");
}

void clearScreen(void) {
#ifdef _WIN32
    system("cls");
#else
    system("clear");
#endif
}

void pauseScreen(void) {
    char dummy[8];
    readLine("\n  Press Enter to continue...", dummy, sizeof(dummy));
}

void title(const char *text) {
    printf("\n");
    line();
    printf("  %s\n", text);
    line();
    printf("\n");
}

static void createStaff(const char *username, const char *password,
                        const char *fullName, int role, int authorityId) {
    if (db.nStaff >= MAX_STAFF) return;
    StaffAccount *staff = &db.staff[db.nStaff];
    memset(staff, 0, sizeof(*staff));
    staff->id = db.nStaff + 1;
    snprintf(staff->username, sizeof(staff->username), "%s", username);
    md5Hash(password, staff->pass);
    snprintf(staff->fullName, sizeof(staff->fullName), "%s", fullName);
    staff->role = role;
    staff->authorityId = authorityId;
    staff->active = 1;
    db.nStaff++;
}

static void initializeBase(int includeSampleZones) {
    memset(&db, 0, sizeof(db));
    db.magic = MAGIC;
    db.version = DB_VERSION;
    md5Hash("admin123", db.adminPass);
    db.ratePerKwh = 12.0;
    db.zoneFine = 500.0;
    db.geofenceFine = 1000.0;
    db.licenseFee = 1000.0;
    db.licenseFine = 500.0;
    db.lateFeePercent = 5.0;
    db.dueDays = 15;
    db.geofenceGraceMinutes = 30;
    db.geofenceRequiredFixes = 3;
    db.geofenceMaxGapSeconds = 120;
    db.geofenceMinSatellites = 4;

    LocalAuthority *authority = &db.authorities[db.nAuthorities++];
    authority->id = 1;
    snprintf(authority->name, sizeof(authority->name),
             "Dhaka City Operating Authority");
    authority->type = AUTH_CITY_CORPORATION;
    authority->active = 1;

    Ward *ward = &db.wards[db.nWards++];
    ward->id = 1;
    snprintf(ward->name, sizeof(ward->name), "Unassigned Ward");
    ward->authorityId = authority->id;
    ward->active = 1;

    createStaff("union", "union123", "Local Authority Administrator",
                ROLE_AUTHORITY_ADMIN, authority->id);
    createStaff("warden", "warden123", "Traffic Warden",
                ROLE_WARDEN, authority->id);

    if (includeSampleZones) {
        const char *names[] = {
            "Dhaka North", "Dhaka South", "Savar", "Gazipur"
        };
        db.nZones = 4;
        for (int i = 0; i < db.nZones; i++) {
            db.zones[i].id = i + 1;
            snprintf(db.zones[i].name, sizeof(db.zones[i].name), "%s", names[i]);
            db.zones[i].authorityId = authority->id;
            db.zones[i].wardId = ward->id;
            db.zones[i].boundaryBufferMeters = 50.0;
            db.zones[i].active = 1;
        }
    }
}

static void initializeDB(void) {
    initializeBase(1);
}

static int legacyCountsValid(const LegacyDB *legacy) {
    return legacy->magic == MAGIC &&
           legacy->nZones >= 0 && legacy->nZones <= LEGACY_MAX_ZONES &&
           legacy->nUnions >= 0 && legacy->nUnions <= LEGACY_MAX_UNIONS &&
           legacy->nWards >= 0 && legacy->nWards <= LEGACY_MAX_WARDS &&
           legacy->nStations >= 0 && legacy->nStations <= LEGACY_MAX_STATIONS &&
           legacy->nRick >= 0 && legacy->nRick <= LEGACY_MAX_RICK &&
           legacy->nPerm >= 0 && legacy->nPerm <= LEGACY_MAX_PERM &&
           legacy->nSess >= 0 && legacy->nSess <= LEGACY_MAX_SESS &&
           legacy->nBills >= 0 && legacy->nBills <= LEGACY_MAX_BILLS &&
           legacy->nFines >= 0 && legacy->nFines <= LEGACY_MAX_FINES &&
           legacy->nUnionTx >= 0 && legacy->nUnionTx <= LEGACY_MAX_UNION_TX &&
           legacy->nComplaints >= 0 && legacy->nComplaints <= LEGACY_MAX_COMPLAINTS;
}

static int mapLegacyUnionAuthority(const int *mapping, int legacyUnionId) {
    if (legacyUnionId <= 0 || legacyUnionId > LEGACY_MAX_UNIONS) return 1;
    return mapping[legacyUnionId] > 0 ? mapping[legacyUnionId] : 1;
}

static void migrateLegacyDB(const LegacyDB *legacy) {
    initializeBase(0);
    snprintf(db.adminPass, sizeof(db.adminPass), "%s", legacy->adminPass);
    db.ratePerKwh = legacy->ratePerKwh;
    db.zoneFine = legacy->zoneFine;
    db.licenseFee = legacy->licenseFee;
    db.licenseFine = legacy->licenseFine;
    db.lateFeePercent = legacy->lateFeePercent;
    db.dueDays = legacy->dueDays;
    db.licenseRevenue = legacy->licenseRevenue;
    db.billRevenue = legacy->billRevenue;
    db.fineRevenue = legacy->fineRevenue;
    db.dayOffset = legacy->dayOffset;

    int unionAuthority[LEGACY_MAX_UNIONS + 1] = {0};
    db.authorities[0].fundBalance = legacy->unionFundBalance;
    for (int i = 0; i < legacy->nUnions && db.nAuthorities < MAX_AUTHORITIES; i++) {
        LocalAuthority *authority = &db.authorities[db.nAuthorities];
        memset(authority, 0, sizeof(*authority));
        authority->id = db.nAuthorities + 1;
        snprintf(authority->name, sizeof(authority->name), "%s",
                 legacy->unions[i].name);
        authority->type = AUTH_UNION_PARISHAD;
        authority->active = 1;
        if (legacy->unions[i].id > 0 && legacy->unions[i].id <= LEGACY_MAX_UNIONS)
            unionAuthority[legacy->unions[i].id] = authority->id;
        db.nAuthorities++;
    }

    db.nZones = legacy->nZones;
    for (int i = 0; i < db.nZones; i++) {
        Zone *zone = &db.zones[i];
        zone->id = legacy->zones[i].id;
        snprintf(zone->name, sizeof(zone->name), "%s", legacy->zones[i].name);
        zone->authorityId = 1;
        zone->wardId = 1;
        zone->boundaryBufferMeters = 50.0;
        zone->active = 1;
    }

    for (int i = 0; i < legacy->nWards && db.nWards < MAX_WARDS; i++) {
        Ward *ward = &db.wards[db.nWards];
        memset(ward, 0, sizeof(*ward));
        ward->id = db.nWards + 1;
        snprintf(ward->name, sizeof(ward->name), "%s", legacy->wards[i].name);
        ward->authorityId = mapLegacyUnionAuthority(
            unionAuthority, legacy->wards[i].unionId);
        ward->active = 1;
        db.nWards++;
    }

    db.nStations = legacy->nStations;
    for (int i = 0; i < db.nStations; i++) {
        db.stations[i].id = legacy->stations[i].id;
        snprintf(db.stations[i].name, sizeof(db.stations[i].name), "%s",
                 legacy->stations[i].name);
        db.stations[i].zone = legacy->stations[i].zone;
    }

    db.nRick = legacy->nRick;
    for (int i = 0; i < db.nRick; i++) {
        Rickshaw *target = &db.rick[i];
        const LegacyRickshaw *source = &legacy->rick[i];
        target->id = source->id;
        snprintf(target->code, sizeof(target->code), "%s", source->code);
        snprintf(target->owner, sizeof(target->owner), "%s", source->owner);
        snprintf(target->ownerNid, sizeof(target->ownerNid), "%s", source->ownerNid);
        snprintf(target->phone, sizeof(target->phone), "%s", source->phone);
        snprintf(target->driver, sizeof(target->driver), "%s", source->driver);
        snprintf(target->driverNid, sizeof(target->driverNid), "%s", source->driverNid);
        snprintf(target->pin, sizeof(target->pin), "%s", source->pin);
        target->homeZone = source->homeZone;
        target->licenseExpiry = source->licenseExpiry;
        target->active = source->active;
        db.geofence[i].rick = target->id;
    }

    db.nPerm = legacy->nPerm;
    for (int i = 0; i < db.nPerm; i++) {
        Permission *target = &db.perm[i];
        const LegacyPermission *source = &legacy->perm[i];
        target->id = source->id;
        target->rick = source->rick;
        target->zone = source->zone;
        target->permitType = PERMIT_TEMPORARY;
        target->hours = source->hours;
        target->status = source->status;
        snprintf(target->reason, sizeof(target->reason), "%s", source->reason);
        target->requestedAt = source->requestedAt;
        target->approvedAt = source->approvedAt;
        if (source->status == PERMIT_APPROVED && source->approvedAt > 0) {
            target->validFrom = source->approvedAt;
            target->validUntil = source->approvedAt + (time_t)source->hours * 3600;
        }
    }

    db.nSess = legacy->nSess;
    for (int i = 0; i < db.nSess; i++) {
        Session *target = &db.sess[i];
        const LegacySession *source = &legacy->sess[i];
        target->id = source->id;
        target->rick = source->rick;
        target->station = source->station;
        target->month = source->month;
        target->kwh = source->kwh;
        target->cost = source->cost;
        target->t = source->t;
    }

    db.nBills = legacy->nBills;
    for (int i = 0; i < db.nBills; i++) {
        Bill *target = &db.bills[i];
        const LegacyBill *source = &legacy->bills[i];
        target->id = source->id;
        target->rick = source->rick;
        target->month = source->month;
        target->paid = source->paid;
        target->lateFined = source->lateFined;
        target->kwh = source->kwh;
        target->amount = source->amount;
        target->due = source->due;
        target->paidAt = source->paidAt;
    }

    db.nFines = legacy->nFines;
    for (int i = 0; i < db.nFines; i++) {
        Fine *target = &db.fines[i];
        const LegacyFine *source = &legacy->fines[i];
        target->id = source->id;
        target->rick = source->rick;
        target->type = source->type;
        target->zone = source->zone;
        target->paid = source->paid;
        target->source = FINE_SOURCE_MANUAL;
        target->amount = source->amount;
        snprintf(target->note, sizeof(target->note), "%s", source->note);
        target->t = source->t;
        target->paidAt = source->paidAt;
    }

    db.nUnionTx = legacy->nUnionTx;
    for (int i = 0; i < db.nUnionTx; i++) {
        UnionTx *target = &db.unionTx[i];
        const LegacyUnionTx *source = &legacy->unionTx[i];
        target->id = source->id;
        target->rick = source->rick;
        target->type = source->type;
        target->authorityId = 1;
        target->amount = source->amount;
        snprintf(target->note, sizeof(target->note), "%s", source->note);
        target->t = source->t;
    }

    db.nComplaints = legacy->nComplaints;
    for (int i = 0; i < db.nComplaints; i++) {
        Complaint *target = &db.complaints[i];
        const LegacyComplaint *source = &legacy->complaints[i];
        target->id = source->id;
        target->rick = source->rick;
        target->authorityId = 1;
        target->resolved = source->resolved;
        snprintf(target->passenger, sizeof(target->passenger), "%s", source->passenger);
        snprintf(target->issue, sizeof(target->issue), "%s", source->issue);
        target->t = source->t;
    }

    if (db.nStaff > 0 && legacy->unionUser[0]) {
        snprintf(db.staff[0].username, sizeof(db.staff[0].username), "%s",
                 legacy->unionUser);
        snprintf(db.staff[0].pass, sizeof(db.staff[0].pass), "%s",
                 legacy->unionPass);
    }
}

static int databaseV2CountsValid(const DatabaseV2 *loaded) {
    return loaded->magic == MAGIC && loaded->version == 2u &&
           loaded->nAuthorities >= 0 && loaded->nAuthorities <= MAX_AUTHORITIES &&
           loaded->nZones >= 0 && loaded->nZones <= MAX_ZONES &&
           loaded->nWards >= 0 && loaded->nWards <= MAX_WARDS &&
           loaded->nStaff >= 0 && loaded->nStaff <= MAX_STAFF &&
           loaded->nStations >= 0 && loaded->nStations <= MAX_STATIONS &&
           loaded->nRick >= 0 && loaded->nRick <= MAX_RICK &&
           loaded->nPerm >= 0 && loaded->nPerm <= MAX_PERM &&
           loaded->nSess >= 0 && loaded->nSess <= MAX_SESS &&
           loaded->nBills >= 0 && loaded->nBills <= MAX_BILLS &&
           loaded->nFines >= 0 && loaded->nFines <= MAX_FINES &&
           loaded->nUnionTx >= 0 && loaded->nUnionTx <= MAX_UNION_TX &&
           loaded->nComplaints >= 0 && loaded->nComplaints <= MAX_COMPLAINTS &&
           loaded->nViolations >= 0 && loaded->nViolations <= MAX_VIOLATIONS;
}

static void migrateDatabaseV2(const DatabaseV2 *source) {
    memset(&db, 0, sizeof(db));
    db.magic = MAGIC;
    db.version = DB_VERSION;
    snprintf(db.adminPass, sizeof(db.adminPass), "%s", source->adminPass);
    db.ratePerKwh = source->ratePerKwh;
    db.zoneFine = source->zoneFine;
    db.geofenceFine = source->geofenceFine;
    db.licenseFee = source->licenseFee;
    db.licenseFine = source->licenseFine;
    db.lateFeePercent = source->lateFeePercent;
    db.dueDays = source->dueDays;
    db.geofenceGraceMinutes = source->geofenceGraceMinutes;
    db.geofenceRequiredFixes = source->geofenceRequiredFixes;
    db.geofenceMaxGapSeconds = source->geofenceMaxGapSeconds;
    db.geofenceMinSatellites = source->geofenceMinSatellites;
    db.licenseRevenue = source->licenseRevenue;
    db.billRevenue = source->billRevenue;
    db.fineRevenue = source->fineRevenue;
    db.dayOffset = source->dayOffset;

    db.nAuthorities = source->nAuthorities;
    db.nZones = source->nZones;
    db.nWards = source->nWards;
    db.nStaff = source->nStaff;
    db.nStations = source->nStations;
    db.nRick = source->nRick;
    db.nPerm = source->nPerm;
    db.nSess = source->nSess;
    db.nBills = source->nBills;
    db.nFines = source->nFines;
    db.nUnionTx = source->nUnionTx;
    db.nComplaints = source->nComplaints;
    db.nViolations = source->nViolations;

    memcpy(db.authorities, source->authorities, sizeof(source->authorities));
    memcpy(db.zones, source->zones, sizeof(source->zones));
    memcpy(db.wards, source->wards, sizeof(source->wards));
    memcpy(db.staff, source->staff, sizeof(source->staff));
    memcpy(db.stations, source->stations, sizeof(source->stations));

    for (int i = 0; i < source->nRick; i++) {
        const DatabaseV2Rickshaw *oldRickshaw = &source->rick[i];
        Rickshaw *newRickshaw = &db.rick[i];
        newRickshaw->id = oldRickshaw->id;
        snprintf(newRickshaw->code, sizeof(newRickshaw->code), "%s", oldRickshaw->code);
        snprintf(newRickshaw->owner, sizeof(newRickshaw->owner), "%s", oldRickshaw->owner);
        snprintf(newRickshaw->ownerNid, sizeof(newRickshaw->ownerNid), "%s", oldRickshaw->ownerNid);
        snprintf(newRickshaw->phone, sizeof(newRickshaw->phone), "%s", oldRickshaw->phone);
        snprintf(newRickshaw->driver, sizeof(newRickshaw->driver), "%s", oldRickshaw->driver);
        snprintf(newRickshaw->driverNid, sizeof(newRickshaw->driverNid), "%s", oldRickshaw->driverNid);
        snprintf(newRickshaw->pin, sizeof(newRickshaw->pin), "%s", oldRickshaw->pin);
        newRickshaw->homeZone = oldRickshaw->homeZone;
        newRickshaw->licenseExpiry = oldRickshaw->licenseExpiry;
        newRickshaw->active = oldRickshaw->active;
        newRickshaw->esp32DeviceId[0] = '\0';
    }

    memcpy(db.perm, source->perm, sizeof(source->perm));
    memcpy(db.sess, source->sess, sizeof(source->sess));
    memcpy(db.bills, source->bills, sizeof(source->bills));
    memcpy(db.fines, source->fines, sizeof(source->fines));
    memcpy(db.unionTx, source->unionTx, sizeof(source->unionTx));
    memcpy(db.complaints, source->complaints, sizeof(source->complaints));
    memcpy(db.geofence, source->geofence, sizeof(source->geofence));
    memcpy(db.violations, source->violations, sizeof(source->violations));
}

static int databaseCountsValid(const DB *loaded) {
    return loaded->magic == MAGIC && loaded->version == DB_VERSION &&
           loaded->nAuthorities >= 0 && loaded->nAuthorities <= MAX_AUTHORITIES &&
           loaded->nZones >= 0 && loaded->nZones <= MAX_ZONES &&
           loaded->nWards >= 0 && loaded->nWards <= MAX_WARDS &&
           loaded->nStaff >= 0 && loaded->nStaff <= MAX_STAFF &&
           loaded->nStations >= 0 && loaded->nStations <= MAX_STATIONS &&
           loaded->nRick >= 0 && loaded->nRick <= MAX_RICK &&
           loaded->nPerm >= 0 && loaded->nPerm <= MAX_PERM &&
           loaded->nSess >= 0 && loaded->nSess <= MAX_SESS &&
           loaded->nBills >= 0 && loaded->nBills <= MAX_BILLS &&
           loaded->nFines >= 0 && loaded->nFines <= MAX_FINES &&
           loaded->nUnionTx >= 0 && loaded->nUnionTx <= MAX_UNION_TX &&
           loaded->nComplaints >= 0 && loaded->nComplaints <= MAX_COMPLAINTS &&
           loaded->nViolations >= 0 && loaded->nViolations <= MAX_VIOLATIONS;
}

void saveDB(void) {
    if (!databaseSafeToSave) {
        printf("  [ERROR] Database save blocked because its format is unknown.\n");
        return;
    }

    FILE *file = fopen(DATA_FILE ".tmp", "wb");
    if (!file) {
        printf("  [ERROR] Unable to open temporary database.\n");
        return;
    }

    db.magic = MAGIC;
    db.version = DB_VERSION;
    int writeSucceeded = fwrite(&db, sizeof(DB), 1, file) == 1;
    int closeSucceeded = fclose(file) == 0;
    if (!writeSucceeded || !closeSucceeded) {
        printf("  [ERROR] Database write failed.\n");
        remove(DATA_FILE ".tmp");
        return;
    }

    remove(DATA_FILE ".bak");
    rename(DATA_FILE, DATA_FILE ".bak");
    if (rename(DATA_FILE ".tmp", DATA_FILE) != 0) {
        printf("  [ERROR] Could not finalize database.\n");
        rename(DATA_FILE ".bak", DATA_FILE);
    }
}

static int copyFileIfMissing(const char *sourcePath, const char *backupPath) {
    FILE *existing = fopen(backupPath, "rb");
    if (existing) {
        fclose(existing);
        return 1;
    }
    FILE *source = fopen(sourcePath, "rb");
    FILE *backup = fopen(backupPath, "wb");
    if (!source || !backup) {
        if (source) fclose(source);
        if (backup) fclose(backup);
        remove(backupPath);
        return 0;
    }
    unsigned char buffer[8192];
    size_t count;
    int success = 1;
    while ((count = fread(buffer, 1, sizeof(buffer), source)) > 0) {
        if (fwrite(buffer, 1, count, backup) != count) {
            success = 0;
            break;
        }
    }
    if (ferror(source)) success = 0;
    if (fclose(source) != 0) success = 0;
    if (fclose(backup) != 0) success = 0;
    if (!success) remove(backupPath);
    return success;
}

void loadDB(void) {
    FILE *file = fopen(DATA_FILE, "rb");
    if (!file) {
        initializeDB();
        saveDB();
        printf("  New ARMS v3 database initialized.\n");
        printf("  Initial admin password: admin123\n");
        printf("  Authority login: union / union123\n");
        printf("  Warden login: warden / warden123\n");
        return;
    }

    if (fseek(file, 0, SEEK_END) != 0) {
        fclose(file);
        databaseSafeToSave = 0;
        return;
    }
    long fileSize = ftell(file);
    rewind(file);

    if (fileSize == (long)sizeof(LegacyDB)) {
        LegacyDB *legacy = malloc(sizeof(*legacy));
        int loaded = legacy && fread(legacy, sizeof(*legacy), 1, file) == 1;
        fclose(file);
        if (!loaded || !legacyCountsValid(legacy)) {
            free(legacy);
            databaseSafeToSave = 0;
            printf("  [ERROR] Legacy database is invalid or corrupt.\n");
            exit(EXIT_FAILURE);
        }
        if (!copyFileIfMissing(DATA_FILE, DATA_FILE ".v1.bak")) {
            free(legacy);
            databaseSafeToSave = 0;
            printf("  [ERROR] Could not create the permanent v1 database backup.\n");
            exit(EXIT_FAILURE);
        }
        migrateLegacyDB(legacy);
        free(legacy);
        saveDB();
        printf("  ARMS database migrated safely from v1 to v3.\n");
        printf("  Existing zone GPS circles require Admin configuration.\n");
        printf("  Existing rickshaws require ESP32 assignment in Admin.\n");
        return;
    }

    if (fileSize == (long)sizeof(DatabaseV2)) {
        DatabaseV2 *oldDatabase = malloc(sizeof(*oldDatabase));
        int loaded = oldDatabase &&
                     fread(oldDatabase, sizeof(*oldDatabase), 1, file) == 1;
        fclose(file);
        if (!loaded || !databaseV2CountsValid(oldDatabase)) {
            free(oldDatabase);
            databaseSafeToSave = 0;
            printf("  [ERROR] ARMS v2 database is invalid or corrupt.\n");
            exit(EXIT_FAILURE);
        }
        if (!copyFileIfMissing(DATA_FILE, DATA_FILE ".v2.bak")) {
            free(oldDatabase);
            databaseSafeToSave = 0;
            printf("  [ERROR] Could not create the permanent v2 database backup.\n");
            exit(EXIT_FAILURE);
        }
        migrateDatabaseV2(oldDatabase);
        free(oldDatabase);
        saveDB();
        printf("  ARMS database migrated safely from v2 to v3.\n");
        printf("  Existing rickshaws require ESP32 assignment in Admin.\n");
        return;
    }

    if (fileSize != (long)sizeof(DB)) {
        fclose(file);
        databaseSafeToSave = 0;
        printf("\n  [ERROR] Database format mismatch.\n");
        printf("  Expected %zu, %zu or %zu bytes; found %ld.\n",
               sizeof(DB), sizeof(DatabaseV2), sizeof(LegacyDB), fileSize);
        printf("  The original database remains untouched.\n");
        exit(EXIT_FAILURE);
    }

    DB *loaded = malloc(sizeof(*loaded));
    int success = loaded && fread(loaded, sizeof(*loaded), 1, file) == 1;
    fclose(file);
    if (!success || !databaseCountsValid(loaded)) {
        free(loaded);
        databaseSafeToSave = 0;
        printf("  [ERROR] ARMS database is invalid or corrupt.\n");
        exit(EXIT_FAILURE);
    }
    db = *loaded;
    free(loaded);
    printf("  ARMS v3 database loaded successfully.\n");
}

LocalAuthority *authorityById(int id) {
    for (int i = 0; i < db.nAuthorities; i++)
        if (db.authorities[i].id == id) return &db.authorities[i];
    return NULL;
}

Ward *wardById(int id) {
    for (int i = 0; i < db.nWards; i++)
        if (db.wards[i].id == id) return &db.wards[i];
    return NULL;
}

Zone *zoneById(int id) {
    for (int i = 0; i < db.nZones; i++)
        if (db.zones[i].id == id) return &db.zones[i];
    return NULL;
}

const char *authorityName(int id) {
    LocalAuthority *authority = authorityById(id);
    return authority ? authority->name : "Unknown Authority";
}

const char *authorityTypeName(int type) {
    switch (type) {
        case AUTH_CITY_CORPORATION: return "City Corporation";
        case AUTH_POURASHAVA: return "Pourashava";
        case AUTH_UNION_PARISHAD: return "Union Parishad";
        default: return "Unknown Authority";
    }
}

const char *wardName(int id) {
    Ward *ward = wardById(id);
    return ward ? ward->name : "Unknown Ward";
}

const char *zoneName(int id) {
    Zone *zone = zoneById(id);
    return zone ? zone->name : "Unknown Zone";
}

int zoneExists(int id) {
    Zone *zone = zoneById(id);
    return zone && zone->active;
}

const char *stationName(int id) {
    for (int i = 0; i < db.nStations; i++)
        if (db.stations[i].id == id) return db.stations[i].name;
    return "Unknown Station";
}

void listZones(void) {
    printf("  Available Operating Zones:\n");
    for (int i = 0; i < db.nZones; i++) {
        Zone *zone = &db.zones[i];
        if (!zone->active) continue;
        printf("  %d. %s | %s | %s | GPS: %s\n",
               zone->id, zone->name, authorityName(zone->authorityId),
               wardName(zone->wardId), zone->geofenceEnabled ? "ON" : "SETUP REQUIRED");
    }
}

int staffCanAccessZone(const StaffAccount *staff, int zoneId) {
    Zone *zone = zoneById(zoneId);
    if (!staff || !staff->active || !zone || !zone->active) return 0;
    if (staff->zoneId > 0 && staff->zoneId != zoneId) return 0;
    if (staff->wardId > 0 && staff->wardId != zone->wardId) return 0;
    if (staff->authorityId > 0 && staff->authorityId != zone->authorityId) return 0;
    return 1;
}

void listZonesForStaff(const StaffAccount *staff) {
    printf("  Operating Zones in Your Jurisdiction:\n");
    for (int i = 0; i < db.nZones; i++) {
        Zone *zone = &db.zones[i];
        if (staffCanAccessZone(staff, zone->id))
            printf("  %d. %s (%s / %s)\n", zone->id, zone->name,
                   authorityName(zone->authorityId), wardName(zone->wardId));
    }
}

int pickZone(const char *prompt) {
    if (db.nZones == 0) {
        printf("  No zones configured.\n");
        return 0;
    }
    for (;;) {
        listZones();
        int id = readInt(prompt);
        if (id == 0) return 0;
        if (zoneExists(id)) return id;
        printf("  Invalid Zone ID.\n");
    }
}

int pickZoneForStaff(const StaffAccount *staff, const char *prompt) {
    for (;;) {
        listZonesForStaff(staff);
        int id = readInt(prompt);
        if (id == 0) return 0;
        if (staffCanAccessZone(staff, id)) return id;
        printf("  That zone is outside your assigned jurisdiction.\n");
    }
}

Rickshaw *findRick(const char *code) {
    if (!code) return NULL;
    char normalized[32];
    snprintf(normalized, sizeof(normalized), "%s", code);
    upper(normalized);
    for (int i = 0; i < db.nRick; i++)
        if (strcmp(db.rick[i].code, normalized) == 0) return &db.rick[i];
    return NULL;
}

Rickshaw *rickById(int id) {
    for (int i = 0; i < db.nRick; i++)
        if (db.rick[i].id == id) return &db.rick[i];
    return NULL;
}

void normalizeESP32DeviceId(char *deviceId) {
    if (!deviceId) return;

    char cleaned[ESP32_DEVICE_ID_SIZE];
    const char *start = deviceId;
    while (*start && isspace((unsigned char)*start)) start++;

    size_t length = strlen(start);
    while (length > 0 && isspace((unsigned char)start[length - 1])) length--;
    if (length >= sizeof(cleaned)) length = sizeof(cleaned) - 1;

    memcpy(cleaned, start, length);
    cleaned[length] = '\0';
    upper(cleaned);
    snprintf(deviceId, ESP32_DEVICE_ID_SIZE, "%s", cleaned);
}

int validESP32DeviceId(const char *deviceId) {
    if (!deviceId || strlen(deviceId) != 18 ||
        strncmp(deviceId, "ESP32-", 6) != 0) return 0;

    for (int i = 6; i < 18; i++)
        if (!isxdigit((unsigned char)deviceId[i])) return 0;
    return 1;
}

int parseESP32DeviceMessage(const char *line,
                            char deviceId[ESP32_DEVICE_ID_SIZE]) {
    if (!line || !deviceId || strncmp(line, "DEVICE:", 7) != 0) return 0;

    size_t length = strlen(line + 7);
    if (length == 0 || length >= ESP32_DEVICE_ID_SIZE) return -1;
    memcpy(deviceId, line + 7, length + 1);
    normalizeESP32DeviceId(deviceId);
    return validESP32DeviceId(deviceId) ? 1 : -1;
}

Rickshaw *findRickByDeviceId(const char *deviceId) {
    if (!deviceId) return NULL;

    char normalized[ESP32_DEVICE_ID_SIZE];
    size_t length = strlen(deviceId);
    if (length == 0 || length >= sizeof(normalized)) return NULL;
    memcpy(normalized, deviceId, length + 1);
    normalizeESP32DeviceId(normalized);
    if (!validESP32DeviceId(normalized)) return NULL;

    for (int i = 0; i < db.nRick; i++)
        if (strcmp(db.rick[i].esp32DeviceId, normalized) == 0)
            return &db.rick[i];
    return NULL;
}

int esp32DeviceMatchesRickshaw(const Rickshaw *rickshaw, const char *deviceId) {
    if (!rickshaw || !validESP32DeviceId(rickshaw->esp32DeviceId) || !deviceId)
        return 0;

    char normalized[ESP32_DEVICE_ID_SIZE];
    size_t length = strlen(deviceId);
    if (length == 0 || length >= sizeof(normalized)) return 0;
    memcpy(normalized, deviceId, length + 1);
    normalizeESP32DeviceId(normalized);
    return validESP32DeviceId(normalized) &&
           strcmp(rickshaw->esp32DeviceId, normalized) == 0;
}

int esp32DeviceAvailableForRickshaw(const char *deviceId, int rickshawId) {
    Rickshaw *assigned = findRickByDeviceId(deviceId);
    return !assigned || assigned->id == rickshawId;
}

int licenseValid(const Rickshaw *rickshaw) {
    return rickshaw && rickshaw->active && rickshaw->licenseExpiry >= nowT();
}

StaffAccount *staffById(int id) {
    for (int i = 0; i < db.nStaff; i++)
        if (db.staff[i].id == id) return &db.staff[i];
    return NULL;
}

StaffAccount *authenticateStaff(const char *username, const char *password) {
    char hashed[33];
    md5Hash(password, hashed);
    for (int i = 0; i < db.nStaff; i++) {
        StaffAccount *staff = &db.staff[i];
        if (staff->active && strcmp(staff->username, username) == 0 &&
            strcmp(staff->pass, hashed) == 0) return staff;
    }
    return NULL;
}

const char *staffRoleName(int role) {
    switch (role) {
        case ROLE_AUTHORITY_ADMIN: return "Authority Administrator";
        case ROLE_PERMIT_OFFICER: return "Permit Officer";
        case ROLE_WARD_OFFICER: return "Ward Officer";
        case ROLE_WARDEN: return "Warden / Enforcement";
        case ROLE_AUDITOR: return "Auditor";
        default: return "Unknown Role";
    }
}

int staffCanApprovePermits(const StaffAccount *staff) {
    return staff && (staff->role == ROLE_AUTHORITY_ADMIN ||
                     staff->role == ROLE_PERMIT_OFFICER);
}

int staffCanEnforce(const StaffAccount *staff) {
    return staff && (staff->role == ROLE_AUTHORITY_ADMIN ||
                     staff->role == ROLE_WARDEN);
}

int hasPermissionAt(int rickId, int zone, time_t when) {
    for (int i = 0; i < db.nPerm; i++) {
        Permission *permission = &db.perm[i];
        if (permission->rick == rickId && permission->zone == zone &&
            permission->status == PERMIT_APPROVED &&
            permission->validFrom > 0 && permission->validFrom <= when &&
            permission->validUntil >= when && permission->revokedAt == 0)
            return 1;
    }
    return 0;
}

int hasPermission(int rickId, int zone) {
    return hasPermissionAt(rickId, zone, nowT());
}

const char *permissionStatusName(int status) {
    switch (status) {
        case PERMIT_PENDING: return "PENDING";
        case PERMIT_APPROVED: return "APPROVED";
        case PERMIT_REJECTED: return "REJECTED";
        case PERMIT_REVOKED: return "REVOKED";
        default: return "UNKNOWN";
    }
}

static void printPermission(const Permission *permission) {
    Rickshaw *rickshaw = rickById(permission->rick);
    char from[32] = "--", until[32] = "--";
    if (permission->validFrom) fmtTime(permission->validFrom, from);
    if (permission->validUntil) fmtTime(permission->validUntil, until);
    printf("  #%d | Rickshaw: %s | Zone: %s | %s\n",
           permission->id, rickshaw ? rickshaw->code : "Unknown",
           zoneName(permission->zone), permissionStatusName(permission->status));
    printf("       Valid: %s to %s | Reason: %s\n",
           from, until, permission->reason);
}

void listPermissions(int rickFilter, int onlyPending) {
    int count = 0;
    for (int i = 0; i < db.nPerm; i++) {
        Permission *permission = &db.perm[i];
        if (rickFilter && permission->rick != rickFilter) continue;
        if (onlyPending && permission->status != PERMIT_PENDING) continue;
        printPermission(permission);
        count++;
    }
    if (!count) printf("  (No permission records found)\n");
}

void listPermissionsForStaff(const StaffAccount *staff, int onlyPending) {
    int count = 0;
    for (int i = 0; i < db.nPerm; i++) {
        Permission *permission = &db.perm[i];
        if (!staffCanAccessZone(staff, permission->zone)) continue;
        if (onlyPending && permission->status != PERMIT_PENDING) continue;
        printPermission(permission);
        count++;
    }
    if (!count) printf("  (No permission records in your jurisdiction)\n");
}

const char *fineTypeName(int type) {
    switch (type) {
        case FINE_ZONE: return "Zone Violation";
        case FINE_LATE: return "Late Payment";
        case FINE_LICENSE: return "License Violation";
        case FINE_UNREG: return "Unregistered Vehicle";
        case FINE_GEOFENCE: return "GPS Geofence Violation";
        default: return "Other Violation";
    }
}

Fine *addFineDetailed(int rick, int type, int zone, double amount,
                      const char *note, int source, int violationId,
                      int issuedByStaffId) {
    if (db.nFines >= MAX_FINES) return NULL;
    Fine *fine = &db.fines[db.nFines];
    memset(fine, 0, sizeof(*fine));
    fine->id = db.nFines + 1;
    fine->rick = rick;
    fine->type = type;
    fine->zone = zone;
    fine->amount = amount;
    fine->source = source;
    fine->violationId = violationId;
    fine->issuedByStaffId = issuedByStaffId;
    fine->t = nowT();
    if (note) snprintf(fine->note, sizeof(fine->note), "%s", note);
    db.nFines++;
    return fine;
}

Fine *addFine(int rick, int type, int zone, double amount, const char *note) {
    return addFineDetailed(rick, type, zone, amount, note,
                           FINE_SOURCE_MANUAL, 0, 0);
}

int countUnpaidFines(int rickId, double *totalAmount) {
    int count = 0;
    double total = 0.0;
    for (int i = 0; i < db.nFines; i++) {
        Fine *fine = &db.fines[i];
        if (fine->rick == rickId && !fine->paid) {
            count++;
            total += fine->amount;
        }
    }
    if (totalAmount) *totalAmount = total;
    return count;
}

int hasOverdueBill(int rickId) {
    for (int i = 0; i < db.nBills; i++) {
        Bill *bill = &db.bills[i];
        if (bill->rick == rickId && !bill->paid && bill->due < nowT()) return 1;
    }
    return 0;
}

int applyLateFines(void) {
    int added = 0;
    time_t current = nowT();
    for (int i = 0; i < db.nBills; i++) {
        Bill *bill = &db.bills[i];
        if (bill->paid || bill->lateFined || bill->due >= current) continue;
        char note[120];
        snprintf(note, sizeof(note), "Late payment for Bill #%d", bill->id);
        double amount = bill->amount * db.lateFeePercent / 100.0;
        Fine *fine = addFineDetailed(bill->rick, FINE_LATE, 0, amount, note,
                                     FINE_SOURCE_SYSTEM, 0, 0);
        if (!fine) break;
        bill->lateFined = 1;
        added++;
    }
    if (added) saveDB();
    return added;
}

void printBill(const Bill *bill) {
    if (!bill) return;
    char due[32];
    fmtTime(bill->due, due);
    Rickshaw *rickshaw = rickById(bill->rick);
    printf("  Bill #%d | %s | Month: %d\n", bill->id,
           rickshaw ? rickshaw->code : "Unknown", bill->month);
    printf("    %.2f kWh | %.2f BDT | Due: %s | %s\n",
           bill->kwh, bill->amount, due, bill->paid ? "PAID" : "UNPAID");
}

void printFine(const Fine *fine) {
    if (!fine) return;
    Rickshaw *rickshaw = rickById(fine->rick);
    const char *source = fine->source == FINE_SOURCE_GPS ? "GPS AUTO" :
                         fine->source == FINE_SOURCE_SYSTEM ? "SYSTEM" : "MANUAL";
    printf("  Fine #%d | %s | %s | %s\n", fine->id,
           rickshaw ? rickshaw->code : "Unregistered",
           fineTypeName(fine->type), source);
    printf("    Amount: %.2f BDT | %s | Zone: %s\n",
           fine->amount, fine->paid ? "PAID" : "UNPAID", zoneName(fine->zone));
    if (fine->violationId)
        printf("    GPS Violation Episode: #%d\n", fine->violationId);
    printf("    Note: %s\n", fine->note);
}

double haversineMeters(double lat1, double lon1, double lat2, double lon2) {
    double latitude1 = lat1 * PI_VALUE / 180.0;
    double latitude2 = lat2 * PI_VALUE / 180.0;
    double latitudeDifference = (lat2 - lat1) * PI_VALUE / 180.0;
    double longitudeDifference = (lon2 - lon1) * PI_VALUE / 180.0;
    double a = sin(latitudeDifference / 2.0) * sin(latitudeDifference / 2.0) +
               cos(latitude1) * cos(latitude2) *
               sin(longitudeDifference / 2.0) * sin(longitudeDifference / 2.0);
    double c = 2.0 * atan2(sqrt(a), sqrt(1.0 - a));
    return 6371000.0 * c;
}

const char *geofenceStatusName(int status) {
    switch (status) {
        case GEOFENCE_INSIDE: return "INSIDE AUTHORIZED ZONE";
        case GEOFENCE_OUTSIDE: return "OUTSIDE AUTHORIZED ZONES";
        case GEOFENCE_BOUNDARY: return "BOUNDARY BUFFER / UNCERTAIN";
        case GEOFENCE_POOR_FIX: return "GPS FIX REJECTED";
        default: return "GEOFENCE SETUP REQUIRED";
    }
}

static GeofenceState *geofenceStateForRick(int rickId) {
    for (int i = 0; i < MAX_RICK; i++) {
        if (db.geofence[i].rick == rickId) return &db.geofence[i];
    }
    for (int i = 0; i < MAX_RICK; i++) {
        if (db.geofence[i].rick == 0) {
            db.geofence[i].rick = rickId;
            return &db.geofence[i];
        }
    }
    return NULL;
}

static GeofenceViolation *violationById(int id) {
    if (id <= 0 || id > db.nViolations) return NULL;
    return &db.violations[id - 1];
}

static void closeGeofenceEpisode(GeofenceState *state, time_t endedAt) {
    GeofenceViolation *violation = violationById(state->violationId);
    if (violation && violation->status == VIOLATION_OPEN) {
        violation->status = VIOLATION_CLOSED;
        violation->endedAt = endedAt;
    }
    state->active = 0;
    state->outsideFixCount = 0;
    state->insideFixCount = 0;
    state->violationId = 0;
    state->fineId = 0;
    state->fineIssued = 0;
    state->outsideSince = 0;
}

static GeofenceViolation *startGeofenceViolation(GeofenceState *state,
                                                  int rickId,
                                                  time_t createdAt) {
    if (db.nViolations >= MAX_VIOLATIONS) return NULL;
    GeofenceViolation *violation = &db.violations[db.nViolations];
    memset(violation, 0, sizeof(*violation));
    violation->id = db.nViolations + 1;
    violation->rick = rickId;
    violation->closestZone = state->closestZone;
    violation->status = VIOLATION_OPEN;
    violation->outsideSince = state->outsideSince;
    violation->createdAt = createdAt;
    violation->lastLatitude = state->lastLatitude;
    violation->lastLongitude = state->lastLongitude;
    violation->lastDistanceMeters = state->lastDistanceMeters;
    db.nViolations++;
    state->violationId = violation->id;
    return violation;
}

static int zoneAlreadyListed(const int *zoneIds, int count, int zoneId) {
    for (int i = 0; i < count; i++)
        if (zoneIds[i] == zoneId) return 1;
    return 0;
}

static int collectAuthorizedZones(int rickId, time_t when,
                                  int *zoneIds, int capacity) {
    Rickshaw *rickshaw = rickById(rickId);
    int count = 0;
    if (!rickshaw) return 0;
    if (rickshaw->homeZone > 0 && count < capacity)
        zoneIds[count++] = rickshaw->homeZone;
    for (int i = 0; i < db.nPerm && count < capacity; i++) {
        Permission *permission = &db.perm[i];
        if (permission->rick != rickId ||
            !hasPermissionAt(rickId, permission->zone, when) ||
            zoneAlreadyListed(zoneIds, count, permission->zone)) continue;
        zoneIds[count++] = permission->zone;
    }
    return count;
}

static double effectiveBuffer(const Zone *zone, double hdop) {
    double buffer = zone->boundaryBufferMeters;
    if (hdop > 0.0 && isfinite(hdop)) {
        double estimatedAccuracy = hdop * 10.0;
        if (estimatedAccuracy > 100.0) estimatedAccuracy = 100.0;
        if (estimatedAccuracy > buffer) buffer = estimatedAccuracy;
    }
    return buffer;
}

int processGeofenceFix(int rickId, double latitude, double longitude,
                       int satellites, double hdop, time_t fixTime,
                       GeofenceResult *result) {
    GeofenceResult localResult = {0};
    if (!result) result = &localResult;
    memset(result, 0, sizeof(*result));
    result->status = GEOFENCE_POOR_FIX;

    if (!rickById(rickId) || !isfinite(latitude) || !isfinite(longitude) ||
        latitude < -90.0 || latitude > 90.0 ||
        longitude < -180.0 || longitude > 180.0 ||
        satellites < db.geofenceMinSatellites ||
        (hdop > 0.0 && (!isfinite(hdop) || hdop > 5.0))) return 0;

    GeofenceState *state = geofenceStateForRick(rickId);
    if (!state) return 0;
    int changed = 0;

    if (state->lastValidFixAt > 0 &&
        (fixTime < state->lastValidFixAt ||
         fixTime - state->lastValidFixAt > db.geofenceMaxGapSeconds)) {
        closeGeofenceEpisode(state, fixTime);
        changed = 1;
    }

    state->lastValidFixAt = fixTime;
    state->lastLatitude = latitude;
    state->lastLongitude = longitude;

    int authorized[MAX_ZONES];
    int authorizedCount = collectAuthorizedZones(
        rickId, fixTime, authorized, MAX_ZONES);
    if (authorizedCount == 0) {
        closeGeofenceEpisode(state, fixTime);
        result->status = GEOFENCE_UNCONFIGURED;
        saveDB();
        return 1;
    }

    int inside = 0;
    int clearlyOutside = 1;
    double nearestDistance = -1.0;
    int nearestZone = 0;

    for (int i = 0; i < authorizedCount; i++) {
        Zone *zone = zoneById(authorized[i]);
        if (!zone || !zone->active || !zone->geofenceEnabled ||
            zone->radiusMeters <= 0.0) {
            closeGeofenceEpisode(state, fixTime);
            result->status = GEOFENCE_UNCONFIGURED;
            saveDB();
            return 1;
        }
        double distance = haversineMeters(latitude, longitude,
                                          zone->centerLatitude,
                                          zone->centerLongitude);
        if (nearestDistance < 0.0 || distance < nearestDistance) {
            nearestDistance = distance;
            nearestZone = zone->id;
        }
        if (distance <= zone->radiusMeters) inside = 1;
        if (distance <= zone->radiusMeters + effectiveBuffer(zone, hdop))
            clearlyOutside = 0;
    }

    state->closestZone = nearestZone;
    state->lastDistanceMeters = nearestDistance;
    result->closestZone = nearestZone;
    result->closestDistanceMeters = nearestDistance;

    if (inside) {
        result->status = GEOFENCE_INSIDE;
        state->outsideFixCount = 0;
        if (state->active) {
            state->insideFixCount++;
            if (state->insideFixCount >= db.geofenceRequiredFixes) {
                closeGeofenceEpisode(state, fixTime);
                changed = 1;
            }
        } else {
            state->insideFixCount = 0;
            state->outsideSince = 0;
        }
    } else if (!clearlyOutside) {
        result->status = GEOFENCE_BOUNDARY;
        if (state->active || state->outsideFixCount > 0) {
            closeGeofenceEpisode(state, fixTime);
            changed = 1;
        }
    } else {
        result->status = GEOFENCE_OUTSIDE;
        state->insideFixCount = 0;
        if (!state->active) {
            if (state->outsideFixCount == 0) state->outsideSince = fixTime;
            state->outsideFixCount++;
            if (state->outsideFixCount >= db.geofenceRequiredFixes) {
                state->active = 1;
                if (startGeofenceViolation(state, rickId, fixTime)) changed = 1;
            }
        }

        GeofenceViolation *violation = violationById(state->violationId);
        if (violation) {
            violation->closestZone = nearestZone;
            violation->lastLatitude = latitude;
            violation->lastLongitude = longitude;
            violation->lastDistanceMeters = nearestDistance;
        }

        if (state->active && state->outsideSince > 0) {
            result->outsideSeconds = (int)(fixTime - state->outsideSince);
            int graceSeconds = db.geofenceGraceMinutes * 60;
            if (!state->fineIssued && result->outsideSeconds >= graceSeconds &&
                violation) {
                char note[120];
                snprintf(note, sizeof(note),
                         "Outside all authorized zones for %d continuous minutes; nearest permitted zone: %s",
                         db.geofenceGraceMinutes, zoneName(nearestZone));
                Fine *fine = addFineDetailed(
                    rickId, FINE_GEOFENCE, nearestZone, db.geofenceFine,
                    note, FINE_SOURCE_GPS, violation->id, 0);
                if (fine) {
                    state->fineIssued = 1;
                    state->fineId = fine->id;
                    violation->fineId = fine->id;
                    violation->finedAt = fixTime;
                    result->fineCreated = 1;
                    result->fineId = fine->id;
                    changed = 1;
                }
            }
        }
    }

    if (changed || state->lastPersistedAt == 0 ||
        fixTime - state->lastPersistedAt >= 60) {
        state->lastPersistedAt = fixTime;
        saveDB();
    }
    return 1;
}
