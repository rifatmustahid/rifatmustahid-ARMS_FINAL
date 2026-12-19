
#include "arms_core.h"
#include "portal_module.h"

/* ========================================
   RICKSHAW DIGITAL PROFILE
   ======================================== */

static void portalStatus(const Rickshaw *r) {
    clearScreen();

    char exp[32];
    fmtTime(r->licenseExpiry, exp);

    double fineAmt = 0;
    int nf = countUnpaidFines(r->id, &fineAmt);

    title("RICKSHAW DIGITAL PROFILE");

    printf("  ID          : %s\n", r->code);
    printf("  ESP32       : %s\n",
           r->esp32DeviceId[0] ? r->esp32DeviceId : "NOT ASSIGNED");
    printf("  Owner       : %s (NID: %s, Phone: %s)\n",
           r->owner, r->ownerNid, r->phone);
    printf("  Driver      : %s (NID: %s)\n",
           r->driver, r->driverNid);
    printf("  Home Zone   : %s\n",
           zoneName(r->homeZone));
    printf("  Account     : %s\n",
           r->active ? "ACTIVE" : "SUSPENDED");
    printf("  License     : %s (until %s)\n",
           licenseValid(r) ? "VALID" : "EXPIRED",
           exp);
    printf("  Overdue bill: %s\n",
           hasOverdueBill(r->id)
           ? "YES (charging blocked)" : "No");
    printf("  Unpaid fines: %d (%.2f BDT)\n",
           nf, fineAmt);

    pauseScreen();
}

/* ========================================
   REQUEST ZONE PERMISSION
   ======================================== */

static void portalRequestPermission(const Rickshaw *r) {
    clearScreen();
    title("REQUEST PERMISSION FOR ANOTHER ZONE");

    int z = pickZone(
        "  Target zone id (0 = back): "
    );

    if (z == 0) return;

    if (z == r->homeZone) {
        printf("  That is already your home zone.\n");
        pauseScreen();
        return;
    }

    for (int i = 0; i < db.nPerm; i++) {
        Permission *existing = &db.perm[i];
        if (existing->rick == r->id && existing->zone == z &&
            (existing->status == PERMIT_PENDING ||
             (existing->status == PERMIT_APPROVED &&
              existing->validUntil >= nowT() && existing->revokedAt == 0))) {
            printf("  A pending or active permit already covers this zone.\n");
            pauseScreen();
            return;
        }
    }

    int h = readInt(
        "  Duration in hours (1-48, 0 = back): "
    );

    if (h == 0) return;
    if (h < 1) h = 1;
    if (h > 48) h = 48;

    char reason[80];

    readLine(
        "  Reason (e.g. passenger drop-off, medical): ",
        reason,
        sizeof(reason)
    );

    if (db.nPerm >= MAX_PERM) {
        printf("  Request log full.\n");
        pauseScreen();
        return;
    }

    Permission *p = &db.perm[db.nPerm];

    memset(p, 0, sizeof(*p));

    p->id = db.nPerm + 1;
    p->rick = r->id;
    p->zone = z;
    p->permitType = PERMIT_TEMPORARY;
    p->hours = h;
    p->status = PERMIT_PENDING;

    snprintf(p->reason, sizeof(p->reason), "%s", reason);

    p->requestedAt = nowT();

    db.nPerm++;
    saveDB();

    printf(
        "  Request #%d submitted. "
        "The target zone's Permit Officer will review it.\n",
        p->id
    );

    pauseScreen();
}

/* ========================================
   VIEW ZONE PERMISSIONS
   ======================================== */

static void portalMyPermissions(const Rickshaw *r) {
    clearScreen();
    title("MY ZONE PERMISSIONS");

    listPermissions(r->id, 0);

    pauseScreen();
}

/* ========================================
   PAY MONTHLY BILLS
   ======================================== */

