// The sixteen genres of the station browser, in the order their colours are handed out (the web page keeps the same
// list), and the countries it can narrow the search to.
#pragma once

static const char *const RADIO_GENRES[16] = { "techno", "house", "trance", "drum and bass", "electronic", "ambient", "chillout", "rock",
                                            "metal", "pop", "hip hop", "jazz", "classical", "80s", "90s", "news" };
#define RADIO_COUNTRIES 10
static const char *const RADIO_COUNTRY[RADIO_COUNTRIES][2] = {   /* code as the directory wants it ("" = any), name */
    { "", "All countries" }, { "DE", "Germany" }, { "AT", "Austria" }, { "CH", "Switzerland" }, { "GB", "United Kingdom" },
    { "US", "United States" }, { "NL", "Netherlands" }, { "FR", "France" }, { "IT", "Italy" }, { "ES", "Spain" } };
