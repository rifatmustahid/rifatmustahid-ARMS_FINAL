
#define WIN32_LEAN_AND_MEAN

#include <windows.h>
#include <conio.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#include "arms_core.h"
#include "gps_tracking.h"

/*
 * ============================================
 * ARMS - AUTO RICKSHAW MANAGEMENT SYSTEM
 *
 * LIVE GPS TRACKING DASHBOARD
 *
 * Hardware:
 *   ESP32 Dev Board
 *   NEO-6M GPS Module
 *
 * Connection:
 *   Windows USB Serial COM7
 *   Baud Rate: 115200
 *
 * Features:
 *   1. Fixed console dashboard
 *   2. Live latitude and longitude
 *   3. Live GPS speed
 *   4. Satellite count
 *   5. GPS signal status
 *   6. Auto-update without scrolling
 *   7. Press Q to return to ARMS
 *
 * ============================================
 */

/* ============================================
   CONFIGURATION
   ============================================ */

#define GPS_PORT "\\\\.\\COM7"
#define GPS_PORT_NAME "COM7"

#define GPS_BAUD CBR_115200

#define LINE_SIZE 192

#define GPS_STALE_MS 5000

#define DEVICE_HANDSHAKE_TIMEOUT_MS 8000

#define DASHBOARD_UPDATE_MS 250

#define GPS_READ_BUFFER 256


/* ============================================
   GPS DATA STRUCTURE
   ============================================ */

typedef struct {

    double latitude;
    double longitude;
    double speed;
    double hdop;

    int satellites;

    int hasPosition;
    int hasSpeed;
    int hasHdop;

    ULONGLONG lastFixTime;
    ULONGLONG lastMessageTime;
    ULONGLONG lastSpeedTime;
    ULONGLONG lastSatTime;
    ULONGLONG lastHdopTime;

    unsigned long totalUpdates;

    GeofenceResult geofence;

    char deviceId[ESP32_DEVICE_ID_SIZE];
    int deviceSeen;
    int deviceVerified;
    int deviceRejected;

} GPSState;


/* ============================================
   CONSOLE DASHBOARD
   ============================================ */

static HANDLE consoleHandle = NULL;


/* ============================================
   VALIDATE COORDINATES
   ============================================ */

static int validCoordinates(
    double lat,
    double lng
) {
    return isfinite(lat) &&
           isfinite(lng) &&
           lat >= -90.0 &&
           lat <= 90.0 &&
           lng >= -180.0 &&
           lng <= 180.0;
}

/* ============================================
   OPEN ESP32 SERIAL PORT
   ============================================ */

static HANDLE openGPSPort(void) {

    HANDLE port = CreateFileA(
        GPS_PORT,
        GENERIC_READ | GENERIC_WRITE,
        0,
        NULL,
        OPEN_EXISTING,
        0,
        NULL
    );

    if (port == INVALID_HANDLE_VALUE) {

        DWORD openError = GetLastError();
        printf("\n");
        printf("  [ERROR] Cannot open %s.\n",
               GPS_PORT_NAME);

        printf("  Windows Error: %lu\n",
               openError);

        printf("\n");
        printf("  Check:\n");
        printf("  1. ESP32 USB is connected.\n");
        printf("  2. COM port is correct.\n");
        printf("  3. Arduino Serial Monitor is closed.\n");
        printf("  4. Python GPS dashboard is closed.\n");

        return INVALID_HANDLE_VALUE;
    }

    DCB settings = {0};

    settings.DCBlength = sizeof(settings);

    if (!GetCommState(port, &settings)) {

        printf("  [ERROR] Cannot read COM settings.\n");

        CloseHandle(port);

        return INVALID_HANDLE_VALUE;
    }

    settings.BaudRate = GPS_BAUD;

    settings.ByteSize = 8;

    settings.Parity = NOPARITY;

    settings.StopBits = ONESTOPBIT;

    settings.fBinary = TRUE;

    settings.fParity = FALSE;

    settings.fOutxCtsFlow = FALSE;

    settings.fOutxDsrFlow = FALSE;

    settings.fOutX = FALSE;

    settings.fInX = FALSE;

    settings.fDtrControl = DTR_CONTROL_DISABLE;

    settings.fRtsControl = RTS_CONTROL_DISABLE;

    if (!SetCommState(port, &settings)) {

        printf("  [ERROR] Serial configuration failed.\n");

        CloseHandle(port);

        return INVALID_HANDLE_VALUE;
    }

    COMMTIMEOUTS timeouts = {0};

    timeouts.ReadIntervalTimeout = MAXDWORD;

    timeouts.ReadTotalTimeoutMultiplier = 0;

    timeouts.ReadTotalTimeoutConstant = 0;

    timeouts.WriteTotalTimeoutMultiplier = 0;

    timeouts.WriteTotalTimeoutConstant = 200;

    if (!SetCommTimeouts(port, &timeouts)) {

        printf("  [ERROR] Serial timeout setup failed.\n");

        CloseHandle(port);

        return INVALID_HANDLE_VALUE;
    }

    SetupComm(port, 4096, 4096);

    PurgeComm(port, PURGE_RXCLEAR);

    return port;
}


