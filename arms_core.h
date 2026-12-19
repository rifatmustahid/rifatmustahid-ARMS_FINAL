#ifndef ARMS_CORE_H
#define ARMS_CORE_H

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define MAX_AUTHORITIES 100
#define MAX_ZONES       200
#define MAX_WARDS       600
#define MAX_STAFF       500
#define MAX_STATIONS    100
#define MAX_RICK        500
#define MAX_PERM        2000
#define MAX_SESS        5000
#define MAX_BILLS       2000
#define MAX_FINES       5000
#define MAX_UNION_TX    2000
#define MAX_COMPLAINTS  1000
#define MAX_VIOLATIONS  5000

#define ESP32_DEVICE_ID_SIZE 24

#define DATA_FILE       "arms_data.bin"
#define MAGIC           0x41524D56u
#define DB_VERSION      3u

#define AUTH_CITY_CORPORATION 1
#define AUTH_POURASHAVA       2
#define AUTH_UNION_PARISHAD   3

#define ROLE_AUTHORITY_ADMIN 1
#define ROLE_PERMIT_OFFICER  2
#define ROLE_WARD_OFFICER    3
#define ROLE_WARDEN          4
#define ROLE_AUDITOR         5

#define PERMIT_TEMPORARY 1
#define PERMIT_BASE      2

#define PERMIT_PENDING  0
#define PERMIT_APPROVED 1
#define PERMIT_REJECTED 2
#define PERMIT_REVOKED  3

#define FINE_ZONE      1
#define FINE_LATE      2
#define FINE_LICENSE   3
#define FINE_UNREG     4
#define FINE_GEOFENCE  5

#define FINE_SOURCE_MANUAL 1
#define FINE_SOURCE_GPS    2
#define FINE_SOURCE_SYSTEM 3

#define VIOLATION_OPEN   1
#define VIOLATION_CLOSED 2

#define GEOFENCE_UNCONFIGURED 0
#define GEOFENCE_INSIDE       1
#define GEOFENCE_OUTSIDE      2
#define GEOFENCE_BOUNDARY     3
#define GEOFENCE_POOR_FIX     4

typedef struct {
    int id;
    char name[64];
    int type;
    int active;
    double fundBalance;
} LocalAuthority;

typedef struct {
    int id;
    char name[40];
    int authorityId;
    int active;
} Ward;

typedef struct {
    int id;
    char name[40];
    int authorityId;
    int wardId;
    double centerLatitude;
    double centerLongitude;
    double radiusMeters;
    double boundaryBufferMeters;
    int geofenceEnabled;
    int active;
} Zone;

typedef struct {
    int id;
    char name[40];
    int zone;
} Station;

typedef struct {
    int id;
    char code[16];
    char owner[40], ownerNid[20], phone[20];
    char driver[40], driverNid[20];
    char pin[40];
    int homeZone;
    time_t licenseExpiry;
    int active;
    char esp32DeviceId[ESP32_DEVICE_ID_SIZE];
} Rickshaw;

typedef struct {
    int id, rick, zone;
    int permitType;
    int hours;
    int status;
    char reason[80];
    time_t requestedAt;
    time_t validFrom;
    time_t validUntil;
    time_t approvedAt;
    int reviewedByStaffId;
    time_t revokedAt;
} Permission;

typedef struct {
    int id, rick, station, month;
    double kwh, cost;
    time_t t;
} Session;

typedef struct {
    int id, rick, month, paid, lateFined;
    double kwh, amount;
    time_t due, paidAt;
} Bill;

typedef struct {
    int id, rick, type, zone, paid;
    int source;
    int violationId;
    int issuedByStaffId;
    double amount;
    char note[120];
    time_t t, paidAt;
} Fine;

typedef struct {
    int id, rick, type, authorityId;
    double amount;
    char note[80];
    time_t t;
} UnionTx;

typedef struct {
    int id, rick, authorityId, resolved;
    char passenger[32];
    char issue[80];
    time_t t;
} Complaint;

typedef struct {
    int id;
    char username[32];
    char pass[40];
    char fullName[40];
    int role;
    int authorityId;
    int wardId;
    int zoneId;
    int active;
} StaffAccount;

