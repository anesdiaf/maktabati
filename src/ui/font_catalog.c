#include "ui/font_catalog.h"

#include <string.h>

static const mkt_font_entry g_catalog[] = {
    /* English - sans-serif (variable) */
    { "Figtree", 0, "https://raw.githubusercontent.com/google/fonts/main/ofl/figtree/Figtree%5Bwght%5D.ttf", "Figtree[wght].ttf" },
    { "Geist", 0, "https://raw.githubusercontent.com/google/fonts/main/ofl/geist/Geist%5Bwght%5D.ttf", "Geist[wght].ttf" },
    { "IBM Plex Sans", 0, "https://raw.githubusercontent.com/google/fonts/main/ofl/ibmplexsans/IBMPlexSans%5Bwdth%2Cwght%5D.ttf", "IBMPlexSans[wdth,wght].ttf" },
    { "Inter", 0, "https://raw.githubusercontent.com/google/fonts/main/ofl/inter/Inter%5Bopsz%2Cwght%5D.ttf", "Inter[opsz,wght].ttf" },
    { "Montserrat", 0, "https://raw.githubusercontent.com/google/fonts/main/ofl/montserrat/Montserrat%5Bwght%5D.ttf", "Montserrat[wght].ttf" },
    { "Noto Sans", 0, "https://raw.githubusercontent.com/google/fonts/main/ofl/notosans/NotoSans%5Bwdth%2Cwght%5D.ttf", "NotoSans[wdth,wght].ttf" },
    { "Quicksand", 0, "https://raw.githubusercontent.com/google/fonts/main/ofl/quicksand/Quicksand%5Bwght%5D.ttf", "Quicksand[wght].ttf" },
    { "Roboto", 0, "https://raw.githubusercontent.com/google/fonts/main/ofl/roboto/Roboto%5Bwdth%2Cwght%5D.ttf", "Roboto[wdth,wght].ttf" },
    { "Roboto Mono", 0, "https://raw.githubusercontent.com/google/fonts/main/ofl/robotomono/RobotoMono%5Bwght%5D.ttf", "RobotoMono[wght].ttf" },
    /* English - sans-serif (static) */
    { "Fira Sans", 0, "https://raw.githubusercontent.com/google/fonts/main/ofl/firasans/FiraSans-Regular.ttf", "FiraSans-Regular.ttf" },
    { "Lato", 0, "https://raw.githubusercontent.com/google/fonts/main/ofl/lato/Lato-Regular.ttf", "Lato-Regular.ttf" },
    { "Poppins", 0, "https://raw.githubusercontent.com/google/fonts/main/ofl/poppins/Poppins-Regular.ttf", "Poppins-Regular.ttf" },
    /* English - serif (variable) */
    { "Playfair Display", 0, "https://raw.githubusercontent.com/google/fonts/main/ofl/playfairdisplay/PlayfairDisplay%5Bwght%5D.ttf", "PlayfairDisplay[wght].ttf" },
    { "Yrsa", 0, "https://raw.githubusercontent.com/google/fonts/main/ofl/yrsa/Yrsa%5Bwght%5D.ttf", "Yrsa[wght].ttf" },
    /* English - serif (static) */
    { "Crimson Text", 0, "https://raw.githubusercontent.com/google/fonts/main/ofl/crimsontext/CrimsonText-Regular.ttf", "CrimsonText-Regular.ttf" },
    { "Cutive Mono", 0, "https://raw.githubusercontent.com/google/fonts/main/ofl/cutivemono/CutiveMono-Regular.ttf", "CutiveMono-Regular.ttf" },
    { "DM Serif Display", 0, "https://raw.githubusercontent.com/google/fonts/main/ofl/dmserifdisplay/DMSerifDisplay-Regular.ttf", "DMSerifDisplay-Regular.ttf" },
    { "Fauna One", 0, "https://raw.githubusercontent.com/google/fonts/main/ofl/faunaone/FaunaOne-Regular.ttf", "FaunaOne-Regular.ttf" },
    { "Pridi", 0, "https://raw.githubusercontent.com/google/fonts/main/ofl/pridi/Pridi-Regular.ttf", "Pridi-Regular.ttf" },
    { "Scope One", 0, "https://raw.githubusercontent.com/google/fonts/main/ofl/scopeone/ScopeOne-Regular.ttf", "ScopeOne-Regular.ttf" },
    /* Arabic - variable */
    { "Baloo Bhaijaan 2", 1, "https://raw.githubusercontent.com/google/fonts/main/ofl/baloobhaijaan2/BalooBhaijaan2%5Bwght%5D.ttf", "BalooBhaijaan2[wght].ttf" },
    { "Google Sans", 1, "https://raw.githubusercontent.com/google/fonts/main/ofl/googlesans/GoogleSans%5BGRAD%2Copsz%2Cwght%5D.ttf", "GoogleSans[GRAD,opsz,wght].ttf" },
    { "Handjet", 1, "https://raw.githubusercontent.com/google/fonts/main/ofl/handjet/Handjet%5BELGR%2CELSH%2Cwght%5D.ttf", "Handjet[ELGR,ELSH,wght].ttf" },
    { "Noto Sans Arabic", 1, "https://raw.githubusercontent.com/google/fonts/main/ofl/notosansarabic/NotoSansArabic%5Bwdth%2Cwght%5D.ttf", "NotoSansArabic[wdth,wght].ttf" },
    { "Reem Kufi Fun", 1, "https://raw.githubusercontent.com/google/fonts/main/ofl/reemkufifun/ReemKufiFun%5Bwght%5D.ttf", "ReemKufiFun[wght].ttf" },
    { "Vazirmatn", 1, "https://raw.githubusercontent.com/google/fonts/main/ofl/vazirmatn/Vazirmatn%5Bwght%5D.ttf", "Vazirmatn[wght].ttf" },
    /* Arabic - static */
    { "Amiri", 1, "https://raw.githubusercontent.com/google/fonts/main/ofl/amiri/Amiri-Regular.ttf", "Amiri-Regular.ttf" },
    { "Harmattan", 1, "https://raw.githubusercontent.com/google/fonts/main/ofl/harmattan/Harmattan-Regular.ttf", "Harmattan-Regular.ttf" },
    { "Lateef", 1, "https://raw.githubusercontent.com/google/fonts/main/ofl/lateef/Lateef-Regular.ttf", "Lateef-Regular.ttf" },
    { "Qahiri", 1, "https://raw.githubusercontent.com/google/fonts/main/ofl/qahiri/Qahiri-Regular.ttf", "Qahiri-Regular.ttf" },
};

#define CATALOG_COUNT (sizeof g_catalog / sizeof g_catalog[0])

size_t mkt_font_catalog_count(void) { return CATALOG_COUNT; }

const mkt_font_entry *mkt_font_catalog_at(size_t index) {
    if (index >= CATALOG_COUNT) return NULL;
    return &g_catalog[index];
}

const mkt_font_entry *mkt_font_catalog_find(const char *family) {
    if (!family) return NULL;
    for (size_t i = 0; i < CATALOG_COUNT; i++) {
        if (strcmp(g_catalog[i].family, family) == 0) return &g_catalog[i];
    }
    return NULL;
}

size_t mkt_font_catalog_count_lang(int language) {
    size_t n = 0;
    for (size_t i = 0; i < CATALOG_COUNT; i++) {
        if (g_catalog[i].language == language) n++;
    }
    return n;
}