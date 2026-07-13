#pragma once

#include <vector>

#include "OIDA.h"

using namespace std;
using Table = vector<vector<int>>;

// Algorithm 2: Parallel Oblivious Star Equi-Join.
bool isJTFPosjEQShape(const vector<int> &parent, int root);

vector<vector<int>> JTFPosjEQDegrees(const vector<Table> &tables,
                                 int root,
                                 const vector<int> &parent,
                                 const vector<int> &joinColInParent,
                                 const vector<int> &joinColInChild,
                                 int workerThreads = 0);
double getLastJTFPosjEQDegreeMs();

Table JTFPosjEQ(vector<Table> tables,
            const vector<int> &parent,
            int root,
            const vector<int> &joinColInParent,
            const vector<int> &joinColInChild,
            const vector<int> &tableKeys,
            int materializedOutputRows);

Table JTFPosjEQWithProfilePhases(vector<Table> tables,
                             const vector<int> &parent,
                             int root,
                             const vector<int> &joinColInParent,
                             const vector<int> &joinColInChild,
                             const vector<int> &tableKeys,
                             int materializedOutputRows,
                             int degreeProfilePhase,
                             int oidaProfilePhase);