static void portalPayBill(const Rickshaw *r) {
    clearScreen();
    title("MY MONTHLY BILLS");

    int any = 0;

    for (int i = 0; i < db.nBills; i++) {
        if (db.bills[i].rick == r->id) {
            printBill(&db.bills[i]);
            any = 1;
        }
    }

    if (!any) {
        printf("  (no bills yet)\n");
        pauseScreen();
        return;
    }

    int id = readInt(
        "\n  Enter Bill # to pay (0 = back): "
    );

    if (id <= 0 || id > db.nBills)
        return;

    Bill *b = &db.bills[id - 1];

    if (b->rick != r->id) {
        printf("  Not your bill.\n");
        pauseScreen();
        return;
    }

    if (b->paid) {
        printf("  Already paid.\n");
        pauseScreen();
        return;
    }

    b->paid = 1;
    b->paidAt = nowT();

    db.billRevenue += b->amount;

    saveDB();

    printf(
        "  Bill #%d paid (%.2f BDT).\n",
        b->id, b->amount
    );

    pauseScreen();
}

/* ========================================
   PAY FINES
   ======================================== */

static void portalPayFine(const Rickshaw *r) {
    clearScreen();
    title("MY FINES");

    int any = 0;

    for (int i = 0; i < db.nFines; i++) {
        if (db.fines[i].rick == r->id) {
            printFine(&db.fines[i]);
            any = 1;
        }
    }

    if (!any) {
        printf("  (no fines)\n");
        pauseScreen();
        return;
    }

    int id = readInt(
        "\n  Enter Fine # to pay (0 = back): "
    );

    if (id <= 0 || id > db.nFines)
        return;

    Fine *f = &db.fines[id - 1];

    if (f->rick != r->id) {
        printf("  Not your fine.\n");
        pauseScreen();
        return;
    }

    if (f->paid) {
        printf("  Already paid.\n");
        pauseScreen();
        return;
    }

    f->paid = 1;
    f->paidAt = nowT();

    db.fineRevenue += f->amount;

    saveDB();

    printf(
        "  Fine #%d paid (%.2f BDT).\n",
        f->id, f->amount
    );

    pauseScreen();
}

/* ========================================
   CHARGING HISTORY
   ======================================== */

static void portalHistory(const Rickshaw *r) {
    clearScreen();
    title("MY CHARGING HISTORY");

    int any = 0;

    for (int i = 0; i < db.nSess; i++) {
        Session *s = &db.sess[i];

        if (s->rick != r->id)
            continue;

        char t[32];
        fmtTime(s->t, t);

        printf(
            "  #%d | %s | %-22s | "
            "%5.1f kWh | %7.2f BDT\n",
            s->id,
            t,
            stationName(s->station),
            s->kwh,
            s->cost
        );

        any = 1;
    }

    if (!any)
        printf("  (no charging sessions yet)\n");

    pauseScreen();
}

/* ========================================
   MAIN RICKSHAW PORTAL
   ======================================== */

void portalMenu(void) {
    clearScreen();
    title("RICKSHAW PORTAL LOGIN");

    char c[32];
    char pin[16];
    char hashedPin[33];

    readLine(
        "  Rickshaw ID (e.g. AR-0001, 0 = back): ",
        c,
        sizeof(c)
    );

    if (!c[0] || isBack(c))
        return;

    Rickshaw *r = findRick(c);

    readPassword(
        "  PIN (0 = back): ",
        pin,
        sizeof(pin)
    );

    if (isBack(pin))
        return;

    md5Hash(pin, hashedPin);

    if (!r || strcmp(r->pin, hashedPin) != 0) {
        printf("  Invalid ID or PIN.\n");
        pauseScreen();
        return;
    }

    for (;;) {
        clearScreen();
        applyLateFines();

        title("RICKSHAW PORTAL (Owner / Driver)");

        printf(
            "  Logged in as %s (%s - %s)\n\n",
            r->code,
            r->owner,
            zoneName(r->homeZone)
        );

        printf("  1. My status & digital profile\n");
        printf("  2. Request permission for another zone\n");
        printf("  3. My permission requests\n");
        printf("  4. View & pay monthly bills\n");
        printf("  5. View & pay fines\n");
        printf("  6. Charging history\n");
        printf("  0. <- Logout (Previous step)\n");

        int ch = readInt("  Choice: ");

        switch (ch) {
            case 1:
                portalStatus(r);
                break;

            case 2:
                portalRequestPermission(r);
                break;

            case 3:
                portalMyPermissions(r);
                break;

            case 4:
                portalPayBill(r);
                break;

            case 5:
                portalPayFine(r);
                break;

            case 6:
                portalHistory(r);
                break;

            case 0:
                return;

            default:
                printf("  Invalid choice.\n");
                pauseScreen();
                break;
        }
    }
}
