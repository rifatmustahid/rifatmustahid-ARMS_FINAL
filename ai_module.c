#include "arms_core.h"
#include "ai_module.h"

/* Cleans text so quotes/newlines do not break the JSON sent to Ollama */


static void sanitizeJson(const char *src, char *dst, size_t maxLen) {
    size_t j = 0;
    for (size_t i = 0; src[i] != '\0' && j + 2 < maxLen; i++) {
        char c = src[i];
        if (c == '"' || c == '\\') {
            dst[j++] = '\\';
            dst[j++] = c;
        } else if (c == '\n' || c == '\r') {
            dst[j++] = ' ';
        } else if ((unsigned char)c >= 32) {
            dst[j++] = c;
        }
    }
    dst[j] = '\0';
}

static void askOllama(const char *systemContext, const char *userPrompt) {
    char safeCtx[600], safeUser[600], fullPrompt[1600];
    sanitizeJson(systemContext, safeCtx, sizeof(safeCtx));
    sanitizeJson(userPrompt, safeUser, sizeof(safeUser));

    snprintf(fullPrompt, sizeof(fullPrompt),
             "You are the built-in AI assistant for ARMS (Auto Rickshaw Management System in Bangladesh). "
             "Answer clearly and concisely (under 80 words) for a console screen. "
             "Live System Database Summary: %s. User Request: %s",
             safeCtx, safeUser);

    FILE *jf = fopen("ollama_req.json", "w");
    if (!jf) {
        printf("  [Error] Could not create temporary AI request file.\n");
        return;
    }
    fprintf(jf, "{\"model\":\"llama3.2:1b\",\"prompt\":\"%s\",\"stream\":false}", fullPrompt);
    fclose(jf);

    printf("\n  [AI Thinking... Please wait]\n\n");

    FILE *pipe = _popen("curl -s http://localhost:11434/api/generate -d @ollama_req.json", "r");
    if (!pipe) {
        printf("  [Error] Failed to run curl. Make sure Ollama is running.\n");
        remove("ollama_req.json");
        return;
    }

    char response[16384] = {0};
    size_t total = 0, n;
    while ((n = fread(response + total, 1, sizeof(response) - total - 1, pipe)) > 0) {
        total += n;
    }
    _pclose(pipe);
    remove("ollama_req.json");

    char *start = strstr(response, "\"response\":\"");
    if (!start) {
        printf("  [Error] Could not connect to Llama.\n");
        printf("  Make sure Ollama is open and you ran: ollama run llama3.2:1b\n");
        return;
    }
    start += 12;

    printf("  AI Assistant:\n  ");
    for (char *p = start; *p != '\0'; p++) {
        if (*p == '"' && *(p - 1) != '\\') break;
        if (*p == '\\' && *(p + 1) == 'n') {
            printf("\n  ");
            p++;
        } else if (*p == '\\' && *(p + 1) == '"') {
            putchar('"');
            p++;
        } else {
            putchar(*p);
        }
    }
    printf("\n");
}

void aiMenu(void) {
    for (;;) {
        clearScreen();
        title("ARMS AI ASSISTANT (Llama / Ollama)");

        int unpaidFines = 0, unpaidBills = 0;
        for (int i = 0; i < db.nFines; i++) {
            if (!db.fines[i].paid) unpaidFines++;
        }
        for (int i = 0; i < db.nBills; i++) {
            if (!db.bills[i].paid) unpaidBills++;
        }

        char context[600];
        snprintf(context, sizeof(context),
                 "Operating Zones: %d, Local Authorities: %d, Wards: %d, Charging Stations: %d, "
                 "Registered Rickshaws: %d, Total Fines: %d (Unpaid: %d), "
                 "Total Bills: %d (Unpaid: %d), Total Revenue: %.2f BDT, "
                 "Charging Rate: %.2f BDT/kWh, Manual Zone Fine: %.2f BDT, GPS Fine: %.2f BDT",
                 db.nZones, db.nAuthorities, db.nWards, db.nStations,
                 db.nRick, db.nFines, unpaidFines,
                 db.nBills, unpaidBills,
                 db.licenseRevenue + db.billRevenue + db.fineRevenue,
                 db.ratePerKwh, db.zoneFine, db.geofenceFine);

        printf("  1. Ask AI a custom question\n");
        printf("  2. AI System & Revenue Analysis (Live Data)\n");
        printf("  3. AI Guide: Zone Permits, Charging & Fines\n");
        printf("  0. <- Back to Main Menu\n");

        int c = readInt("  Choice: ");
        if (c == 0) return;

        if (c == 1) {
            char q[256];
            readLine("\n  Ask AI (0 = back): ", q, sizeof q);
            if (q[0] && !isBack(q)) {
                askOllama(context, q);
                pauseScreen();
            }
        } else if (c == 2) {
            askOllama(context, "Analyze our current rickshaw numbers, unpaid fines, unpaid bills, and revenue. Give 2 practical recommendations.");
            pauseScreen();
        } else if (c == 3) {
            askOllama(context, "Briefly explain how zone permissions, charging bills, and violation fines work in this system.");
            pauseScreen();
        } else {
            printf("  Invalid choice.\n");
            pauseScreen();
        }
    }
}
