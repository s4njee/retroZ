#pragma once

#include "app/CommandLine.h"

namespace retroz {

// Owns the application lifetime: logging, SDL, the window and the main loop.
class App {
public:
    explicit App(Options options);

    // Runs until the user quits. Returns the process exit code.
    int run();

private:
    Options options_;
};

} // namespace retroz
