/*
 * NBA Live 99 Fix: the instant replay screen's full-width layout (0.7.0).
 * Shared by nba99core (mouse) and glide2x (mouse, picture read-back and write-back; the shaders
 * in gl_shaders.h repeat these sums). The game draws the screen as a 640x480 picture: the camera
 * toolbar at x 0..62, the replay at x 62..640 by y 0..419, the bottom strip at y 419..480 with the
 * camera group (x 62..268), the playback group (268..482) and the clock and tick (482..640).
 * Laid out on a wider picture "wv" game pixels wide (640 x aspect / (4/3)), at the same height:
 * toolbar at the left edge, the replay stretched from the toolbar to the right edge (its 3D is
 * widened to match), the camera group after the toolbar, the playback group centred under the
 * replay, the clock and tick at the right edge, and the strip's background (x 264..272) tiled in
 * the gaps. View x is in game pixels from the wide picture's left edge.
 */
#ifndef NBA99_WSMAP_H
#define NBA99_WSMAP_H

#define NBA99_REP_TOOL 62.0     /* toolbar width, and the replay window's left edge */
#define NBA99_REP_BOTTOM 419.0  /* the replay window's bottom; the strip below it */
#define NBA99_REP_CAM 268.0     /* end of the camera group */
#define NBA99_REP_VCR 482.0     /* end of the playback group */
#define NBA99_REP_TILE 264.0    /* a plain stretch of the strip's background, 8 pixels wide */

/* game picture x -> view x */
static double nba99_rep_g2v(double gx, double gy, double wv)
{
    if (gy < NBA99_REP_BOTTOM)
        return gx < NBA99_REP_TOOL ? gx : NBA99_REP_TOOL + (gx - NBA99_REP_TOOL) * (wv - NBA99_REP_TOOL) / (640.0 - NBA99_REP_TOOL);
    if (gx < NBA99_REP_CAM) return gx;
    if (gx < NBA99_REP_VCR) return 0.5 * (NBA99_REP_TOOL + wv) + gx - 0.5 * (NBA99_REP_CAM + NBA99_REP_VCR);
    return wv - (640.0 - gx);
}

/* view x -> game picture x (a gap in the strip gives the tiled background) */
static double nba99_rep_v2g(double vx, double gy, double wv)
{
    double mid, half;
    if (gy < NBA99_REP_BOTTOM)
        return vx < NBA99_REP_TOOL ? vx : NBA99_REP_TOOL + (vx - NBA99_REP_TOOL) * (640.0 - NBA99_REP_TOOL) / (wv - NBA99_REP_TOOL);
    mid = 0.5 * (NBA99_REP_TOOL + wv);
    half = 0.5 * (NBA99_REP_VCR - NBA99_REP_CAM);
    if (vx < NBA99_REP_CAM) return vx;
    if (vx >= mid - half && vx < mid + half) return vx - mid + 0.5 * (NBA99_REP_CAM + NBA99_REP_VCR);
    if (vx >= wv - (640.0 - NBA99_REP_VCR)) return 640.0 - (wv - vx);
    return NBA99_REP_TILE + 2.0;
}

#endif