/* ============================================
   PARSE GPS:lat,lng
   ============================================ */

static int parseGPSLine(
    const char *line,
    double *lat,
    double *lng
) {

    if (strncmp(line, "GPS:", 4) != 0) {
        return 0;
    }

    double a, b;

    int consumed = 0;

    if (sscanf(
            line + 4,
            " %lf , %lf %n",
            &a,
            &b,
            &consumed
        ) != 2) {

        return 0;
    }

    if (consumed == 0 ||
        line[4 + consumed] != '\0') {

        return 0;
    }

    if (!validCoordinates(a, b)) {
        return 0;
    }

    *lat = a;

    *lng = b;

    return 1;
}


/* ============================================
   PARSE DATA:lat,lng,speed,satellites
   ============================================ */

static int parseDataLine(
    const char *line,
    double *lat,
    double *lng,
    double *speed,
    int *satellites,
    double *hdop,
    int *hasHdop
) {

    if (strncmp(line, "DATA:", 5) != 0) {
        return 0;
    }

    double a, b, s, h = -1.0;

    int count;

    int consumed = 0;

    int fields = sscanf(
        line + 5,
        " %lf , %lf , %lf , %d , %lf %n",
        &a, &b, &s, &count, &h, &consumed
    );

    if (fields != 5) {
        consumed = 0;
        fields = sscanf(
            line + 5,
            " %lf , %lf , %lf , %d %n",
            &a, &b, &s, &count, &consumed
        );
        if (fields != 4) return 0;
    }

    if (consumed == 0 ||
        line[5 + consumed] != '\0') {

        return 0;
    }

    if (!validCoordinates(a, b)) {
        return 0;
    }

    if (!isfinite(s) ||
        s < 0.0 ||
        s > 500.0) {

        return 0;
    }

    if (count < -1 || count > 100) {
        return 0;
    }

    if (fields == 5 && (!isfinite(h) || h <= 0.0 || h > 50.0)) {
        return 0;
    }

    *lat = a;

    *lng = b;

    *speed = s;

    *satellites = count;

    *hdop = h;
    *hasHdop = fields == 5;

    return 1;
}


/* ============================================
   PROCESS GPS SERIAL MESSAGE
   ============================================ */

static int processGPSMessage(
    const char *line,
    GPSState *gps
) {

    double lat;
    double lng;
    double speed;
    double hdop;

    int satellites;
    int hasHdop;

    ULONGLONG now = GetTickCount64();

    /* Complete GPS record */

    if (parseDataLine(
            line,
            &lat,
            &lng,
            &speed,
            &satellites,
            &hdop,
            &hasHdop
        )) {

        gps->latitude = lat;

        gps->longitude = lng;

        gps->speed = speed;

        gps->satellites = satellites;

        gps->hasPosition = 1;

        gps->hasSpeed = 1;

        gps->hasHdop = hasHdop;
        if (hasHdop) gps->hdop = hdop;

        gps->lastFixTime = now;
        gps->lastMessageTime = now;
        gps->lastSpeedTime = now;
        gps->lastSatTime = now;
        if (hasHdop) gps->lastHdopTime = now;

        gps->totalUpdates++;

        return 1;
    }

    /* GPS latitude/longitude record */

    if (parseGPSLine(
            line,
            &lat,
            &lng
        )) {

        gps->latitude = lat;

        gps->longitude = lng;

        gps->hasPosition = 1;

        gps->lastFixTime = now;
        gps->lastMessageTime = now;

        gps->totalUpdates++;

        return 1;
    }

    /* Satellite signal lost */

    if (strcmp(line, "NOFIX") == 0) {

        gps->lastMessageTime = now;
        gps->hasPosition = 0;

        gps->hasSpeed = 0;

        gps->satellites = -1;

        return 0;
    }

    /* Satellite number */

    if (strncmp(
            line,
            "SATELLITES:",
            11
        ) == 0) {

        char *end = NULL;

        long value = strtol(
            line + 11,
            &end,
            10
        );

        if (end != line + 11 &&
            *end == '\0' &&
            value >= 0 &&
            value <= 100) {

            gps->satellites = (int)value;
            gps->lastSatTime = now;
            gps->lastMessageTime = now;
        }

        return 0;
    }

    /* GPS speed */

    if (strncmp(
            line,
            "SPEED_KMPH:",
            11
        ) == 0) {

        char *end = NULL;

        double value = strtod(
            line + 11,
            &end
        );

        if (end != line + 11 &&
            *end == '\0' &&
            isfinite(value) &&
            value >= 0.0 &&
            value <= 500.0) {

            gps->speed = value;

            gps->hasSpeed = 1;
            gps->lastSpeedTime = now;
            gps->lastMessageTime = now;
        }

        return 0;
    }

    /* Ignore informational messages */
    return 0;
}


