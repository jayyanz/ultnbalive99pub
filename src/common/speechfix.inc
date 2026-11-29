/*
 * speechfix.inc - the speech name fixes, for the installer and its tests.
 *
 * Two players' speech files in EA's banks are filed under a misspelt key, so the game never
 * finds them and falls back to the jersey number:
 *   Rob Krajcarski (ROKRAJC)   play-by-play  SPEECH\PLAYSPCH  filed as rokrajk
 *   Darrell Olthuis (DAOLTHU)  arena         SPEECH\GAMESPCH  filed as daolthi
 * The game looks in the bank's update folder before the VIV bank (get_playername_speech
 * 0x44F0F0), so the fix is a byte copy of the user's own .hdr/.dat entry, written to
 * <bank>\update\<KEY>.HDR/.DAT. A different file already there is never overwritten.
 * Needs common/filefix.inc included first.
 */
static const filefix_t k_speechfix[] = {
    { "SPEECH\\PLAYSPCH\\PLYRHDRS.VIV", "rokrajk.hdr", "SPEECH\\PLAYSPCH\\update\\ROKRAJC.HDR", 100,
      "dbe5248a98e8868c93d588852891a125595122675d5e0229ad2f9ba901019db1", FF_COPY, FF_KEEP_OTHER },
    { "SPEECH\\PLAYSPCH\\PLYRDATA.VIV", "rokrajk.dat", "SPEECH\\PLAYSPCH\\update\\ROKRAJC.DAT", 42496,
      "6bd99002d4431e3538a08c2230e3c72eed68663aa1bb485301817f9181330217", FF_COPY, FF_KEEP_OTHER },
    { "SPEECH\\GAMESPCH\\PLYRHDRS.VIV", "daolthi.hdr", "SPEECH\\GAMESPCH\\update\\DAOLTHU.HDR", 20,
      "1cd9483b878dca6b20ca193f541b1fc40e1738a723b290a62f5ced293fcd835c", FF_COPY, FF_KEEP_OTHER },
    { "SPEECH\\GAMESPCH\\PLYRDATA.VIV", "daolthi.dat", "SPEECH\\GAMESPCH\\update\\DAOLTHU.DAT", 45312,
      "ba911e8359d981abcdfbd4e06ec09faea667c2371b7cd710130bf3981a655361", FF_COPY, FF_KEEP_OTHER },
};
#define SPEECHFIX_COUNT ((int)(sizeof k_speechfix / sizeof k_speechfix[0]))
