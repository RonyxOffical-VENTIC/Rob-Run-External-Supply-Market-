#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include "rr_bypass.h"

int main(int argc, char* argv[])
{
    int mode = RR_MODE_PATCH;
    if (argc > 1 && strcmp(argv[1], "--scan") == 0)
        mode = RR_MODE_SCAN;

    printf("ROB RUN - lokaler EAC-Flag-Bypass\n");
    printf("Modus: %s\n\n", mode == RR_MODE_SCAN ? "nur scannen" : "patchen");

    RR_RESULT res;
    int ok = rr_bypass_run(mode, &res);
    if (!ok) {
        printf("\nErgebnis: Treiber oder Prozess nicht erreichbar.\n");
        return 1;
    }

    printf("\nRegionen: %d  Kandidaten: %d  gepatcht: %d\n",
           res.regions, res.candidates, res.patched);
    if (res.candidates == 0) {
        printf("Kein EosGlobalModel gefunden. TypeInfo-RVA oder Build pruefen.\n");
        return 1;
    }
    if (mode == RR_MODE_SCAN || res.patched == 0) {
        printf("Keine Aenderung geschrieben.\n");
        return 1;
    }
    printf("Fertig.\n");
    return 0;
}
