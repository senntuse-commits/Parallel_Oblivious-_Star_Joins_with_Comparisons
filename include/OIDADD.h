#pragma once

#include <memory>
#include <vector>

using namespace std;
using Table = vector<vector<int>>;

enum class PosjDDComparison
{
    Equal,
    // Legacy spellings are kept so older callers still compile; implementation
    // canonicalizes them to the inclusive ordered predicates required by the
    // current experiments.
    Less,
    LessEqual,
    Greater,
    GreaterEqual
};

struct PosjDDBranch
{
    int child = -1;
    int centerKeyCol = -1;
    int childKeyCol = -1;
};

struct PosjDDPair
{
    int leftChild = -1;
    int rightChild = -1;
    int centerKeyCol = -1;
    int leftKeyCol = -1;
    int rightKeyCol = -1;
    int leftValueCol = -1;
    int rightValueCol = -1;
    PosjDDComparison comparison = PosjDDComparison::LessEqual;
    // Algorithm 4 uses one shared center key. A nonnegative different column
    // is retained only so callers can be rejected explicitly as non-paper
    // plans instead of silently running another algorithm.
    int rightCenterKeyCol = -1;
};

struct PosjDDPlan
{
    PosjDDPair pair;
    vector<PosjDDBranch> ordinaryBranches;
};

struct PosjDDStats
{
    vector<int> pairDegree;
    vector<vector<int>> ordinaryDegree;
    vector<int> delta;

    // Algorithm 4 metadata, indexed by the stable sid assigned before OSORT.
    vector<int> leftA;
    vector<int> leftL;
    vector<int> leftWidth;
    vector<int> leftRank;
    vector<int> rightRank;
    vector<vector<int>> ordinaryRank;
};

struct PosjDDFlatResult
{
    unique_ptr<int[]> data;
    long long rows = 0;
    int cols = 0;
};

struct OIDADDTiming
{
    double expandMs = 0.0;
    double rankBuildMs = 0.0;
    double materializeMs = 0.0;
    int expandThreads = 1;
    int materializeThreads = 1;
};

struct PosjDDBaselineTiming
{
    double jtfPosjEQMs = 0.0;
    double jtfPosjEQDegreeMs = 0.0;
    double jtfPosjEQOIDAMs = 0.0;
    double predicateMs = 0.0;
    double compactMs = 0.0;
    double totalMs = 0.0;
    long long equalityRows = 0;
};

struct PosjDDSeqBaselineTiming
{
    double seqMs = 0.0;
    double seqUpMs = 0.0;
    double seqDownMs = 0.0;
    double seqJoinMs = 0.0;
    double predicateMs = 0.0;
    double compactMs = 0.0;
    double totalMs = 0.0;
};

// Algorithm 5: DD oblivious position propagation.
Table OIDADD(const vector<Table> &tables,
              int root,
              const PosjDDPlan &plan,
              int materializedOutputRows = 0);

Table OIDADD(const vector<Table> &tables,
              int root,
              const PosjDDPlan &plan,
              const PosjDDStats &stats,
              int materializedOutputRows = 0);

long long OIDADDRankWork(const vector<Table> &tables,
                          int root,
                          const PosjDDPlan &plan,
                          const PosjDDStats &stats);

PosjDDFlatResult OIDADDFlat(const vector<Table> &tables,
                              int root,
                              const PosjDDPlan &plan,
                              const PosjDDStats &stats);

PosjDDFlatResult PosjDDViaJTFPosjEQCompact(const vector<Table> &tables,
                                         int root,
                                         const PosjDDPlan &plan);

PosjDDFlatResult PosjDDViaJTFMWJCompact(const vector<Table> &tables,
                                          int root,
                                          const PosjDDPlan &plan,
                                          int equalityRows);

PosjDDFlatResult PosjDDViaJTFMWJCompact(const vector<Table> &tables,
                                          int root,
                                          const PosjDDPlan &plan,
                                          int equalityRows);

double getLastOIDADDMs();
OIDADDTiming getLastOIDADDTiming();
PosjDDBaselineTiming getLastPosjDDBaselineTiming();
PosjDDSeqBaselineTiming getLastPosjDDSeqBaselineTiming();
