#ifndef GUI_H
#define GUI_H

#include "../errors.h"

// Builds the window and runs the GTK main loop until it's closed.
// Blocks the calling thread for the lifetime of the app.
ErrorEnum gui_start(void);

#endif