/* ============================================
   FIXED DASHBOARD DISPLAY
   ============================================ */

static void drawDashboard(const char *rickshawNumber,
                          const char *expectedDeviceId,
                          const GPSState *gps,
                          int connected) {
    ULONGLONG now = GetTickCount64();
    int silent = now - gps->lastMessageTime > GPS_STALE_MS;
    int freshFix = connected && gps->deviceVerified && gps->hasPosition &&
                   now - gps->lastFixTime <= GPS_STALE_MS;
    const char *fix = "SEARCHING / NO FIX";
    const char *connection = "CONNECTED";
    const char *deviceAuth = "WAITING FOR DEVICE ID";
    const char *connectedDevice = gps->deviceSeen ? gps->deviceId : "--";
    char latitude[32] = "--", longitude[32] = "--";
    char speed[32] = "--", satellites[16] = "--", hdop[16] = "--";
    char geofence[80];
    char distance[32] = "--";
    char outsideTime[32] = "--";

    if (!connected) {
        connection = "DISCONNECTED";
        fix = "UNAVAILABLE";
    } else if (silent) {
        connection = "PORT OPEN / NO RECENT DATA";
        fix = "STALE / NO GPS DATA";
    } else if (freshFix) {
        fix = "FIX ACQUIRED";
    } else if (gps->hasPosition) {
        fix = "STALE / WAITING FOR POSITION";
    }

    if (gps->deviceRejected)
        deviceAuth = "REJECTED - WRONG ESP32";
    else if (gps->deviceVerified)
        deviceAuth = "VERIFIED";

    if (freshFix) {
        snprintf(latitude, sizeof(latitude), "%.6f", gps->latitude);
        snprintf(longitude, sizeof(longitude), "%.6f", gps->longitude);
        if (gps->hasSpeed && now - gps->lastSpeedTime <= GPS_STALE_MS)
            snprintf(speed, sizeof(speed), "%.2f km/h", gps->speed);
    }
    if (connected && gps->satellites >= 0 && now - gps->lastSatTime <= GPS_STALE_MS)
        snprintf(satellites, sizeof(satellites), "%d", gps->satellites);
    if (connected && gps->hasHdop && now - gps->lastHdopTime <= GPS_STALE_MS)
        snprintf(hdop, sizeof(hdop), "%.2f", gps->hdop);
    snprintf(geofence, sizeof(geofence), "%s",
             geofenceStatusName(gps->geofence.status));
    if (gps->geofence.closestDistanceMeters > 0.0)
        snprintf(distance, sizeof(distance), "%.1f m from centre",
                 gps->geofence.closestDistanceMeters);
    if (gps->geofence.outsideSeconds > 0)
        snprintf(outsideTime, sizeof(outsideTime), "%d:%02d elapsed",
                 gps->geofence.outsideSeconds / 60,
                 gps->geofence.outsideSeconds % 60);

    char frame[1024];
    snprintf(frame, sizeof(frame),
             "  ARMS | LIVE GPS TRACKING\n"
             "  Rickshaw     : %s\n"
             "  Device       : ESP32 + NEO-6M on %s, 115200 baud\n"
             "  Assigned ID  : %s\n"
             "  Connected ID : %s\n"
             "  Device auth  : %s\n"
             "  Connection   : %s\n"
             "  GPS status   : %s\n"
             "  Latitude     : %s\n"
             "  Longitude    : %s\n"
             "  Speed        : %s\n"
             "  Satellites   : %s\n"
             "  HDOP         : %s\n"
             "  GPS updates  : %lu\n"
             "  Geofence     : %s\n"
             "  Zone         : %s\n"
             "  Distance     : %s\n"
             "  Outside time : %s\n"
             "  Auto fine    : %s\n"
             "\n"
             "  Press Q to return to the main menu.\n",
             rickshawNumber, GPS_PORT_NAME, expectedDeviceId,
             connectedDevice, deviceAuth, connection, fix,
             latitude, longitude, speed, satellites, hdop, gps->totalUpdates,
             geofence,
             gps->geofence.closestZone ? zoneName(gps->geofence.closestZone) : "--",
             distance, outsideTime,
             gps->geofence.fineCreated ? "1,000 BDT FINE CREATED" : "--");

    CONSOLE_SCREEN_BUFFER_INFO screen;
    if (!GetConsoleScreenBufferInfo(consoleHandle, &screen)) {
        fputs(frame, stdout);
        fflush(stdout);
        return;
    }

    /* Address each visible row directly so refreshes cannot scroll the console. */
    COORD pos = {screen.srWindow.Left, screen.srWindow.Top};
    char row[72];
    size_t width = (size_t)(screen.srWindow.Right - screen.srWindow.Left + 1);
    if (width > sizeof(row))
        width = sizeof(row);

    for (const char *p = frame; *p && pos.Y <= screen.srWindow.Bottom; ) {
        const char *end = strchr(p, '\n');
        size_t length = (size_t)(end - p); /* Every row above ends with a newline. */
        memset(row, ' ', width);
        memcpy(row, p, length < width ? length : width);
        DWORD written;
        WriteConsoleOutputCharacterA(consoleHandle, row, (DWORD)width, pos, &written);
        pos.Y++;
        p = end + 1;
    }
    if (pos.Y > screen.srWindow.Bottom)
        pos.Y = screen.srWindow.Bottom;
    SetConsoleCursorPosition(consoleHandle, pos);
}


