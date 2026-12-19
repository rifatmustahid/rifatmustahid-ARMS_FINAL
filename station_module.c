#include "arms_core.h"
#include "station_module.h"

void stationMenu(void) {
    clearScreen();
    title("GOVERNMENT CHARGING STATION TERMINAL  (0 = Previous step)");
    if (!db.nStations) { printf("  No charging stations configured.\n"); pauseScreen(); return; }
    printf("  Select station:\n");
    for (int i = 0; i < db.nStations; i++)
        printf("    %d. %s (%s)\n", db.stations[i].id, db.stations[i].name, zoneName(db.stations[i].zone));
    int sid = readInt("  Station id (0 = back): ");
    if (sid <= 0 || sid > db.nStations) return;

    for (;;) {
        clearScreen();
        applyLateFines();
        title("CHARGING TERMINAL");
        printf("  Station: %s (%s)   |   Rate: %.2f BDT / kWh\n\n",
               db.stations[sid - 1].name, zoneName(db.stations[sid - 1].zone), db.ratePerKwh);
        char c[32];
        readLine("  Scan / enter Rickshaw ID (or 0 to go back): ", c, sizeof c);
        if (!c[0] || isBack(c)) return;
        Rickshaw *r = findRick(c);
        if (!r) {
            printf("  [DENIED] Unregistered ID '%s'. Cannot connect power.\n", c);
            pauseScreen();
            continue;
        }
        if (!r->active) {
            printf("  [DENIED] %s is SUSPENDED by Government.\n", r->code);
            pauseScreen();
            continue;
        }
        if (!licenseValid(r)) {
            printf("  [DENIED] %s license is EXPIRED. Renew license first.\n", r->code);
            pauseScreen();
            continue;
        }
        if (hasOverdueBill(r->id)) {
            printf("  [DENIED] %s has an OVERDUE monthly bill. Pay bill first.\n", r->code);
            pauseScreen();
            continue;
        }
        double kwh = readDouble("  Approved! Units to charge (kWh, 0 = cancel): ");
        if (kwh <= 0) continue;
        if (db.nSess >= MAX_SESS) { printf("  Session log full.\n"); pauseScreen(); continue; }
        double cost = kwh * db.ratePerKwh;
        Session *s = &db.sess[db.nSess];
        memset(s, 0, sizeof *s);
        s->id = db.nSess + 1;
        s->rick = r->id; s->station = sid; s->month = curMonth();
        s->kwh = kwh; s->cost = cost; s->t = nowT();
        db.nSess++;
        saveDB();
        printf("  Charged %.1f kWh to %s. Cost %.2f BDT added to %d bill.\n",
               kwh, r->code, cost, s->month);
        pauseScreen();
    }
}
