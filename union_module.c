#include "arms_core.h"
#include "union_module.h"

static int staffCanSeeRickshaw(const StaffAccount *staff, const Rickshaw *rickshaw) {
    return rickshaw && staffCanAccessZone(staff, rickshaw->homeZone);
}

static void authorityListMembers(const StaffAccount *staff) {
    clearScreen();
    title("RICKSHAWS IN ASSIGNED JURISDICTION");
    printf("  %-8s %-16s %-16s %-14s %-16s %s\n",
           "ID", "Owner", "Driver", "Driver NID", "Home Zone", "Status");
    line();
    int count = 0;
    for (int i = 0; i < db.nRick; i++) {
        Rickshaw *rickshaw = &db.rick[i];
        if (!staffCanSeeRickshaw(staff, rickshaw)) continue;
        printf("  %-8s %-16s %-16s %-14s %-16s %s\n",
               rickshaw->code, rickshaw->owner, rickshaw->driver,
               rickshaw->driverNid, zoneName(rickshaw->homeZone),
               !rickshaw->active ? "SUSPENDED" :
               (licenseValid(rickshaw) ? "ACTIVE" : "EXPIRED"));
        printf("           ESP32: %s\n",
               rickshaw->esp32DeviceId[0] ?
               rickshaw->esp32DeviceId : "NOT ASSIGNED");
        count++;
    }
    line();
    printf("  Total visible rickshaws: %d\n", count);
    pauseScreen();
}

static void authorityRenewLicense(const StaffAccount *staff) {
    if (staff->role != ROLE_AUTHORITY_ADMIN) {
        printf("  Only an Authority Administrator can renew licenses.\n");
        pauseScreen();
        return;
    }
    clearScreen();
    title("RENEW RICKSHAW LICENSE  (0 = Previous step)");
    char code[32];
    readLine("  Rickshaw ID (0 = back): ", code, sizeof(code));
    if (!code[0] || isBack(code)) return;
    Rickshaw *rickshaw = findRick(code);
    if (!staffCanSeeRickshaw(staff, rickshaw)) {
        printf("  Rickshaw is missing or outside your jurisdiction.\n");
        pauseScreen();
        return;
    }
    int years = readInt("  Renew for how many years (1-5, 0 = back): ");
    if (years == 0) return;
    if (years < 1) years = 1;
    if (years > 5) years = 5;
    time_t base = rickshaw->licenseExpiry > nowT() ?
                  rickshaw->licenseExpiry : nowT();
    rickshaw->licenseExpiry = base + (time_t)years * 365 * 86400;
    db.licenseRevenue += db.licenseFee * years;
    saveDB();
    printf("  License renewed. Fee collected: %.2f BDT\n",
           db.licenseFee * years);
    pauseScreen();
}

static void authorityReviewPermissions(const StaffAccount *staff) {
    clearScreen();
    title("ZONE PERMITS IN ASSIGNED JURISDICTION");
    listPermissionsForStaff(staff, 0);
    if (!staffCanApprovePermits(staff)) {
        printf("\n  Your role has read-only permit access.\n");
        pauseScreen();
        return;
    }
    int id = readInt("\n  Permit request number to review (0 = back): ");
    if (id <= 0 || id > db.nPerm) return;
    Permission *permission = &db.perm[id - 1];
    if (!staffCanAccessZone(staff, permission->zone)) {
        printf("  Permit is outside your jurisdiction.\n");
        pauseScreen();
        return;
    }

    if (permission->status == PERMIT_PENDING) {
        int decision = readInt("  1 = Approve, 2 = Reject, 0 = back: ");
        if (decision == 1) {
            permission->status = PERMIT_APPROVED;
            permission->approvedAt = nowT();
            permission->validFrom = permission->approvedAt;
            permission->validUntil = permission->approvedAt +
                                     (time_t)permission->hours * 3600;
            permission->reviewedByStaffId = staff->id;
            printf("  Permit approved for %d hours.\n", permission->hours);
        } else if (decision == 2) {
            permission->status = PERMIT_REJECTED;
            permission->reviewedByStaffId = staff->id;
            printf("  Permit rejected.\n");
        } else {
            return;
        }
    } else if (permission->status == PERMIT_APPROVED &&
               permission->validUntil >= nowT()) {
        int revoke = readInt("  Revoke this active permit? (1 = Yes, 0 = No): ");
        if (revoke != 1) return;
        permission->status = PERMIT_REVOKED;
        permission->revokedAt = nowT();
        permission->reviewedByStaffId = staff->id;
        printf("  Permit revoked.\n");
    } else {
        printf("  This permit has already been processed or expired.\n");
        pauseScreen();
        return;
    }
    saveDB();
    pauseScreen();
}

