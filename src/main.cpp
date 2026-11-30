#include <iostream>
#include "Console.h"
#include "Engine.h"
#include "Tracker.h"

//Engine and Console are locals here, so they are freed before the allocation report
static int runPaperTrail(int argc, char* argv[]) {
    if (argc > 2)
    {
        std::cout << "usage: papertrail [script]\n";
        return 1;
    }
    Engine engine(defaultBplusOrder, std::cout);
    Console console(engine, std::cout, std::cout, true);
    if (argc == 2)
        console.runTopScript(argv[1]);
    else
        console.runInteractive(std::cin);
    console.finish();
    return console.stopRequested ? 1 : 0;
}

int main(int argc, char* argv[]) {
    int status = runPaperTrail(argc, argv);
    if (!printAllocationReport(std::cout))
        status = 1;
    return status;
}
