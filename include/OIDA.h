#pragma once

#include <vector>

#include "PosjCD.h"

using namespace std;
using Table = vector<vector<int>>;

struct OIDATiming
{
    double prepareMs = 0.0;
    double matchMs = 0.0;
    double deltaMs = 0.0;
    double buildExpandInputMs = 0.0;
    double expandMs = 0.0;
    double offsetMs = 0.0;
    double allocateMs = 0.0;
    double materializeMs = 0.0;
    int expandThreads = 1;
    int materializeThreads = 1;
};

// Algorithm 1: Oblivious Position Propagation.
Table OIDA(vector<Table> tables,
            const vector<int> &parent,
            int root,
            const vector<int> &joinColInParent,
            const vector<int> &joinColInChild,
            const vector<int> &tableKeys,
            const vector<vector<int>> &delta,
            int materializedOutputRows);

long long getLastOIDARowsFromDelta();
double getLastOIDAMs();
OIDATiming getLastOIDATiming();

// Strict oblivious Algorithm 1 variant used by Algorithm 3. Child tuples are
// aligned through oblivious sort/scan/compact operations; thetaW is never used
// as an address into a key-dependent CSR or hash index.
Table OIDA(const vector<Table> &tables,
            int root,
            const vector<PosjCDBranch> &branches,
            const vector<vector<int>> &thetaW,
            int materializedOutputRows);

PosjCDFlatResult OIDAFlat(const vector<Table> &tables,
                           int root,
                           const vector<PosjCDBranch> &branches,
                           const vector<vector<int>> &thetaW);
