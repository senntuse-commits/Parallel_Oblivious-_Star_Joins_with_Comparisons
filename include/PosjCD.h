#pragma once

#include <memory>
#include <vector>

using namespace std;
using Table = vector<vector<int>>;

enum class PosjCDComparison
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

struct PosjCDBranch
{
    int child = -1;
    int centerKeyCol = -1;
    int childKeyCol = -1;
    int centerValueCol = -1;
    int childValueCol = -1;
    PosjCDComparison comparison = PosjCDComparison::Equal;
};

struct PosjCDFlatResult
{
    unique_ptr<int[]> data;
    long long rows = 0;
    int cols = 0;
};

struct PosjCDTiming
{
    double degreeMs = 0.0;
    double oidaMs = 0.0;
    vector<double> branchDegreeMs;
};

struct PosjCDBaselineTiming
{
    double jtfPosjEQMs = 0.0;
    double jtfPosjEQDegreeMs = 0.0;
    double jtfPosjEQOIDAMs = 0.0;
    double predicateMs = 0.0;
    double compactMs = 0.0;
    double totalMs = 0.0;
    long long equalityRows = 0;
};

struct PosjCDSeqBaselineTiming
{
    double seqMs = 0.0;
    double seqUpMs = 0.0;
    double seqDownMs = 0.0;
    double seqJoinMs = 0.0;
    double predicateMs = 0.0;
    double compactMs = 0.0;
    double totalMs = 0.0;
};

// Algorithm 3: Parallel Oblivious Star Join with Center-Descriptive
// Comparisons. PosjCD is separate from JTFPosjEQ: each branch may be an equality
// branch or an equality-key branch with a center-descriptive comparison.
Table PosjCD(const vector<Table> &tables,
              int root,
              const vector<PosjCDBranch> &branches,
              int materializedOutputRows = 0);

PosjCDFlatResult PosjCDFlat(const vector<Table> &tables,
                             int root,
                             const vector<PosjCDBranch> &branches);

PosjCDFlatResult PosjCDViaJTFPosjEQCompact(const vector<Table> &tables,
                                         int root,
                                         const vector<PosjCDBranch> &branches);

PosjCDFlatResult PosjCDViaJTFMWJCompact(const vector<Table> &tables,
                                          int root,
                                          const vector<PosjCDBranch> &branches,
                                          int equalityRows);

PosjCDFlatResult PosjCDViaJTFMWJCompact(const vector<Table> &tables,
                                          int root,
                                          const vector<PosjCDBranch> &branches,
                                          int equalityRows);

vector<int> PosjCD(const Table &center,
                    const Table &descriptive,
                    int centerCol,
                    int descriptiveCol,
                    PosjCDComparison comparison,
                    int workerThreads = 0);

vector<int> PosjCD(const Table &center,
                    const Table &descriptive,
                    int centerKeyCol,
                    int descriptiveKeyCol,
                    int centerValueCol,
                    int descriptiveValueCol,
                    PosjCDComparison comparison,
                    int workerThreads = 0);

double getLastPosjCDMs();
PosjCDTiming getLastPosjCDTiming();
PosjCDBaselineTiming getLastPosjCDBaselineTiming();
PosjCDSeqBaselineTiming getLastPosjCDSeqBaselineTiming();
