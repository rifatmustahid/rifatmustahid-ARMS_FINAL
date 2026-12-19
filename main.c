
#include <stdio.h>
#include <stdlib.h>
#include <signal.h>

#include "arms_core.h"
#include "admin_module.h"
#include "portal_module.h"
#include "station_module.h"
#include "warden_module.h"
#include "union_module.h"
#include "ai_module.h"
#include "gps_tracking.h"

/* ========================================
   ARMS MAIN PROGRAM
   ======================================== */

static void handleCtrlC(int sig) {
    (void)sig;
    saveDB();

    printf("\n\n  Data saved. Exiting...\n");
    fflush(stdout);
    _Exit(0);
}

/* ========================================
   LIVE GPS TRACKING MENU
   ======================================== */

static void trackingMenu(void) {
    char code[32];

    clearScreen();
    title("ARMS LIVE GPS TRACKING");

    if (db.nRick == 0) {
        printf("  No rickshaws registered.\n");
        pauseScreen();
        return;
    }

    printf("  Registered rickshaws: %d\n", db.nRick);
    printf("  Example: AR-0001\n\n");

    readLine(
        "  Rickshaw ID (0 = Back): ",
        code,
        sizeof(code)
    );

    if (!code[0] || isBack(code))
        return;

    Rickshaw *r = findRick(code);

    if (r == NULL) {
        printf("\n  [ERROR] Rickshaw not found!\n");
        pauseScreen();
        return;
    }

    clearScreen();
    title("RICKSHAW GPS TRACKING");

    printf("  Rickshaw ID : %s\n", r->code);
    printf("  Owner       : %s\n", r->owner);
    printf("  Driver      : %s\n", r->driver);
    printf("  Home Zone   : %s\n",
           zoneName(r->homeZone));

    printf("  Status      : %s\n",
           r->active ? "ACTIVE" : "SUSPENDED");

    printf("\n");
    line();

    printf("  GPS Module  : ESP32 + NEO-6M\n");
    printf("  Serial Port : COM7\n");
    printf("  Baud Rate   : 115200\n");
    printf("  Assigned ID : %s\n",
           r->esp32DeviceId[0] ? r->esp32DeviceId : "NOT ASSIGNED");

    if (!r->esp32DeviceId[0]) {
        printf("\n  [DENIED] This rickshaw has no assigned ESP32.\n");
        printf("  Admin must use option 17 to bind its hardware device.\n");
        pauseScreen();
        return;
    }

    printf("\n  ARMS will verify the connected hardware automatically.\n");
    printf("  A different ESP32 will be rejected.\n\n");

    if (!trackRickshaw(r->code))
        pauseScreen();
}

/* ========================================
   MAIN PROGRAM
   ======================================== */

int main(void) {
    signal(SIGINT, handleCtrlC);

    loadDB();

    for (;;) {
        clearScreen();
        applyLateFines();

        title(
            "AUTO RICKSHAW MANAGEMENT SYSTEM - BANGLADESH"
        );

        char t[32];
        fmtTime(nowT(), t);

        printf("  System date: %s\n\n", t);

        printf("  1. Admin panel (Government)\n");
        printf("  2. Rickshaw portal (Owner / Driver)\n");
        printf("  3. Charging station terminal\n");
        printf("  4. Warden / enforcement checkpoint\n");
        printf("  5. Local authority staff panel\n");
        printf("  6. AI Assistant (Llama / Ollama)\n");
        printf("  7. Track Rickshaw (Live GPS)\n");
        printf("  0. Exit\n");

        int c = readInt("  Choice: ");

        switch (c) {
            case 1:
                adminMenu();
                break;

            case 2:
                portalMenu();
                break;

            case 3:
                stationMenu();
                break;

            case 4:
                wardenCheckpoint();
                break;

            case 5:
                unionMenu();
                break;

            case 6:
                aiMenu();
                break;

            case 7:
                trackingMenu();
                break;

            case 0:
                saveDB();
                printf("  Goodbye!\n");
                return 0;

            default:
                printf("  Invalid choice.\n");
                pauseScreen();
                break;
        }
    }

    return 0;
}