static void authorityWelfareFund(const StaffAccount *staff) {
    if (staff->role != ROLE_AUTHORITY_ADMIN) {
        printf("  Only an Authority Administrator can change the welfare fund.\n");
        pauseScreen();
        return;
    }
    LocalAuthority *authority = authorityById(staff->authorityId);
    if (!authority) return;
    for (;;) {
        clearScreen();
        title("LOCAL WELFARE & ACCIDENT RELIEF FUND");
        printf("  Authority: %s\n", authority->name);
        printf("  Current reserve: %.2f BDT\n", authority->fundBalance);
        line();
        printf("  1. Collect monthly subscription (200 BDT)\n");
        printf("  2. Disburse accident / medical relief\n");
        printf("  3. View this authority's transaction ledger\n");
        printf("  0. <- Previous step\n");
        int choice = readInt("  Choice: ");
        if (choice == 0) return;

        if (choice == 1 || choice == 2) {
            char code[32];
            readLine("  Rickshaw ID (0 = back): ", code, sizeof(code));
            if (!code[0] || isBack(code)) continue;
            Rickshaw *rickshaw = findRick(code);
            if (!staffCanSeeRickshaw(staff, rickshaw)) {
                printf("  Rickshaw is missing or outside your jurisdiction.\n");
                pauseScreen();
                continue;
            }
            if (db.nUnionTx >= MAX_UNION_TX) {
                printf("  Welfare ledger is full.\n");
                pauseScreen();
                continue;
            }

            if (choice == 1) {
                UnionTx *transaction = &db.unionTx[db.nUnionTx++];
                memset(transaction, 0, sizeof(*transaction));
                transaction->id = db.nUnionTx;
                transaction->rick = rickshaw->id;
                transaction->type = 1;
                transaction->authorityId = authority->id;
                transaction->amount = 200.0;
                snprintf(transaction->note, sizeof(transaction->note),
                         "Monthly welfare fee (%s)", rickshaw->driver);
                transaction->t = nowT();
                authority->fundBalance += transaction->amount;
                saveDB();
                printf("  Collected %.2f BDT. New balance: %.2f BDT\n",
                       transaction->amount, authority->fundBalance);
            } else {
                double amount = readDouble("  Relief amount in BDT (0 = cancel): ");
                if (amount <= 0.0) continue;
                if (amount > authority->fundBalance) {
                    printf("  Insufficient fund balance.\n");
                    pauseScreen();
                    continue;
                }
                char reason[60];
                readLine("  Relief purpose: ", reason, sizeof(reason));
                UnionTx *transaction = &db.unionTx[db.nUnionTx++];
                memset(transaction, 0, sizeof(*transaction));
                transaction->id = db.nUnionTx;
                transaction->rick = rickshaw->id;
                transaction->type = 2;
                transaction->authorityId = authority->id;
                transaction->amount = amount;
                snprintf(transaction->note, sizeof(transaction->note), "%s",
                         reason[0] ? reason : "Emergency aid");
                transaction->t = nowT();
                authority->fundBalance -= amount;
                saveDB();
                printf("  Disbursed %.2f BDT. New balance: %.2f BDT\n",
                       amount, authority->fundBalance);
            }
            pauseScreen();
        } else if (choice == 3) {
            clearScreen();
            title("WELFARE FUND TRANSACTION LEDGER");
            int count = 0;
            for (int i = 0; i < db.nUnionTx; i++) {
                UnionTx *transaction = &db.unionTx[i];
                if (transaction->authorityId != authority->id) continue;
                Rickshaw *rickshaw = rickById(transaction->rick);
                char timestamp[32];
                fmtTime(transaction->t, timestamp);
                printf("  #%d | %s | %s | %.2f BDT | %s | %s\n",
                       transaction->id, rickshaw ? rickshaw->code : "?",
                       transaction->type == 1 ? "DEPOSIT" : "RELIEF",
                       transaction->amount, timestamp, transaction->note);
                count++;
            }
            if (!count) printf("  (No transactions for this authority)\n");
            pauseScreen();
        }
    }
}

