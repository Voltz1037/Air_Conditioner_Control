#pragma once
/* Values 0..11 ship in AC-F051/1. Never renumber stored profile IDs. */
enum {
    HAIER72_ID,
    HAIER_YRW_ID,
    HAIER160_ID,
    HAIER176_ID,
    GREE_ID,
    MIDEA_ID,
    COOLIX_ID,
    TCL112_ID,
    KELVINATOR_ID,
    DAIKIN_ID,
    DAIKIN152_ID,
    PANASONIC_ID,
    GREE_YBOFB,
    GREE_YX1FSF,
    HAIER176_B,
    AUX_ELECTRA,
    KELON48_ID,
    KELON168_ID,
    MI96_ID,
    HUALING112_ID,
    TCL_GZ_ID,
    CHANGHONG_LEARN,
    PROFILE_COUNT
};
static inline unsigned protocol_family(unsigned id) {
    if (id == GREE_YBOFB || id == GREE_YX1FSF)
        return GREE_ID;
    if (id == HAIER176_B)
        return HAIER176_ID;
    return id;
}
