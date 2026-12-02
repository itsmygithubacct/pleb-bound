#ifndef PLEB_BOUND_TOUR_H
#define PLEB_BOUND_TOUR_H

/* Render every area start, battle visual and the completion screen into
 * DIR as PPM files for visual review. Returns a process exit status. */
int pleb_render_tour(const char *dir, int width, int height);

#endif
