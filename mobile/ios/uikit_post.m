/* bn_post, with which code outside the view tells the app something, from the file that the desktop
 * hosts use as well. */
#include "../../desktop/host/post.c"

/* That file asks for events on the desktop. Here the system has the loop and hands them out itself. */
size_t bn_next(double ms) { (void)ms; return 0; }
