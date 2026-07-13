#pragma once

#include "OIDADD.h"

// Algorithm 4: Local JTFPosjEQ-DD.
PosjDDStats PosjDDDegrees(const vector<Table> &tables,
                            int root,
                            const PosjDDPlan &plan);

Table PosjDD(const vector<Table> &tables,
              int root,
              const PosjDDPlan &plan,
              int materializedOutputRows = 0);

double getLastPosjDDMs();

// The paper's Algorithm 4 has one shared kappa_ab key for T0, Ta and Tb.
// Plans with two different center key columns are outside that algorithm.
bool isStrictPosjDDPlan(const PosjDDPlan &plan);