typedef struct {
    int rick;
    int active;
    int outsideFixCount;
    int insideFixCount;
    int violationId;
    int fineId;
    int fineIssued;
    int closestZone;
    time_t outsideSince;
    time_t lastValidFixAt;
    time_t lastPersistedAt;
    double lastLatitude;
    double lastLongitude;
    double lastDistanceMeters;
} GeofenceState;

typedef struct {
    int id;
    int rick;
    int closestZone;
    int status;
    int fineId;
    time_t outsideSince;
    time_t createdAt;
    time_t finedAt;
    time_t endedAt;
    double lastLatitude;
    double lastLongitude;
    double lastDistanceMeters;
} GeofenceViolation;

typedef struct {
    int status;
    int closestZone;
    int outsideSeconds;
    int fineCreated;
    int fineId;
    double closestDistanceMeters;
} GeofenceResult;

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
    Rickshaw rick[MAX_RICK];
    Permission perm[MAX_PERM];
    Session sess[MAX_SESS];
    Bill bills[MAX_BILLS];
    Fine fines[MAX_FINES];
    UnionTx unionTx[MAX_UNION_TX];
    Complaint complaints[MAX_COMPLAINTS];
    GeofenceState geofence[MAX_RICK];
    GeofenceViolation violations[MAX_VIOLATIONS];
} DB;

extern DB db;

time_t nowT(void);
void fmtTime(time_t t, char *buf);
int curMonth(void);
void readLine(const char *prompt, char *buf, int size);
void readPassword(const char *prompt, char *buf, int size);
int readInt(const char *prompt);
double readDouble(const char *prompt);
int isBack(const char *s);
void upper(char *s);
void line(void);
void clearScreen(void);
void pauseScreen(void);
void title(const char *t);
void md5Hash(const char *input, char outHex[33]);

void saveDB(void);
void loadDB(void);

LocalAuthority *authorityById(int id);
Ward *wardById(int id);
Zone *zoneById(int id);
const char *authorityName(int id);
const char *authorityTypeName(int type);
const char *wardName(int id);
const char *zoneName(int id);
int zoneExists(int id);
const char *stationName(int id);
void listZones(void);
void listZonesForStaff(const StaffAccount *staff);
int pickZone(const char *prompt);
int pickZoneForStaff(const StaffAccount *staff, const char *prompt);

Rickshaw *findRick(const char *code);
Rickshaw *rickById(int id);
Rickshaw *findRickByDeviceId(const char *deviceId);
void normalizeESP32DeviceId(char *deviceId);
int validESP32DeviceId(const char *deviceId);
int parseESP32DeviceMessage(const char *line,
                            char deviceId[ESP32_DEVICE_ID_SIZE]);
int esp32DeviceMatchesRickshaw(const Rickshaw *rickshaw, const char *deviceId);
int esp32DeviceAvailableForRickshaw(const char *deviceId, int rickshawId);
int licenseValid(const Rickshaw *r);

StaffAccount *staffById(int id);
StaffAccount *authenticateStaff(const char *username, const char *password);
const char *staffRoleName(int role);
int staffCanAccessZone(const StaffAccount *staff, int zoneId);
int staffCanApprovePermits(const StaffAccount *staff);
int staffCanEnforce(const StaffAccount *staff);

int hasPermission(int rickId, int zone);
int hasPermissionAt(int rickId, int zone, time_t when);
void listPermissions(int rickFilter, int onlyPending);
void listPermissionsForStaff(const StaffAccount *staff, int onlyPending);
const char *permissionStatusName(int status);

Fine *addFine(int rick, int type, int zone, double amount, const char *note);
Fine *addFineDetailed(int rick, int type, int zone, double amount,
                      const char *note, int source, int violationId,
                      int issuedByStaffId);
const char *fineTypeName(int type);
int applyLateFines(void);
int hasOverdueBill(int rickId);
int countUnpaidFines(int rickId, double *totalAmt);
void printBill(const Bill *b);
void printFine(const Fine *f);

double haversineMeters(double lat1, double lon1, double lat2, double lon2);
int processGeofenceFix(int rickId, double latitude, double longitude,
                       int satellites, double hdop, time_t fixTime,
                       GeofenceResult *result);
const char *geofenceStatusName(int status);

#endif
