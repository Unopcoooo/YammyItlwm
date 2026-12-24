#pragma once
/* A personal hotspot is identified by its own vendor data. Never infer
 * it from the SSID, a random BSSID alone, or a slow beacon alone. */
static inline int
itl_personal_hotspot(const unsigned char *ies, unsigned n, unsigned interval,
    unsigned first)
{
    int found = 0;
    if (!ies || !n || n > 4096 || (first & 1)) return 0;
    while (n) {
        if (n < 2 || ies[1] > n - 2) return 0;
        unsigned size = 2u + ies[1];
        if (ies[0] == 221 && size >= 6 && ies[2] == 0 &&
            ies[3] == 0x17 && ies[4] == 0xf2 &&
            (ies[5] == 6 || ((first & 2) && interval >= 200)))
            found = 1;
        n -= size;
        ies += size;
    }
    return found;
}
/* Instant Hotspot STA capability, low power hotspot mode off. */
static const unsigned char itl_hotspot_sta[] =
    {221,11,0,0x17,0xf2,0x0b,0,1,4,1,0,0,0};