/* ============================================
   LIVE TRACKING FUNCTION
   ============================================ */

int trackRickshaw(
    const char *rickshawNumber
) {

    if (rickshawNumber == NULL ||
        rickshawNumber[0] == '\0') {

        printf("  Invalid Rickshaw ID.\n");

        return 0;
    }

    Rickshaw *registeredRickshaw = findRick(rickshawNumber);
    if (!registeredRickshaw) {
        printf("  Rickshaw is not registered.\n");
        return 0;
    }
    if (!validESP32DeviceId(registeredRickshaw->esp32DeviceId)) {
        printf("  [DENIED] No valid ESP32 is assigned to %s.\n", rickshawNumber);
        printf("  Admin must bind the device before GPS tracking can start.\n");
        return 0;
    }

    char expectedDeviceId[ESP32_DEVICE_ID_SIZE];
    snprintf(expectedDeviceId, sizeof(expectedDeviceId), "%s",
             registeredRickshaw->esp32DeviceId);

    /* Connect ESP32 serial port */

    HANDLE port = openGPSPort();

    if (port == INVALID_HANDLE_VALUE) {
        return 0;
    }

    /* Clear console once */

    system("cls");

    /* Initialize console */

    consoleHandle = GetStdHandle(
        STD_OUTPUT_HANDLE
    );

    /* Initialize GPS data */

    GPSState gps = {0};

    gps.satellites = -1;
    gps.lastMessageTime = GetTickCount64();

    /* Serial input buffer */

    char line[LINE_SIZE];

    int lineLength = 0;

    int overflow = 0;

    ULONGLONG lastDashboardUpdate = gps.lastMessageTime;
    ULONGLONG handshakeStarted = gps.lastMessageTime;
    DWORD serialError = ERROR_SUCCESS;
    int accessDenied = 0;
    int handshakeTimedOut = 0;

    /* First dashboard draw */

    drawDashboard(
        rickshawNumber,
        expectedDeviceId,
        &gps,
        1
    );

    /* ====================================
       MAIN TRACKING LOOP
       ==================================== */

    for (;;) {

        /* Press Q to stop */

        if (_kbhit()) {

            int key = _getch();

            if (key == 'q' || key == 'Q') {
                break;
            }
        }

        /* Read incoming ESP32 data */

        char buffer[GPS_READ_BUFFER];

        DWORD bytesRead = 0;

        BOOL success = ReadFile(
            port,
            buffer,
            sizeof(buffer),
            &bytesRead,
            NULL
        );

        if (!success) {

            serialError = GetLastError();
            drawDashboard(
                rickshawNumber,
                expectedDeviceId,
                &gps,
                0
            );

            break;
        }

        /* Process incoming characters */

        for (DWORD i = 0; i < bytesRead; i++) {

            char c = buffer[i];

            if (c == '\r') {
                continue;
            }

            if (c == '\n') {

                if (!overflow &&
                    lineLength > 0) {

                    line[lineLength] = '\0';

                    char reportedDeviceId[ESP32_DEVICE_ID_SIZE];
                    int deviceMessage = parseESP32DeviceMessage(
                        line, reportedDeviceId);

                    if (deviceMessage != 0) {
                        gps.deviceSeen = 1;
                        gps.lastMessageTime = GetTickCount64();

                        if (deviceMessage < 0) {
                            snprintf(gps.deviceId, sizeof(gps.deviceId),
                                     "INVALID");
                            gps.deviceRejected = 1;
                            accessDenied = 1;
                        } else {
                            snprintf(gps.deviceId, sizeof(gps.deviceId),
                                     "%s", reportedDeviceId);
                            gps.deviceVerified = esp32DeviceMatchesRickshaw(
                                registeredRickshaw, reportedDeviceId);
                            gps.deviceRejected = !gps.deviceVerified;
                            if (gps.deviceRejected) accessDenied = 1;
                        }
                    } else if (gps.deviceVerified) {
                        int newPosition = processGPSMessage(line, &gps);
                        if (newPosition) {
                        Rickshaw *rickshaw = findRick(rickshawNumber);
                        if (rickshaw) {
                            double currentHdop = gps.hasHdop ? gps.hdop : -1.0;
                            processGeofenceFix(
                                rickshaw->id,
                                gps.latitude,
                                gps.longitude,
                                gps.satellites,
                                currentHdop,
                                nowT(),
                                &gps.geofence
                            );
                        }
                    }
                    }
                }

                lineLength = 0;

                overflow = 0;

                continue;
            }

            if (overflow) {
                continue;
            }

            if (lineLength < LINE_SIZE - 1) {

                line[lineLength++] = c;

            } else {

                overflow = 1;

                lineLength = 0;
            }
        }

        if (accessDenied) {
            drawDashboard(rickshawNumber, expectedDeviceId, &gps, 1);
            break;
        }

        /* The dashboard checks the age of each reading independently. */

        ULONGLONG now = GetTickCount64();

        if (!gps.deviceVerified &&
            now - handshakeStarted >= DEVICE_HANDSHAKE_TIMEOUT_MS) {
            handshakeTimedOut = 1;
            drawDashboard(rickshawNumber, expectedDeviceId, &gps, 1);
            break;
        }

        /* Refresh fixed dashboard */

        if (now - lastDashboardUpdate >=
            DASHBOARD_UPDATE_MS) {

            drawDashboard(
                rickshawNumber,
                expectedDeviceId,
                &gps,
                1
            );

            lastDashboardUpdate = now;
        }

        Sleep(20);
    }

    /* Close ESP32 COM port */

    CloseHandle(port);

    if (accessDenied) {
        printf("\n  [ACCESS DENIED] Connected ESP32 does not belong to %s.\n",
               rickshawNumber);
        printf("  Expected: %s\n", expectedDeviceId);
        printf("  Received: %s\n", gps.deviceSeen ? gps.deviceId : "INVALID");
        Rickshaw *owner = findRickByDeviceId(gps.deviceId);
        if (owner) printf("  That ESP32 is assigned to %s.\n", owner->code);
        return 0;
    }

    if (handshakeTimedOut) {
        printf("\n  [ACCESS DENIED] No ESP32 hardware ID was received.\n");
        printf("  Upload the ARMS device-binding Arduino sketch first.\n");
        printf("  Expected message: DEVICE:%s\n", expectedDeviceId);
        return 0;
    }

    if (serialError != ERROR_SUCCESS) {
        printf("  Serial connection lost (Windows error %lu).\n", serialError);
        return 0;
    }
    return 1;
}
