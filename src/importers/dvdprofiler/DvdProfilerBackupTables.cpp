#include "DvdProfilerBackupTables.h"

#include <iterator>

// Where the codes come from: genres, case types, audio, crew roles and event
// types follow the constants of DVD Profiler's public plugin interface;
// localities and ratings follow its Localities.xod. Everything that occurs in a
// real 369-title collection was cross-checked against the XML export of the
// same collection. Currencies and subtitle letters appear in neither source, so
// those two tables only list what the cross-check proved.
namespace xyz::dpb {
namespace {

struct CodeRow {
    int             code;
    const char16_t* name;
};

struct RatingSystemRow {
    int             locality;
    int             system;
    const char16_t* name;
};

struct RatingRow {
    int             locality;
    int             system;
    int             age;
    int             variant;
    const char16_t* name;
};

constexpr CodeRow kGenres[] = {
    {1, u"Accessories"}, {2, u"Action"}, {3, u"Adult"}, {4, u"Animation"},
    {5, u"Classic"}, {6, u"Comedy"}, {7, u"Drama"}, {8, u"Family"},
    {10, u"Horror"}, {11, u"Music"}, {12, u"Science-Fiction"},
    {13, u"Special Interest"}, {14, u"Suspense/Thriller"}, {15, u"Western"},
    {16, u"Adventure"}, {17, u"Romance"}, {18, u"Fantasy"}, {19, u"Anime"},
    {20, u"Documentary"}, {21, u"Musical"}, {22, u"Television"}, {23, u"Sports"},
    {24, u"War"}, {25, u"Martial Arts"}, {26, u"Crime"}, {27, u"Disaster"},
    {28, u"Film Noir"}, {29, u"Children's"},
};

constexpr CodeRow kCaseTypes[] = {
    {1, u"Keep Case"}, {2, u"Snapper"}, {3, u"Jewel Case"}, {4, u"Clamshell"},
    {5, u"Drawer"}, {6, u"Digipak"}, {7, u"Custom"}, {8, u"Slip Case"},
    {9, u"Envelope"}, {10, u"Steelbook"}, {11, u"HD Slim"}, {12, u"ThinPak"},
    {13, u"HD Keep Case"}, {14, u"Digibook"}, {15, u"Box"}, {16, u"Handle"},
};

constexpr CodeRow kAudioContent[] = {
    {1, u"English"}, {2, u"French"}, {3, u"Spanish"}, {4, u"Japanese"},
    {5, u"Mandarin"}, {6, u"Commentary"}, {7, u"Music Only"}, {8, u"Other"},
    {9, u"German"}, {10, u"Italian"}, {11, u"Russian"}, {12, u"Dutch"},
    {13, u"Swedish"}, {14, u"Norwegian"}, {15, u"Danish"}, {16, u"Finnish"},
    {17, u"Portuguese"}, {18, u"Cantonese"}, {19, u"Korean"}, {20, u"Hindi"},
    {21, u"Polish"}, {22, u"Arabic"}, {23, u"Bulgarian"}, {24, u"Czech"},
    {25, u"Greek"}, {26, u"Hebrew"}, {27, u"Hungarian"}, {28, u"Tagalog"},
    {29, u"Romanian"}, {30, u"Icelandic"}, {31, u"Farsi"}, {32, u"Turkish"},
    {33, u"Flemish"}, {35, u"Audio Descriptive"}, {36, u"Special Effects"},
    {39, u"Catalonian"}, {45, u"Swiss German"}, {47, u"Slovak"}, {52, u"Bahasa"},
    {53, u"Thai"},
};

constexpr CodeRow kAudioFormats[] = {
    {1, u"PCM"}, {2, u"MP2"}, {3, u"Dolby Digital"}, {4, u"Dolby Digital EX"},
    {5, u"DTS"}, {6, u"DTS ES"}, {7, u"Dolby Digital Plus"}, {8, u"Dolby TrueHD"},
    {9, u"DTS-HD High Resolution"}, {10, u"DTS-HD Master Audio"},
    {11, u"Dolby Atmos"}, {12, u"DTS-X"}, {13, u"Auro-3D"},
};

constexpr CodeRow kAudioChannels[] = {
    {1, u"Mono"}, {2, u"2-Channel Stereo"}, {3, u"Dolby Surround"}, {4, u"4.0"},
    {5, u"4.1"}, {6, u"5.0"}, {7, u"5.1"}, {8, u"5.1 (Matrixed 6.1)"},
    {9, u"6.1 (Discrete)"}, {10, u"7.1"}, {11, u"3.1"}, {12, u"3.0"}, {13, u"3D"},
};

struct CurrencyRow {
    int             code;
    const char16_t* type;
    const char16_t* description;
};
constexpr CurrencyRow kCurrencies[] = {
    {10, u"EUR", u"Europe (Euro)"},
    {13, u"GBP", u"Great Britain (Pound)"},
    {24, u"NZD", u"New Zealand (Dollar)"},
    {36, u"CHF", u"Switzerland (Franc)"},
    {42, u"USD", u"United States (Dollar)"},
};

struct CreditRow {
    int             type;
    int             subtype;
    const char16_t* typeName;
    const char16_t* subtypeName;
};
constexpr CreditRow kCredits[] = {
    {0, 0, u"Direction", u"Director"},
    {1, 0, u"Writing", u"Original Material By"},
    {1, 1, u"Writing", u"Screenwriter"},
    {1, 2, u"Writing", u"Writer"},
    {1, 3, u"Writing", u"Original Characters By"},
    {1, 4, u"Writing", u"Created By"},
    {1, 5, u"Writing", u"Story By"},
    {1, 6, u"Writing", u"Developed By"},
    {2, 0, u"Production", u"Producer"},
    {2, 1, u"Production", u"Executive Producer"},
    {3, 0, u"Cinematography", u"Cinematographer"},
    {3, 1, u"Cinematography", u"Director of Photography"},
    {4, 0, u"Film Editing", u"Film Editor"},
    {5, 0, u"Music", u"Composer"},
    {5, 1, u"Music", u"Song Writer"},
    {5, 2, u"Music", u"Theme By"},
    {6, 0, u"Sound", u"Sound Editor"},
    {6, 1, u"Sound", u"Sound Re-Recording Mixer"},
    {6, 2, u"Sound", u"Sound Designer"},
    {6, 3, u"Sound", u"Sound"},
    {6, 4, u"Sound", u"Supervising Sound Editor"},
    {6, 5, u"Sound", u"Production Sound Mixer"},
    {7, 0, u"Art", u"Production Designer"},
    {7, 1, u"Art", u"Art Director"},
    {7, 2, u"Art", u"Costume Designer"},
    {7, 3, u"Art", u"Make-up Artist"},
    {7, 4, u"Art", u"Visual Effects"},
    {7, 5, u"Art", u"Make-up Effects"},
    {7, 6, u"Art", u"Creature Design"},
};

// Sorted by letter code, which is also the order of the XML export.
struct SubtitleRow {
    char16_t        letter;
    const char16_t* name;
};
constexpr SubtitleRow kSubtitles[] = {
    {u'0', u"Vietnamese"}, {u'1', u"Serbian"},
    {u'A', u"Arabic"}, {u'B', u"Bulgarian"}, {u'C', u"Chinese"}, {u'D', u"Danish"},
    {u'E', u"English"}, {u'F', u"French"}, {u'G', u"German"}, {u'H', u"Finnish"},
    {u'I', u"Italian"}, {u'J', u"Japanese"}, {u'K', u"Korean"}, {u'L', u"Hindi"},
    {u'M', u"Commentary"}, {u'N', u"Norwegian"}, {u'O', u"Other"},
    {u'P', u"Portuguese"}, {u'Q', u"Lithuanian"}, {u'R', u"Russian"},
    {u'S', u"Spanish"}, {u'T', u"Trivia"}, {u'U', u"Dutch"}, {u'V', u"Slovenian"},
    {u'W', u"Swedish"}, {u'b', u"Bahasa"}, {u'c', u"Croatian"}, {u'e', u"Hebrew"},
    {u'g', u"Greek"}, {u'h', u"Hungarian"}, {u'i', u"Icelandic"},
    {u'k', u"Catalonian"}, {u'l', u"Tagalog"}, {u'm', u"Estonian"},
    {u'n', u"Flemish"}, {u'p', u"Polish"}, {u'q', u"Latvian"}, {u'r', u"Romanian"},
    {u's', u"Slovakian"}, {u't', u"Czech"}, {u'u', u"Turkish"}, {u'w', u"Thai"},
};

constexpr const char16_t* kLocalities[] = {
    u"United States", u"New Zealand", u"Australia", u"Canada", u"United Kingdom", u"Germany",
    u"China", u"Former Soviet Union", u"France", u"Netherlands", u"Spain", u"Sweden", u"Norway",
    u"Italy", u"Denmark", u"Portugal", u"Finland", u"Japan", u"South Korea", u"Canada (Quebec)",
    u"South Africa", u"Hong Kong", u"Switzerland", u"Brazil", u"Israel", u"Mexico", u"Iceland",
    u"Indonesia", u"Taiwan", u"Poland", u"Belgium", u"Turkey", u"Argentina", u"Slovakia",
    u"Hungary", u"Singapore", u"Czech Republic", u"Malaysia", u"Thailand", u"India", u"Austria",
    u"Greece", u"Vietnam", u"Philippines", u"Ireland", u"Estonia", u"Romania", u"Iran",
    u"Russia", u"Chile", u"Colombia", u"Peru",
};

constexpr RatingSystemRow kRatingSystems[] = {
    {0, 0, u"Film"}, {0, 1, u"Television"}, {1, 0, u"Film"}, {2, 0, u"Film"},
    {3, 0, u"Film, Television"}, {3, 1, u"TV (Obsolete)"}, {4, 0, u"Film"},
    {5, 0, u"Film & Television"}, {6, 0, u"Film"}, {7, 0, u"Film"}, {8, 0, u"Film"},
    {9, 0, u"Kijkwijzer"}, {9, 1, u"Videovoorlichtingsysteem"}, {10, 0, u"Hasta el año 2010"},
    {10, 1, u"Desde el año 2010"}, {11, 0, u"Film"}, {12, 0, u"Film"}, {12, 1, u"Film (2015+)"},
    {13, 0, u"Film"}, {14, 0, u"Film"}, {15, 0, u"Film"},
    {16, 0, u"Ikärajat 2001-2011, tarkastetut"}, {16, 1, u"Ikärajat ennen vuotta 2001"},
    {16, 2, u"Ikärajat 2001-2011, tarkastamattomat"}, {16, 3, u"Ikärajat 2012 alkaen"},
    {17, 0, u"Film"}, {18, 0, u"Film"}, {19, 0, u"Film"}, {19, 1, u"Television"},
    {20, 0, u"Film"}, {21, 0, u"Film"}, {22, 0, u"FSK"},
    {22, 1, u"Altersfreigabe SVV/Age limite recommandé ASV"}, {23, 0, u"Film"},
    {24, 0, u"Film"}, {24, 1, u"Television"}, {25, 0, u"Film"}, {26, 0, u"Film"},
    {27, 0, u"Film"}, {28, 0, u"Film & Television"}, {29, 0, u"Film"}, {30, 0, u"Kijkwijzer"},
    {30, 1, u"Videovoorlichtingsysteem"}, {31, 0, u"Film"}, {32, 0, u"Film"}, {33, 0, u"Film"},
    {34, 0, u"Film"}, {35, 0, u"Film"}, {36, 0, u"Film"}, {37, 0, u"Film"}, {38, 0, u"Film"},
    {39, 0, u"Film"}, {40, 0, u"Film"}, {41, 0, u"Film"}, {42, 0, u"Film"}, {43, 0, u"Film"},
    {44, 0, u"Film"}, {45, 0, u"Film"}, {46, 0, u"Film"}, {46, 1, u"Televiziune"},
    {47, 0, u"Film"}, {48, 0, u"Film"}, {49, 0, u"Film"}, {50, 0, u"Film"}, {51, 0, u"Film"},
};

constexpr RatingRow kRatings[] = {
    {0, 0, 1, 0, u"G"}, {0, 0, 10, 0, u"PG"}, {0, 0, 13, 0, u"PG-13"}, {0, 0, 17, 0, u"R"},
    {0, 0, 18, 0, u"NC-17"}, {0, 0, 18, 2, u"Unrated"}, {0, 1, 1, 0, u"TV-Y"},
    {0, 1, 1, 1, u"TV-G"}, {0, 1, 7, 0, u"TV-Y7"}, {0, 1, 12, 0, u"TV-PG"},
    {0, 1, 14, 0, u"TV-14"}, {0, 1, 18, 0, u"TV-MA"}, {1, 0, 1, 0, u"G"}, {1, 0, 10, 0, u"PG"},
    {1, 0, 13, 0, u"M"}, {1, 0, 16, 0, u"R16"}, {1, 0, 18, 0, u"R18"}, {2, 0, 1, 0, u"G"},
    {2, 0, 10, 0, u"PG"}, {2, 0, 13, 0, u"M"}, {2, 0, 15, 0, u"MA 15+"},
    {2, 0, 18, 0, u"R 18+"}, {2, 0, 18, 1, u"X 18+"}, {3, 0, 1, 0, u"G"}, {3, 0, 10, 0, u"PG"},
    {3, 0, 14, 0, u"14A"}, {3, 0, 17, 0, u"18A"}, {3, 0, 18, 0, u"R"}, {3, 1, 1, 0, u"G"},
    {3, 1, 10, 0, u"PG"}, {3, 1, 14, 0, u"14+"}, {3, 1, 17, 0, u"18+"}, {4, 0, 1, 0, u"Uc"},
    {4, 0, 1, 1, u"E"}, {4, 0, 4, 0, u"U"}, {4, 0, 8, 0, u"PG"}, {4, 0, 12, 0, u"12"},
    {4, 0, 15, 0, u"15"}, {4, 0, 18, 0, u"18"}, {4, 0, 18, 2, u"R18"}, {5, 0, 1, 0, u"FSK-0"},
    {5, 0, 1, 1, u"INFO"}, {5, 0, 1, 2, u"LEHR"}, {5, 0, 6, 0, u"FSK-6"},
    {5, 0, 12, 0, u"FSK-12"}, {5, 0, 16, 0, u"FSK-16"}, {5, 0, 18, 0, u"FSK-18/KJ"},
    {5, 0, 18, 2, u"SPIO/JK KSJ"}, {5, 0, 18, 3, u"SPIO/JK SU"}, {6, 0, 1, 0, u"G"},
    {6, 0, 10, 0, u"PG"}, {6, 0, 13, 0, u"PG-13"}, {6, 0, 17, 0, u"R"}, {6, 0, 18, 0, u"NC-17"},
    {7, 0, 1, 0, u"G"}, {7, 0, 10, 0, u"PG"}, {7, 0, 13, 0, u"PG-13"}, {7, 0, 17, 0, u"R"},
    {7, 0, 18, 0, u"NC-17"}, {8, 0, 1, 0, u"U"}, {8, 0, 2, 0, u"AP"}, {8, 0, 12, 0, u"12"},
    {8, 0, 16, 0, u"16"}, {8, 0, 18, 0, u"18"}, {9, 0, 1, 0, u"AL"}, {9, 0, 6, 0, u"6"},
    {9, 0, 9, 0, u"9"}, {9, 0, 12, 0, u"12"}, {9, 0, 16, 0, u"16"}, {9, 1, 1, 0, u"AL"},
    {9, 1, 6, 0, u"AL+MG"}, {9, 1, 12, 0, u"12"}, {9, 1, 16, 0, u"16"}, {10, 0, 1, 0, u"TP"},
    {10, 0, 7, 0, u"7"}, {10, 0, 13, 0, u"13"}, {10, 0, 18, 0, u"18"}, {10, 1, 1, 0, u"A"},
    {10, 1, 1, 1, u"¡A"}, {10, 1, 7, 0, u"7"}, {10, 1, 7, 1, u"¡7"}, {10, 1, 12, 0, u"12"},
    {10, 1, 16, 0, u"16"}, {10, 1, 18, 0, u"18"}, {10, 1, 18, 1, u"X"},
    {11, 0, 1, 0, u"Barntillåten"}, {11, 0, 7, 0, u"Från 7 år"}, {11, 0, 11, 0, u"Från 11 år"},
    {11, 0, 15, 0, u"Från 15 år"}, {12, 0, 1, 0, u"A"}, {12, 0, 7, 0, u"7 år"},
    {12, 0, 11, 0, u"11 år"}, {12, 0, 15, 0, u"15 år"}, {12, 0, 18, 0, u"18 år"},
    {12, 1, 1, 0, u"A"}, {12, 1, 6, 0, u"6 år"}, {12, 1, 9, 0, u"9 år"},
    {12, 1, 12, 0, u"12 år"}, {12, 1, 15, 0, u"15 år"}, {12, 1, 18, 0, u"18 år"},
    {13, 0, 1, 0, u"T"}, {13, 0, 14, 0, u"VM14"}, {13, 0, 18, 0, u"VM18"}, {14, 0, 1, 0, u"A"},
    {14, 0, 7, 0, u"7 år"}, {14, 0, 11, 0, u"11 år"}, {14, 0, 15, 0, u"15 år"},
    {14, 0, 18, 0, u"18 år"}, {15, 0, 4, 0, u"M/4"}, {15, 0, 6, 0, u"M/6"},
    {15, 0, 12, 0, u"M/12"}, {15, 0, 16, 0, u"M/16"}, {15, 0, 18, 0, u"M/18 / M/18-P"},
    {16, 0, 3, 0, u"3"}, {16, 0, 7, 0, u"7"}, {16, 0, 11, 0, u"11"}, {16, 0, 13, 0, u"13"},
    {16, 0, 15, 0, u"15"}, {16, 0, 18, 0, u"18"}, {16, 1, 1, 0, u"S/T"},
    {16, 1, 6, 0, u"S/T 6"}, {16, 1, 8, 0, u"S/T 8"}, {16, 1, 10, 0, u"S/T 10"},
    {16, 1, 12, 0, u"S/T 12"}, {16, 1, 14, 0, u"S/T 14"}, {16, 1, 16, 0, u"K/F 16"},
    {16, 2, 3, 0, u"[3]"}, {16, 2, 7, 0, u"[7]"}, {16, 2, 11, 0, u"[11]"},
    {16, 2, 13, 0, u"[13]"}, {16, 2, 18, 0, u"[18]"}, {16, 3, 1, 0, u"S"}, {16, 3, 1, 1, u"T"},
    {16, 3, 7, 0, u"7"}, {16, 3, 12, 0, u"12"}, {16, 3, 16, 0, u"16"}, {16, 3, 18, 0, u"18"},
    {16, 3, 18, 2, u"[18]"}, {17, 0, 1, 0, u"G"}, {17, 0, 10, 0, u"PG-12"},
    {17, 0, 17, 0, u"R-15"}, {17, 0, 18, 0, u"R-18"}, {18, 0, 1, 0, u"All"},
    {18, 0, 12, 0, u"12"}, {18, 0, 15, 0, u"15"}, {18, 0, 18, 0, u"18"}, {19, 0, 1, 0, u"G"},
    {19, 0, 13, 0, u"13+"}, {19, 0, 16, 0, u"16+"}, {19, 0, 18, 0, u"18+"}, {19, 1, 1, 0, u"G"},
    {19, 1, 8, 0, u"8+"}, {19, 1, 13, 0, u"13+"}, {19, 1, 16, 0, u"16+"},
    {19, 1, 18, 0, u"18+"}, {20, 0, 1, 0, u"A"}, {20, 0, 8, 0, u"PG"}, {20, 0, 10, 0, u"10"},
    {20, 0, 13, 0, u"13"}, {20, 0, 13, 1, u"PG13"}, {20, 0, 16, 0, u"16"},
    {20, 0, 18, 0, u"18"}, {20, 0, 18, 2, u"X18"}, {20, 0, 18, 3, u"XX"},
    {21, 0, 1, 0, u"Category I"}, {21, 0, 10, 0, u"Category IIA"},
    {21, 0, 13, 0, u"Category IIB"}, {21, 0, 17, 0, u"Category III"}, {22, 0, 1, 0, u"FSK-0"},
    {22, 0, 6, 0, u"FSK-6"}, {22, 0, 12, 0, u"FSK-12"}, {22, 0, 16, 0, u"FSK-16"},
    {22, 0, 18, 0, u"FSK-18"}, {22, 1, 1, 0, u"0+"}, {22, 1, 6, 0, u"6+"}, {22, 1, 7, 0, u"7+"},
    {22, 1, 10, 0, u"10+"}, {22, 1, 12, 0, u"12+"}, {22, 1, 14, 0, u"14+"},
    {22, 1, 16, 0, u"16+"}, {22, 1, 18, 0, u"18+"}, {23, 0, 1, 0, u"ER"}, {23, 0, 2, 0, u"L"},
    {23, 0, 10, 0, u"10"}, {23, 0, 12, 0, u"12"}, {23, 0, 14, 0, u"14"}, {23, 0, 16, 0, u"16"},
    {23, 0, 18, 0, u"18"}, {24, 0, 1, 0, u"G"}, {24, 0, 14, 0, u"14"}, {24, 0, 16, 0, u"16"},
    {24, 0, 18, 0, u"18"}, {24, 1, 1, 0, u"G"}, {24, 1, 14, 0, u"8"}, {24, 1, 16, 0, u"14"},
    {24, 1, 18, 0, u"18"}, {25, 0, 1, 0, u"AA"}, {25, 0, 10, 0, u"A"}, {25, 0, 13, 0, u"B"},
    {25, 0, 17, 0, u"C"}, {26, 0, 1, 0, u"L"}, {26, 0, 7, 0, u"7"}, {26, 0, 12, 0, u"12"},
    {26, 0, 16, 0, u"16"}, {26, 0, 18, 0, u"18"}, {27, 0, 1, 0, u"SU: Semua Umur"},
    {27, 0, 10, 0, u"BO: Bimbingan Orang Tua"}, {27, 0, 16, 0, u"DW: Dewasa"},
    {28, 0, 1, 0, u"G"}, {28, 0, 10, 0, u"P"}, {28, 0, 13, 0, u"PG"},
    {28, 0, 17, 0, u"R / no age limit"}, {29, 0, 1, 0, u"BO"}, {29, 0, 12, 0, u"over 12 years"},
    {29, 0, 15, 0, u"over 15 years"}, {29, 0, 18, 0, u"over 18 years"}, {30, 0, 1, 0, u"AL"},
    {30, 0, 6, 0, u"6"}, {30, 0, 9, 0, u"9"}, {30, 0, 12, 0, u"12"}, {30, 0, 16, 0, u"16"},
    {30, 0, 18, 0, u"18"}, {30, 1, 1, 0, u"AL"}, {30, 1, 6, 0, u"AL+MG"}, {30, 1, 12, 0, u"12"},
    {30, 1, 16, 0, u"16"}, {31, 0, 1, 0, u"GI"}, {31, 0, 7, 0, u"7+"}, {31, 0, 13, 0, u"13+"},
    {31, 0, 15, 0, u"15+"}, {31, 0, 16, 0, u"16+"}, {32, 0, 1, 0, u"ATP"},
    {32, 0, 13, 0, u"PM13"}, {32, 0, 16, 0, u"PM16"}, {32, 0, 18, 0, u"PM18"},
    {33, 0, 1, 0, u"U"}, {33, 0, 12, 0, u"12"}, {33, 0, 15, 0, u"15"}, {33, 0, 18, 0, u"18"},
    {34, 0, 1, 0, u"All"}, {34, 0, 12, 0, u"12"}, {34, 0, 16, 0, u"16"}, {34, 0, 18, 0, u"18"},
    {35, 0, 1, 0, u"G"}, {35, 0, 10, 0, u"PG"}, {35, 0, 16, 0, u"NC16"}, {35, 0, 18, 0, u"M18"},
    {36, 0, 1, 0, u"U"}, {36, 0, 12, 0, u"12"}, {36, 0, 15, 0, u"15"}, {36, 0, 18, 0, u"18"},
    {37, 0, 1, 0, u"U"}, {37, 0, 18, 0, u"18SG"}, {37, 0, 18, 2, u"18PA"},
    {37, 0, 18, 3, u"18PL"}, {37, 0, 18, 4, u"18SX"}, {38, 0, 1, 0, u"Recommend / General"},
    {38, 0, 13, 0, u"13+"}, {38, 0, 15, 0, u"15+"}, {38, 0, 18, 0, u"18+"},
    {38, 0, 20, 0, u"20-"}, {39, 0, 1, 0, u"A"}, {39, 0, 10, 0, u"G"}, {39, 0, 15, 0, u"U"},
    {39, 0, 18, 0, u"UA"}, {40, 0, 0, 1, u"Ungeprüft"}, {40, 0, 1, 0, u"FSK-0"},
    {40, 0, 6, 0, u"FSK-6"}, {40, 0, 10, 0, u"FSK-10"}, {40, 0, 12, 0, u"FSK-12 / FSK-14"},
    {40, 0, 16, 0, u"FSK-16"}, {40, 0, 18, 0, u"FSK-18"}, {41, 0, 1, 0, u"K"},
    {41, 0, 13, 0, u"A-13"}, {41, 0, 17, 0, u"A-17"}, {43, 0, 1, 0, u"G(P)"},
    {43, 0, 13, 0, u"PG-13"}, {43, 0, 14, 0, u"R-13"}, {43, 0, 18, 0, u"R-18"},
    {44, 0, 1, 0, u"G"}, {44, 0, 10, 0, u"PG"}, {44, 0, 12, 0, u"12"}, {44, 0, 15, 0, u"15"},
    {44, 0, 18, 0, u"18"}, {45, 0, 1, 0, u"L"}, {45, 0, 6, 0, u"MS6"}, {45, 0, 12, 0, u"MS12"},
    {45, 0, 13, 0, u"K12"}, {45, 0, 14, 0, u"K14"}, {45, 0, 16, 0, u"K16"},
    {46, 0, 1, 0, u"A.G."}, {46, 0, 14, 0, u"I.C.-14"}, {46, 0, 18, 0, u"I.M.-18 / XXX"},
    {46, 1, 12, 0, u"AP / 12"}, {46, 1, 15, 0, u"15"}, {46, 1, 16, 0, u"16"},
    {46, 1, 18, 0, u"18"}, {48, 0, 1, 0, u"G"}, {48, 0, 1, 1, u"E"}, {48, 0, 15, 0, u"PG"},
    {48, 0, 18, 0, u"R"}, {49, 0, 1, 0, u"TE"}, {49, 0, 7, 0, u"7"}, {49, 0, 14, 0, u"14"},
    {49, 0, 18, 0, u"18 / 18/S / 18/V"}, {50, 0, 1, 0, u"Exempt / T"}, {50, 0, 7, 0, u"7"},
    {50, 0, 12, 0, u"12"}, {50, 0, 15, 0, u"15"}, {50, 0, 18, 0, u"18 / X / Banned"},
    {51, 0, 1, 0, u"Apt"}, {51, 0, 14, 0, u"14"}, {51, 0, 18, 0, u"18"},
};

template <std::size_t N>
QString findName(const CodeRow (&rows)[N], int code)
{
    for (const CodeRow& row : rows)
        if (row.code == code) return QString::fromUtf16(row.name);
    return {};
}

} // namespace

QString genreName(int code)         { return findName(kGenres, code); }
QString caseTypeName(int code)      { return findName(kCaseTypes, code); }
QString audioContentName(int code)  { return findName(kAudioContent, code); }
QString audioFormatName(int code)   { return findName(kAudioFormats, code); }
QString audioChannelsName(int code) { return findName(kAudioChannels, code); }

QString localityName(int code)
{
    if (code < 0 || code >= int(std::size(kLocalities))) return {};
    return QString::fromUtf16(kLocalities[code]);
}

QString ratingSystemName(int locality, int system)
{
    for (const auto& row : kRatingSystems)
        if (row.locality == locality && row.system == system)
            return QString::fromUtf16(row.name);
    return {};
}

QString ratingName(int locality, int system, int age, int variant)
{
    for (const auto& row : kRatings)
        if (row.locality == locality && row.system == system
            && row.age == age && row.variant == variant)
            return QString::fromUtf16(row.name);
    return {};
}

Currency currency(int code)
{
    for (const auto& row : kCurrencies)
        if (row.code == code)
            return {QString::fromUtf16(row.type), QString::fromUtf16(row.description)};
    return {};
}

CreditRole creditRole(int type, int subtype)
{
    for (const auto& row : kCredits)
        if (row.type == type && row.subtype == subtype)
            return {QString::fromUtf16(row.typeName), QString::fromUtf16(row.subtypeName)};
    return {};
}

QString subtitleName(QChar letter)
{
    for (const auto& row : kSubtitles)
        if (row.letter == letter) return QString::fromUtf16(row.name);
    return {};
}

} // namespace xyz::dpb