static void authorityComplaints(const StaffAccount *staff) {
    for (;;) {
        clearScreen();
        title("PASSENGER COMPLAINTS DESK");
        printf("  1. Log passenger complaint\n");
        printf("  2. View and resolve complaints\n");
        printf("  3. View reference fare chart\n");
        printf("  0. <- Previous step\n");
        int choice = readInt("  Choice: ");
        if (choice == 0) return;
        if (choice == 1) {
            if (staff->role == ROLE_AUDITOR) {
                printf("  Auditor access is read-only.\n");
                pauseScreen();
                continue;
            }
            char code[32];
            readLine("  Accused Rickshaw ID (0 = back): ", code, sizeof(code));
            if (!code[0] || isBack(code)) continue;
            Rickshaw *rickshaw = findRick(code);
            if (!staffCanSeeRickshaw(staff, rickshaw)) {
                printf("  Rickshaw is missing or outside your jurisdiction.\n");
                pauseScreen();
                continue;
            }
            if (db.nComplaints >= MAX_COMPLAINTS) {
                printf("  Complaint log is full.\n");
                pauseScreen();
                continue;
            }
            Complaint *complaint = &db.complaints[db.nComplaints];
            memset(complaint, 0, sizeof(*complaint));
            complaint->id = db.nComplaints + 1;
            complaint->rick = rickshaw->id;
            complaint->authorityId = staff->authorityId;
            readLine("  Passenger phone or name: ", complaint->passenger,
                     sizeof(complaint->passenger));
            readLine("  Complaint details: ", complaint->issue,
                     sizeof(complaint->issue));
            if (!complaint->issue[0]) continue;
            complaint->t = nowT();
            db.nComplaints++;
            saveDB();
            printf("  Complaint #%d recorded.\n", complaint->id);
            pauseScreen();
        } else if (choice == 2) {
            clearScreen();
            title("COMPLAINTS IN ASSIGNED AUTHORITY");
            int count = 0;
            for (int i = 0; i < db.nComplaints; i++) {
                Complaint *complaint = &db.complaints[i];
                if (complaint->authorityId != staff->authorityId) continue;
                Rickshaw *rickshaw = rickById(complaint->rick);
                printf("  #%d | %s | %s | %s\n", complaint->id,
                       rickshaw ? rickshaw->code : "?",
                       complaint->resolved ? "RESOLVED" : "OPEN",
                       complaint->issue);
                count++;
            }
            if (!count) {
                printf("  (No complaints in this authority)\n");
                pauseScreen();
                continue;
            }
            if (staff->role == ROLE_AUDITOR) {
                pauseScreen();
                continue;
            }
            int id = readInt("  Complaint number to resolve (0 = back): ");
            if (id > 0 && id <= db.nComplaints &&
                db.complaints[id - 1].authorityId == staff->authorityId) {
                db.complaints[id - 1].resolved = 1;
                saveDB();
                printf("  Complaint marked resolved.\n");
                pauseScreen();
            }
        } else if (choice == 3) {
            clearScreen();
            title("REFERENCE FARE CHART");
            printf("  Minimum flag-down (up to 1.5 km)       20.00 BDT\n");
            printf("  Same operating zone (1.5-3.0 km)      30.00 BDT\n");
            printf("  Adjacent zone with permit              50.00 BDT\n");
            printf("  Reserve / hourly charter               120.00 BDT\n");
            printf("\n  Administrators should replace this prototype chart with local policy.\n");
            pauseScreen();
        }
    }
}

void unionMenu(void) {
    char username[32], password[40];
    clearScreen();
    title("LOCAL AUTHORITY STAFF LOGIN  (0 = Previous step)");
    readLine("  Username (0 = back): ", username, sizeof(username));
    if (!username[0] || isBack(username)) return;
    readPassword("  Password (0 = back): ", password, sizeof(password));
    if (!password[0] || isBack(password)) return;
    StaffAccount *staff = authenticateStaff(username, password);
    if (!staff || staff->role == ROLE_WARDEN) {
        printf("  Invalid local-authority staff credentials.\n");
        pauseScreen();
        return;
    }

    for (;;) {
        clearScreen();
        title("LOCAL AUTHORITY CONTROL PANEL");
        LocalAuthority *authority = authorityById(staff->authorityId);
        printf("  %s | %s\n", staff->fullName, staffRoleName(staff->role));
        printf("  Jurisdiction: %s", authorityName(staff->authorityId));
        if (staff->wardId) printf(" / %s", wardName(staff->wardId));
        printf("\n");
        if (authority) printf("  Welfare fund: %.2f BDT\n", authority->fundBalance);
        line();
        printf("  1. View rickshaws in jurisdiction\n");
        printf("  2. Renew rickshaw license\n");
        printf("  3. Review and manage zone permits\n");
        printf("  4. Welfare and accident relief fund\n");
        printf("  5. Passenger complaints desk\n");
        printf("  0. <- Logout\n");
        int choice = readInt("  Choice: ");
        switch (choice) {
            case 1: authorityListMembers(staff); break;
            case 2: authorityRenewLicense(staff); break;
            case 3: authorityReviewPermissions(staff); break;
            case 4: authorityWelfareFund(staff); break;
            case 5: authorityComplaints(staff); break;
            case 0: return;
            default: printf("  Invalid choice.\n"); pauseScreen();
        }
    }
}
