#ifndef tracker_h
#define tracker_h

#include <iostream>

//Prints "allocations: X made, Y freed, Z live" (and the leak line when Z > 0); false on a leak
bool printAllocationReport(std::ostream& out);

#endif
