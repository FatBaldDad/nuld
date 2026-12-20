#pragma once
// starting an entry (phase 11): render thread
#include "launcher.h"

const char *launch_problem(int i);
extern const char *launch_err;
extern char self_path[128], self_arg0[128]; // the loader thread, once the home is found (main until then)
void restart_self(void);
void launch(int i);
