/*
 * jordanbase.inc - Jordan's files made from the game's own parts, for the installer and its tests.
 *
 * Written whatever demos the user has, so Jordan's record (key MIJORDA, shipped set) never runs
 * without art: with no head files the game falls back to DEFHEDPC/DEFHEDPS and 0DEFFACE, whose
 * texture coordinates belong to an older body, and his head comes out broken.
 *   head    Create Player head K (POTATO.VIV 2cpk.bin, 3cpk.bin), chosen as the closest fit to
 *           Jordan's head (Jordan doc section 7.2)
 *   face    Create Player face K (ZZZK.fsh), put in the player face form (filefix.inc FF_FACE)
 *   speech  play-by-play: Reggie Jordan's takes (all ten are the surname alone; decision 10 Nov)
 * No portrait: the menus show the game's silhouette. The files from the NBA Live 2000 demo
 * (head, face, portrait) and the arena speech replace these when they are built.
 * The art goes in the update folder the game reads after PLRDATA.VIV (art\ingame\players\update);
 * MIJORDA is not in PLRDATA.VIV, so these files are used. Needs common/filefix.inc first.
 */
static const filefix_t k_jordanbase[] = {
    { "ART\\INGAME\\MISC\\POTATO.VIV", "2cpk.bin", "ART\\INGAME\\PLAYERS\\update\\2MIJORDA.bin", 19716,
      "e5df555cd41086de0a64600d0c4aa81d486ea663bcb8323145bc86229e7fdfa1", FF_COPY, FF_OURS },
    { "ART\\INGAME\\MISC\\POTATO.VIV", "3cpk.bin", "ART\\INGAME\\PLAYERS\\update\\3MIJORDA.bin", 10716,
      "95a2b918395b5fb1c768f11859099ae58c21195c1b7e8ff315f66bb9814e54ea", FF_COPY, FF_OURS },
    { "ART\\INGAME\\MISC\\POTATO.VIV", "ZZZK.fsh", "ART\\INGAME\\PLAYERS\\update\\0MIJORDA.fsh", 19512,
      "5f9a3a9253163fc2d37801dbccf747368c59f49ed2ac3d458f09e16af416b861", FF_FACE, FF_OURS },
    { "SPEECH\\PLAYSPCH\\PLYRHDRS.VIV", "rejorda.hdr", "SPEECH\\PLAYSPCH\\update\\MIJORDA.HDR", 100,
      "f931aded4a12975f52aa5bd2c67e8552dc2c992a13353348d3988eec486bc06a", FF_COPY, FF_OURS },
    { "SPEECH\\PLAYSPCH\\PLYRDATA.VIV", "rejorda.dat", "SPEECH\\PLAYSPCH\\update\\MIJORDA.DAT", 27648,
      "26992a0d14de71bdc0aec5e66ca2511d50f936f95c19b8d7c7d2b09c1c137c74", FF_COPY, FF_OURS },
};
#define JORDANBASE_COUNT ((int)(sizeof k_jordanbase / sizeof k_jordanbase[0]))
