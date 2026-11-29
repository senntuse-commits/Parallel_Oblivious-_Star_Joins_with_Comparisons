#include "../include/JTF-PosjEQ.h"
#include "../include/PosjCD.h"
#include "../include/PosjDD.h"
#include "../include/OIDA.h"
#include "../include/OIDADD.h"
#include "../include/JTFWarmup.h"
#include "../include/JTFMWJ.h"
#include "../include/PrimitiveProfile.h"

#include <algorithm>
#include <chrono>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <initializer_list>
#include <iostream>
#include <limits>
#include <omp.h>
#include <random>
#include <sstream>
#include <string>
#include <vector>

#include <sgx_urts.h>
#include "Enclave_u.h"

using std::string;
using std::vector;

namespace
{
constexpr int ModeJTFWarmup = 1;
constexpr int ModeJTFMWJ = 2;
constexpr int ModeJTFPosjEQ = 3;
constexpr int StagePrimitivePhaseBase = 23;
constexpr int PrimitiveKindCount = 4;
constexpr int PrimitivePhaseCount = 27;
constexpr int StageJTFPosjEQPrepare = StagePrimitivePhaseBase + PrimitiveKindCount * PrimitivePhaseCount;
constexpr int StageJTFPosjEQExpand = StageJTFPosjEQPrepare + 1;
constexpr int StageJTFPosjEQTopDown = StageJTFPosjEQExpand + 1;
constexpr int StagePrimitiveCompactSpanMs = StageJTFPosjEQTopDown + 1;
constexpr int StagePrimitiveCompactThreadMs = StagePrimitiveCompactSpanMs + 1;
constexpr int StagePrimitiveCompactCalls = StagePrimitiveCompactThreadMs + 1;
constexpr int StageJTFWarmupJoinAugment = StagePrimitiveCompactCalls + 1;
constexpr int StageJTFWarmupJoinFillDim = StageJTFWarmupJoinAugment + 1;
constexpr int StageJTFWarmupJoinExpandDetail = StageJTFWarmupJoinFillDim + 1;
constexpr int StageJTFWarmupJoinAlign = StageJTFWarmupJoinExpandDetail + 1;
constexpr int StageJTFWarmupJoinResult = StageJTFWarmupJoinAlign + 1;
constexpr int StagePosjCDBaselineJTFPosjEQ = StageJTFWarmupJoinResult + 1;
constexpr int StagePosjCDBaselineDegree = StagePosjCDBaselineJTFPosjEQ + 1;
constexpr int StagePosjCDBaselineOIDA = StagePosjCDBaselineDegree + 1;
constexpr int StagePosjCDBaselinePredicate = StagePosjCDBaselineOIDA + 1;
constexpr int StagePosjCDBaselineCompact = StagePosjCDBaselinePredicate + 1;
constexpr int StagePosjCDSeqTotal = StagePosjCDBaselineCompact + 1;
constexpr int StagePosjCDSeqUp = StagePosjCDSeqTotal + 1;
constexpr int StagePosjCDSeqDown = StagePosjCDSeqUp + 1;
constexpr int StagePosjCDSeqJoin = StagePosjCDSeqDown + 1;
constexpr int StagePosjCDSeqPredicate = StagePosjCDSeqJoin + 1;
constexpr int StagePosjCDSeqCompact = StagePosjCDSeqPredicate + 1;
constexpr int StagePosjDDBaselineJTFPosjEQ = StagePosjCDSeqCompact + 1;
constexpr int StagePosjDDBaselineDegree = StagePosjDDBaselineJTFPosjEQ + 1;
constexpr int StagePosjDDBaselineOIDA = StagePosjDDBaselineDegree + 1;
constexpr int StagePosjDDBaselinePredicate = StagePosjDDBaselineOIDA + 1;
constexpr int StagePosjDDBaselineCompact = StagePosjDDBaselinePredicate + 1;
constexpr int StagePosjDDSeqTotal = StagePosjDDBaselineCompact + 1;
constexpr int StagePosjDDSeqUp = StagePosjDDSeqTotal + 1;
constexpr int StagePosjDDSeqDown = StagePosjDDSeqUp + 1;
constexpr int StagePosjDDSeqJoin = StagePosjDDSeqDown + 1;
constexpr int StagePosjDDSeqPredicate = StagePosjDDSeqJoin + 1;
constexpr int StagePosjDDSeqCompact = StagePosjDDSeqPredicate + 1;
constexpr int ProfileStageCount = StagePosjDDSeqCompact + 1;
constexpr int StageCore1 = 3;
constexpr int StageCore2 = 4;
constexpr int StageInsideTotal = 6;
constexpr int StageJTFWarmupUpFilter = 13;
constexpr int StageJTFWarmupDownFilter = 14;
constexpr int StageJTFWarmupJoin = 15;
constexpr int StagePrimitiveSort = 16;
constexpr int StagePrimitiveExpand = 17;
constexpr int StagePrimitiveCompact = 18;
constexpr int StagePrimitiveAggtree = 19;
constexpr int StageJTFMWJUpFilter = 20;
constexpr int StageJTFMWJDownFilter = 21;
constexpr int StageJTFMWJ = 22;

struct Config
{
    string scheme = "all";
    vector<int> threads = {1, 2, 4, 8, 16};
    int compareThreads = 16;
    int rowsPerTable = 1000;
    int keyRange = 20;
    int valueRange = 1000;
    int seed = 20260625;
    int repeats = 1;
    int datasetCount = 3;
    int childCount = 2;
    string query;
    string scale = "1";
    string dataDir;
    string projectedRoot;
    string memoryScheme;
    int q27BranchCount = 4;
    bool q27BranchExplicit = false;
    bool stageProfile = false;
    bool verboseProfile = false;
    bool randomSeed = false;
    bool compareThreadsExplicit = false;
    bool schemeExplicit = false;
    bool threadSweep = false;
    bool syntheticSgx = false;
    bool jtfPosjEQOnly = false;
    bool memoryProfile = false;
};

struct TimedRows
{
    double ms = 0.0;
    long long rows = 0;
};

struct SgxTimedRows
{
    double ms = 0.0;
    long long rows = 0;
    int cols = 0;
    std::uint64_t heapEntryLiveBytes = 0;
    std::uint64_t heapPeakLiveBytes = 0;
    std::uint64_t heapEndLiveBytes = 0;
    std::uint64_t heapAllocationCount = 0;
    sgx_status_t callStatus = SGX_SUCCESS;
    sgx_status_t ecallStatus = SGX_SUCCESS;
    vector<double> stageMs;
};

struct FlatTables
{
    vector<int> data;
    vector<int> offsets;
    vector<int> rows;
    vector<int> cols;
};

FlatTables flattenTables(const vector<Table> &tables)
{
    FlatTables flat;
    flat.offsets.reserve(tables.size());
    flat.rows.reserve(tables.size());
    flat.cols.reserve(tables.size());

    for (const Table &table : tables)
    {
        flat.offsets.push_back((int)flat.data.size());
        flat.rows.push_back((int)table.size());
        int c = table.empty() ? 0 : (int)table[0].size();
        flat.cols.push_back(c);
        for (const auto &row : table)
            for (int value : row)
                flat.data.push_back(value);
    }
    return flat;
}

struct JTFPosjEQParts
{
    double degreeMs = 0.0;
    double oidaMs = 0.0;
    OIDATiming oida;
    double sortMs = 0.0;
    double expandMs = 0.0;
    double compactMs = 0.0;
    double aggtreeMs = 0.0;
};

struct CPParts
{
    PosjCDTiming cp;
    OIDATiming oida;
    double sortMs = 0.0;
    double expandMs = 0.0;
    double compactMs = 0.0;
    double aggtreeMs = 0.0;
};

struct DDParts
{
    double degreeMs = 0.0;
    OIDADDTiming oida;
};

double elapsedMs(std::chrono::high_resolution_clock::time_point start,
                 std::chrono::high_resolution_clock::time_point end)
{
    return std::chrono::duration<double, std::milli>(end - start).count();
}

const char *sgxStatusName(sgx_status_t status)
{
    switch (status)
    {
    case SGX_SUCCESS:
        return "SGX_SUCCESS";
    case SGX_ERROR_UNEXPECTED:
        return "SGX_ERROR_UNEXPECTED";
    case SGX_ERROR_INVALID_PARAMETER:
        return "SGX_ERROR_INVALID_PARAMETER";
    case SGX_ERROR_OUT_OF_MEMORY:
        return "SGX_ERROR_OUT_OF_MEMORY";
    case SGX_ERROR_ENCLAVE_LOST:
        return "SGX_ERROR_ENCLAVE_LOST";
    case SGX_ERROR_OUT_OF_TCS:
        return "SGX_ERROR_OUT_OF_TCS";
    case SGX_ERROR_ENCLAVE_CRASHED:
        return "SGX_ERROR_ENCLAVE_CRASHED";
    case SGX_ERROR_INVALID_ENCLAVE:
        return "SGX_ERROR_INVALID_ENCLAVE";
    case SGX_ERROR_INVALID_ENCLAVE_ID:
        return "SGX_ERROR_INVALID_ENCLAVE_ID";
    default:
        return "SGX_ERROR_UNKNOWN";
    }
}

sgx_enclave_id_t createEnclave()
{
    sgx_enclave_id_t eid = 0;
    const char *configuredPath = std::getenv("POSJ_ENCLAVE_PATH");
    if (configuredPath && configuredPath[0] != '\0')
    {
        const sgx_status_t ret = sgx_create_enclave(
            configuredPath, SGX_DEBUG_FLAG, nullptr, nullptr, &eid, nullptr);
        if (ret != SGX_SUCCESS)
        {
            std::cerr << "sgx_create_enclave failed for POSJ_ENCLAVE_PATH='"
                      << configuredPath << "': " << std::hex << ret << " ("
                      << sgxStatusName(ret) << ")" << std::dec << "\n";
            std::exit(1);
        }
        return eid;
    }

    const char *signedSo = "build/enclave.signed.so";
    sgx_status_t ret = sgx_create_enclave(signedSo, SGX_DEBUG_FLAG, nullptr, nullptr, &eid, nullptr);
    if (ret != SGX_SUCCESS)
    {
        signedSo = "enclave.signed.so";
        ret = sgx_create_enclave(signedSo, SGX_DEBUG_FLAG, nullptr, nullptr, &eid, nullptr);
    }
    if (ret != SGX_SUCCESS)
    {
        std::cerr << "sgx_create_enclave failed: " << std::hex << ret
                  << " (" << sgxStatusName(ret) << ")" << std::dec << "\n";
        std::exit(1);
    }
    return eid;
}

const char *sgxModeName(int mode)
{
    switch (mode)
    {
    case ModeJTFPosjEQ:
        return "JTF-PosjEQ";
    case ModeJTFWarmup:
        return "JTF-Warmup";
    case ModeJTFMWJ:
        return "JTF-MWJ";
    default:
        return "unknown";
    }
}

const char *stageName(int idx)
{
    static string dynamicName;
    static const char *phaseNames[PrimitivePhaseCount] = {
        "JTF-PosjEQ.legacyUp",
        "JTF-PosjEQ.legacyRootExpand",
        "JTF-PosjEQ.legacyDown",
        "JTF-Warmup.upFilter",
        "JTF-Warmup.downFilter",
        "JTF-Warmup.join",
        "JTF-MWJ.upFilter",
        "JTF-MWJ.downFilter",
        "JTF-MWJ.join",
        "PosjCD.degree",
        "PosjCD.OIDA",
        "PosjCDBaseline.JTF-PosjEQ.degree",
        "PosjCDBaseline.JTF-PosjEQ.OIDA",
        "PosjCDBaseline.compact",
        "JTF-MWJ+Compact.upFilter",
        "JTF-MWJ+Compact.downFilter",
        "JTF-MWJ+Compact.join",
        "JTF-MWJ+Compact.compact",
        "PosjDD.degree",
        "PosjDD.OIDA",
        "PosjDDBaseline.JTF-PosjEQ.degree",
        "PosjDDBaseline.JTF-PosjEQ.OIDA",
        "PosjDDBaseline.compact",
        "PosjDD.JTF-MWJ+Compact.upFilter",
        "PosjDD.JTF-MWJ+Compact.downFilter",
        "PosjDD.JTF-MWJ+Compact.join",
        "PosjDD.JTF-MWJ+Compact.compact",
    };
    static const char *kindNames[PrimitiveKindCount] = {
        "sort",
        "expand",
        "compact",
        "aggtree",
    };
    if (idx >= StagePrimitivePhaseBase && idx < StageJTFPosjEQPrepare)
    {
        int off = idx - StagePrimitivePhaseBase;
        int phase = off / PrimitiveKindCount;
        int kind = off % PrimitiveKindCount;
        dynamicName = string(phaseNames[phase]) + "." + kindNames[kind];
        return dynamicName.c_str();
    }

    switch (idx)
    {
    case 0:
        return "restoreTables";
    case 1:
        return "restoreMeta";
    case 2:
        return "setup";
    case 3:
        return "core1";
    case 4:
        return "core2";
    case 5:
        return "summarize";
    case 6:
        return "insideTotal";
    case 7:
        return "exactRows";
    case 8:
        return "sensitivity";
    case 9:
        return "protectedRows";
    case 13:
        return "JTF-WarmupUpFilter";
    case 14:
        return "JTF-WarmupDownFilter";
    case 15:
        return "JTF-WarmupJoin";
    case StagePrimitiveSort:
        return "primitiveSort";
    case StagePrimitiveExpand:
        return "primitiveExpand";
    case StagePrimitiveCompact:
        return "primitiveCompact";
    case StagePrimitiveAggtree:
        return "primitiveAggtree";
    case 20:
        return "degreeOrSeqUp";
    case 21:
        return "oidaOrSeqDown";
    case 22:
        return "jtfPosjEQOrJTFMWJJoin";
    case StageJTFPosjEQPrepare:
        return "JTF-PosjEQPrepare";
    case StageJTFPosjEQExpand:
        return "JTF-PosjEQExpand";
    case StageJTFPosjEQTopDown:
        return "JTF-PosjEQTopDown";
    case StagePrimitiveCompactSpanMs:
        return "primitiveCompactSpanMs";
    case StagePrimitiveCompactThreadMs:
        return "primitiveCompactThreadMs";
    case StagePrimitiveCompactCalls:
        return "primitiveCompactCalls";
    case StageJTFWarmupJoinAugment:
        return "JTF-WarmupJoinAugment";
    case StageJTFWarmupJoinFillDim:
        return "JTF-WarmupJoinFillDim";
    case StageJTFWarmupJoinExpandDetail:
        return "JTF-WarmupJoinExpand";
    case StageJTFWarmupJoinAlign:
        return "JTF-WarmupJoinAlign";
    case StageJTFWarmupJoinResult:
        return "JTF-WarmupJoinResult";
    case StagePosjCDBaselineJTFPosjEQ:
        return "PosjCDBaselineJTFPosjEQ";
    case StagePosjCDBaselineDegree:
        return "PosjCDBaselineDegree";
    case StagePosjCDBaselineOIDA:
        return "PosjCDBaselineOIDA";
    case StagePosjCDBaselinePredicate:
        return "PosjCDBaselinePredicate";
    case StagePosjCDBaselineCompact:
        return "PosjCDBaselineCompact";
    case StagePosjCDSeqTotal:
        return "PosjCDSeqTotal";
    case StagePosjCDSeqUp:
        return "PosjCDSeqUp";
    case StagePosjCDSeqDown:
        return "PosjCDSeqDown";
    case StagePosjCDSeqJoin:
        return "PosjCDSeqJoin";
    case StagePosjCDSeqPredicate:
        return "PosjCDSeqPredicate";
    case StagePosjCDSeqCompact:
        return "PosjCDSeqCompact";
    case StagePosjDDBaselineJTFPosjEQ:
        return "PosjDDBaselineJTFPosjEQ";
    case StagePosjDDBaselineDegree:
        return "PosjDDBaselineDegree";
    case StagePosjDDBaselineOIDA:
        return "PosjDDBaselineOIDA";
    case StagePosjDDBaselinePredicate:
        return "PosjDDBaselinePredicate";
    case StagePosjDDBaselineCompact:
        return "PosjDDBaselineCompact";
    case StagePosjDDSeqTotal:
        return "PosjDDSeqTotal";
    case StagePosjDDSeqUp:
        return "PosjDDSeqUp";
    case StagePosjDDSeqDown:
        return "PosjDDSeqDown";
    case StagePosjDDSeqJoin:
        return "PosjDDSeqJoin";
    case StagePosjDDSeqPredicate:
        return "PosjDDSeqPredicate";
    case StagePosjDDSeqCompact:
        return "PosjDDSeqCompact";
    default:
        return "stage";
    }
}

vector<int> parseThreadList(const string &text)
{
    vector<int> values;
    std::stringstream ss(text);
    string item;
    while (std::getline(ss, item, ','))
    {
        int v = std::atoi(item.c_str());
        if (v > 0)
            values.push_back(v);
    }
    return values;
}

int makeRandomSeed()
{
    std::random_device rd;
    int seed = (int)(rd() & 0x7fffffff);
    return seed == 0 ? 1 : seed;
}

Table randomTable(std::mt19937 &rng, int rows, int keyRange, int valueRange)
{
    std::uniform_int_distribution<int> keyDist(1, keyRange);
    std::uniform_int_distribution<int> valueDist(0, valueRange);
    Table table;
    table.reserve(rows);
    for (int i = 0; i < rows; ++i)
        table.push_back({i, keyDist(rng), valueDist(rng)});
    return table;
}

vector<Table> makeStarDataset(const Config &cfg, int seedOffset)
{
    std::mt19937 rng(cfg.seed + seedOffset);
    return {
        randomTable(rng, cfg.rowsPerTable, cfg.keyRange, cfg.valueRange),
        randomTable(rng, cfg.rowsPerTable, cfg.keyRange, cfg.valueRange),
        randomTable(rng, cfg.rowsPerTable, cfg.keyRange, cfg.valueRange),
    };
}

vector<Table> makeStarDataset(const Config &cfg, int seedOffset, int childCount)
{
    std::mt19937 rng(cfg.seed + seedOffset);
    vector<Table> tables;
    tables.reserve(childCount + 1);
    for (int relation = 0; relation <= childCount; ++relation)
        tables.push_back(randomTable(rng, cfg.rowsPerTable, cfg.keyRange, cfg.valueRange));
    return tables;
}

vector<Table> makeDDDataset(const Config &cfg, int seedOffset)
{
    std::mt19937 rng(cfg.seed + seedOffset);
    return {
        randomTable(rng, cfg.rowsPerTable, cfg.keyRange, cfg.valueRange),
        randomTable(rng, cfg.rowsPerTable, cfg.keyRange, cfg.valueRange),
        randomTable(rng, cfg.rowsPerTable, cfg.keyRange, cfg.valueRange),
        randomTable(rng, cfg.rowsPerTable, cfg.keyRange, cfg.valueRange),
    };
}

long long jtfPosjEQExactRows(const vector<Table> &tables,
                         const vector<int> &parent,
                         const vector<int> &joinColInParent,
                         const vector<int> &joinColInChild)
{
    vector<vector<int>> degree = JTFPosjEQDegrees(tables, 0, parent,
                                              joinColInParent,
                                              joinColInChild);
    if (degree.size() < 2)
        return 0;

    long long rows = 0;
    for (int u = 0; u < (int)tables[0].size(); ++u)
    {
        long long product = 1;
        for (int c = 1; c < (int)degree.size(); ++c)
            product *= degree[c][u];
        rows += product;
    }
    return rows;
}

long long sumDeltaRows(const PosjDDStats &stats)
{
    long long rows = 0;
    for (int v : stats.delta)
        rows += v;
    return rows;
}

string scaleLabel(const string &scale)
{
    string label = "sf_";
    for (char ch : scale)
        label.push_back(ch == '.' ? 'p' : ch);
    return label;
}

int relationNumber(const std::filesystem::path &path)
{
    string name = path.filename().string();
    if (name.empty() || name[0] != 'R')
        return 0;
    int value = 0;
    for (int i = 1; i < (int)name.size() && std::isdigit((unsigned char)name[i]); ++i)
        value = value * 10 + (name[i] - '0');
    return value;
}

string defaultProjectedRoot(const string &scheme)
{
    if (scheme == "JTF-PosjEQ")
        return "tpcds/jtf_posjeq_projected";
    if (scheme == "PosjCD")
        return "tpcds/posjcd_projected";
    if (scheme == "PosjDD")
        return "tpcds/posjdd_projected";
    return "";
}

std::filesystem::path projectedDir(const Config &cfg)
{
    if (!cfg.dataDir.empty())
        return std::filesystem::path(cfg.dataDir);
    string root = cfg.projectedRoot.empty() ? defaultProjectedRoot(cfg.scheme) : cfg.projectedRoot;
    return std::filesystem::path(root) / cfg.query / scaleLabel(cfg.scale);
}

bool isQ27ProjectedInput(const Config &cfg, const std::filesystem::path &dir)
{
    return cfg.query == "q27" ||
           dir.filename().string() == "q27" ||
           dir.parent_path().filename().string() == "q27";
}

Table loadTableFile(const std::filesystem::path &path)
{
    std::ifstream in(path);
    if (!in)
    {
        std::cerr << "Cannot open table file: " << path.string() << "\n";
        std::exit(1);
    }

    Table table;
    string line;
    while (std::getline(in, line))
    {
        std::stringstream ss(line);
        vector<int> row;
        int value = 0;
        while (ss >> value)
            row.push_back(value);
        if (!row.empty())
            table.push_back(std::move(row));
    }
    if (table.empty())
    {
        std::cerr << "Empty table file: " << path.string() << "\n";
        std::exit(1);
    }
    return table;
}

long long loadExpectedRows(const std::filesystem::path &dir)
{
    std::ifstream in(dir / "expected.txt");
    long long expected = -1;
    if (in)
        in >> expected;
    return expected;
}

long long loadStatsLong(const std::filesystem::path &dir, const string &key)
{
    std::ifstream in(dir / "stats.txt");
    string line;
    const string prefix = key + "=";
    while (std::getline(in, line))
    {
        if (line.rfind(prefix, 0) == 0)
            return std::atoll(line.substr(prefix.size()).c_str());
    }
    return -1;
}

string loadStatsString(const std::filesystem::path &dir, const string &key)
{
    std::ifstream in(dir / "stats.txt");
    string line;
    const string prefix = key + "=";
    while (std::getline(in, line))
        if (line.rfind(prefix, 0) == 0)
            return line.substr(prefix.size());
    return "";
}

void printProjectedCardinalityStats(const std::filesystem::path &dir)
{
    long long z = loadStatsLong(dir, "equality_rows");
    long long zPhi = loadStatsLong(dir, "comparison_rows");
    if (z >= 0 || zPhi >= 0)
    {
        std::cout << "cardinality:";
        if (z >= 0)
            std::cout << " Z=" << z;
        if (zPhi >= 0)
            std::cout << " Z_phi=" << zPhi;
        std::cout << "\n";
    }
}

vector<Table> loadProjectedTables(const std::filesystem::path &dir)
{
    if (!std::filesystem::exists(dir))
    {
        std::cerr << "Projected data directory does not exist: " << dir.string() << "\n";
        std::exit(1);
    }

    vector<std::filesystem::path> files;
    for (const auto &entry : std::filesystem::directory_iterator(dir))
    {
        if (entry.is_regular_file() && entry.path().extension() == ".tbl")
            files.push_back(entry.path());
    }
    std::sort(files.begin(), files.end(), [](const auto &a, const auto &b) {
        int ra = relationNumber(a);
        int rb = relationNumber(b);
        if (ra != rb)
            return ra < rb;
        return a.filename().string() < b.filename().string();
    });
    if (files.empty())
    {
        std::cerr << "No R*.tbl files found in: " << dir.string() << "\n";
        std::exit(1);
    }

    vector<Table> tables;
    tables.reserve(files.size());
    for (const auto &file : files)
        tables.push_back(loadTableFile(file));
    return tables;
}

vector<int> tableWidths(const vector<Table> &tables)
{
    vector<int> widths;
    widths.reserve(tables.size());
    for (const Table &table : tables)
        widths.push_back(table.empty() ? 0 : (int)table[0].size());
    return widths;
}

void printUsage(const char *prog)
{
    std::cout
        << "Usage: " << prog << " [-JTF-PosjEQ|-PosjCD|-PosjDD|--all]\n"
        << "  [-t N] [--thread-sweep [1,2,4,8,16]] [--rows N] [--key-range N]\n"
        << "  [--value-range N] [--seed N|random] [--repeats N]\n"
        << "  [--dataset-count N] [--children N] [--sgx]\n"
        << "  [--stage-profile] [--verbose-profile] [--memory-scheme posjcd|posjdd|jtf-posjeq]\n"
        << "  [--jtf-posjeq-only]\n"
        << "  [--query q12] [--scale 1] [--data-dir projected_dir]\n"
        << "  [--projected-root tpcds/jtf_posjeq_projected] [-branch 1|2|3|4]\n\n"
        << "Modes:\n"
        << "  -JTF-PosjEQ    Algorithm 2. Runs JTF-PosjEQ vs JTF-Warmup vs JTF-MWJ on one dataset,\n"
        << "            or JTF-PosjEQ only when --thread-sweep is provided.\n"
        << "  -PosjCD  Algorithm 3. Uses -t for one thread count; add --thread-sweep for a thread sweep.\n"
        << "  -PosjDD  Algorithms 4/5. Uses -t for one thread count; add --thread-sweep for a thread sweep.\n\n"
        << "Projected query names:\n"
        << "  JTF-PosjEQ final:   q12, q27, q91, q99\n"
        << "  Q27 branch:    -branch N uses the first N Q27 join branches; default is 4.\n"
        << "  PosjCD final: q7, q45, q18\n"
        << "  PosjDD final: q83, q95, q81\n"
        << "  Legacy projected queries remain available in their existing directories.\n";
}

Config parseArgs(int argc, char **argv)
{
    Config cfg;
    for (int i = 1; i < argc; ++i)
    {
        string arg = argv[i];
        if (arg == "-JTF-PosjEQ" || arg == "-JTF-PosjEQ")
        {
            cfg.scheme = "JTF-PosjEQ";
            cfg.schemeExplicit = true;
        }
        else if (arg == "-PosjCD" || arg == "-PosjCD")
        {
            cfg.scheme = "PosjCD";
            cfg.schemeExplicit = true;
        }
        else if (arg == "-PosjDD" || arg == "-PosjDD")
        {
            cfg.scheme = "PosjDD";
            cfg.schemeExplicit = true;
        }
        else if (arg == "--all")
        {
            if (!cfg.schemeExplicit)
                cfg.scheme = "all";
        }
        else if (arg == "--threads" && i + 1 < argc)
            cfg.threads = parseThreadList(argv[++i]);
        else if (arg == "--thread-sweep")
        {
            cfg.threadSweep = true;
            if (i + 1 < argc && argv[i + 1][0] != '-')
                cfg.threads = parseThreadList(argv[++i]);
        }
        else if (arg == "-t" && i + 1 < argc)
        {
            cfg.compareThreads = std::atoi(argv[++i]);
            cfg.compareThreadsExplicit = true;
        }
        else if (arg == "--rows" && i + 1 < argc)
            cfg.rowsPerTable = std::atoi(argv[++i]);
        else if (arg == "--key-range" && i + 1 < argc)
            cfg.keyRange = std::atoi(argv[++i]);
        else if (arg == "--value-range" && i + 1 < argc)
            cfg.valueRange = std::atoi(argv[++i]);
        else if (arg == "--repeats" && i + 1 < argc)
            cfg.repeats = std::atoi(argv[++i]);
        else if (arg == "--dataset-count" && i + 1 < argc)
            cfg.datasetCount = std::atoi(argv[++i]);
        else if (arg == "--children" && i + 1 < argc)
            cfg.childCount = std::atoi(argv[++i]);
        else if (arg == "--sgx")
            cfg.syntheticSgx = true;
        else if (arg == "--jtf-posjeq-only")
            cfg.jtfPosjEQOnly = true;
        else if (arg == "--memory-profile")
        {
            cfg.memoryProfile = true;
            cfg.stageProfile = true;
        }
        else if (arg == "--memory-scheme" && i + 1 < argc)
        {
            cfg.memoryScheme = argv[++i];
            cfg.memoryProfile = true;
            cfg.stageProfile = true;
        }
        else if (arg == "--query" && i + 1 < argc)
            cfg.query = argv[++i];
        else if (arg == "--scale" && i + 1 < argc)
            cfg.scale = argv[++i];
        else if (arg == "--data-dir" && i + 1 < argc)
            cfg.dataDir = argv[++i];
        else if (arg == "--projected-root" && i + 1 < argc)
            cfg.projectedRoot = argv[++i];
        else if ((arg == "-branch" || arg == "--branch") && i + 1 < argc)
        {
            cfg.q27BranchCount = std::atoi(argv[++i]);
            cfg.q27BranchExplicit = true;
        }
        else if (arg == "--stage-profile")
            cfg.stageProfile = true;
        else if (arg == "--verbose-profile")
        {
            cfg.stageProfile = true;
            cfg.verboseProfile = true;
        }
        else if (arg == "--seed" && i + 1 < argc)
        {
            string seedArg = argv[++i];
            if (seedArg == "random")
            {
                cfg.seed = makeRandomSeed();
                cfg.randomSeed = true;
            }
            else
            {
                cfg.seed = std::atoi(seedArg.c_str());
            }
        }
        else if (arg == "-h" || arg == "--help")
        {
            printUsage(argv[0]);
            std::exit(0);
        }
        else
        {
            std::cerr << "Unknown or incomplete argument: " << arg << "\n";
            printUsage(argv[0]);
            std::exit(1);
        }
    }

    if (cfg.threads.empty())
        cfg.threads = {cfg.compareThreads};
    if (!cfg.compareThreadsExplicit)
        cfg.compareThreads = cfg.threads.back();
    if (cfg.compareThreads <= 0)
        cfg.compareThreads = cfg.threads.back();
    if (cfg.rowsPerTable <= 0 || cfg.keyRange <= 0 || cfg.valueRange <= 0 ||
        cfg.repeats <= 0 || cfg.datasetCount <= 0 || cfg.childCount <= 0)
    {
        std::cerr << "rows, key-range, value-range, repeats, dataset-count, and children must be positive.\n";
        std::exit(1);
    }
    if (cfg.scheme != "all" && cfg.scheme != "JTF-PosjEQ" &&
        cfg.scheme != "PosjCD" && cfg.scheme != "PosjDD")
    {
        std::cerr << "scheme must be all, JTF-PosjEQ, PosjCD, or PosjDD.\n";
        std::exit(1);
    }
    if ((!cfg.query.empty() || !cfg.dataDir.empty()) && cfg.scheme == "all")
    {
        std::cerr << "TPC-DS projected input requires one scheme: -JTF-PosjEQ, -PosjCD, or -PosjDD.\n";
        std::exit(1);
    }
    if (cfg.q27BranchExplicit && cfg.scheme != "JTF-PosjEQ")
    {
        std::cerr << "-branch is only valid for JTF-PosjEQ Q27 projected input.\n";
        std::exit(1);
    }
    if (cfg.q27BranchExplicit && cfg.query.empty() && cfg.dataDir.empty())
    {
        std::cerr << "-branch is only valid for projected Q27 input; use --query q27 or --data-dir.\n";
        std::exit(1);
    }
    if (cfg.q27BranchExplicit && (cfg.q27BranchCount < 1 || cfg.q27BranchCount > 4))
    {
        std::cerr << "-branch must be between 1 and 4.\n";
        std::exit(1);
    }
    if (cfg.memoryProfile && cfg.memoryScheme.empty())
    {
        std::cerr << "--memory-profile requires --memory-scheme posjcd|posjdd|jtf-posjeq.\n";
        std::exit(1);
    }
    if (!cfg.memoryScheme.empty() && cfg.memoryScheme != "posjcd" &&
        cfg.memoryScheme != "posjdd" &&
        cfg.memoryScheme != "jtf-posjeq")
    {
        std::cerr << "--memory-scheme must be posjcd, posjdd, or jtf-posjeq.\n";
        std::exit(1);
    }
    if (cfg.memoryProfile && cfg.scheme != "PosjCD" && cfg.scheme != "PosjDD")
    {
        std::cerr << "--memory-scheme is only valid with -PosjCD or -PosjDD projected input.\n";
        std::exit(1);
    }
    if (cfg.memoryProfile &&
        ((cfg.scheme == "PosjCD" && cfg.memoryScheme == "posjdd") ||
         (cfg.scheme == "PosjDD" && cfg.memoryScheme == "posjcd")))
    {
        std::cerr << "--memory-scheme must match the selected PosjCD or PosjDD input.\n";
        std::exit(1);
    }
    if (cfg.memoryProfile && cfg.query.empty() && cfg.dataDir.empty())
    {
        std::cerr << "--memory-scheme requires projected input via --query or --data-dir.\n";
        std::exit(1);
    }
    return cfg;
}

TimedRows runJTFPosjEQOnce(const vector<Table> &tables,
                       const vector<int> &parent,
                       const vector<int> &joinColInParent,
                       const vector<int> &joinColInChild,
                       const vector<int> &tableKeys,
                       int outputRows,
                       JTFPosjEQParts *parts)
{
    resetPrimitiveProfile();
    auto start = std::chrono::high_resolution_clock::now();
    Table out = JTFPosjEQ(tables, parent, 0, joinColInParent, joinColInChild,
                      tableKeys, std::max(1, outputRows));
    auto end = std::chrono::high_resolution_clock::now();

    if (parts)
    {
        parts->degreeMs = getLastJTFPosjEQDegreeMs();
        parts->oidaMs = getLastOIDAMs();
        parts->oida = getLastOIDATiming();
        parts->sortMs = getPrimitiveProfileMs(PrimitiveSort);
        parts->expandMs = getPrimitiveProfileMs(PrimitiveExpand);
        parts->compactMs = getPrimitiveProfileMs(PrimitiveCompact);
        parts->aggtreeMs = getPrimitiveProfileMs(PrimitiveAggtree);
    }
    return {elapsedMs(start, end), (long long)out.size()};
}

TimedRows runJTFWarmupOnce(const vector<Table> &tables,
                            const vector<int> &parent,
                            const vector<int> &joinColInParent,
                            const vector<int> &joinColInChild,
                            const vector<int> &tableKeys,
                            int outputRows)
{
    resetPrimitiveProfile();
    auto start = std::chrono::high_resolution_clock::now();
    vector<Table> working = tables;
    auto filtered = JTFWarmupFilter(working, parent, 0, joinColInParent,
                                   joinColInChild, tableKeys);
    int outSize = std::max(outputRows, (int)std::max<long long>(filtered.second, 1));
    Table out = JoinByJTFWarmup(filtered.first, parent, 0,
                                 joinColInParent, joinColInChild,
                                 tableKeys, outSize);
    auto end = std::chrono::high_resolution_clock::now();
    return {elapsedMs(start, end), (long long)out.size()};
}

TimedRows runJTFMWJOnce(const vector<Table> &tables,
                         const vector<int> &parent,
                         const vector<int> &joinColInParent,
                         const vector<int> &joinColInChild,
                         int outputRows)
{
    resetPrimitiveProfile();
    auto start = std::chrono::high_resolution_clock::now();
    Table out = JTFMWJ(tables, parent, 0, joinColInParent,
                            joinColInChild, std::max(1, outputRows));
    auto end = std::chrono::high_resolution_clock::now();
    return {elapsedMs(start, end), (long long)out.size()};
}

TimedRows runPosjCDOnce(const vector<Table> &tables,
                         const vector<PosjCDBranch> &branches,
                         CPParts *parts)
{
    resetPrimitiveProfile();
    auto start = std::chrono::high_resolution_clock::now();
    PosjCDFlatResult out = PosjCDFlat(tables, 0, branches);
    auto end = std::chrono::high_resolution_clock::now();
    if (parts)
    {
        parts->cp = getLastPosjCDTiming();
        parts->oida = getLastOIDATiming();
        parts->sortMs = getPrimitiveProfileMs(PrimitiveSort);
        parts->expandMs = getPrimitiveProfileMs(PrimitiveExpand);
        parts->compactMs = getPrimitiveProfileMs(PrimitiveCompact);
        parts->aggtreeMs = getPrimitiveProfileMs(PrimitiveAggtree);
    }
    return {elapsedMs(start, end), out.rows};
}

TimedRows runPosjDDOnce(const vector<Table> &tables,
                         const PosjDDPlan &plan,
                         DDParts *parts)
{
    resetPrimitiveProfile();
    auto start = std::chrono::high_resolution_clock::now();
    PosjDDStats stats = PosjDDDegrees(tables, 0, plan);
    PosjDDFlatResult out = OIDADDFlat(tables, 0, plan, stats);
    auto end = std::chrono::high_resolution_clock::now();
    if (parts)
    {
        parts->degreeMs = getLastPosjDDMs();
        parts->oida = getLastOIDADDTiming();
    }
    return {elapsedMs(start, end), out.rows};
}

template <typename Parts, typename Fn>
TimedRows bestOfRepeats(int repeats, Fn &&fn, Parts *bestParts)
{
    TimedRows best{std::numeric_limits<double>::max(), 0};
    Parts current{};
    for (int i = 0; i < repeats; ++i)
    {
        TimedRows result = fn(bestParts ? &current : nullptr);
        if (result.ms < best.ms)
        {
            best = result;
            if (bestParts)
                *bestParts = current;
        }
    }
    return best;
}

void printJTFPosjEQParts(const JTFPosjEQParts &p)
{
    std::cout << "    parts: degree=" << p.degreeMs
              << " ms  OIDA=" << p.oidaMs
              << " ms  prepare=" << p.oida.prepareMs
              << " ms  expand=" << p.oida.expandMs
              << " ms  materialize=" << p.oida.materializeMs << " ms\n"
              << "    primitives: sort=" << p.sortMs
              << " ms  expand=" << p.expandMs
              << " ms  compact=" << p.compactMs
              << " ms  aggtree=" << p.aggtreeMs << " ms\n";
}

void printCPParts(const CPParts &p)
{
    std::cout << "    parts: degree=" << p.cp.degreeMs
              << " ms  OIDA=" << p.cp.oidaMs
              << " ms  prepare=" << p.oida.prepareMs
              << " ms  expand=" << p.oida.expandMs
              << " ms  materialize=" << p.oida.materializeMs << " ms\n";
    for (int i = 0; i < (int)p.cp.branchDegreeMs.size(); ++i)
        std::cout << "      branch" << i << "-degree=" << p.cp.branchDegreeMs[i] << " ms\n";
    std::cout << "    primitives: sort=" << p.sortMs
              << " ms  expand=" << p.expandMs
              << " ms  compact=" << p.compactMs
              << " ms  aggtree=" << p.aggtreeMs << " ms\n";
}

void printDDParts(const DDParts &p)
{
    std::cout << "    parts: degree=" << p.degreeMs
              << " ms  expand=" << p.oida.expandMs
              << " ms  rank-build=" << p.oida.rankBuildMs
              << " ms  materialize=" << p.oida.materializeMs << " ms\n";
}

SgxTimedRows runSgxAcyclicJoinOnce(sgx_enclave_id_t eid,
                                   int threads,
                                   int mode,
                                   const vector<Table> &tables,
                                   const vector<int> &parent,
                                   const vector<int> &joinColInParent,
                                   const vector<int> &joinColInChild,
                                   const vector<int> &tableKeys,
                                   int outputRows,
                                   bool stageProfile,
                                   bool verboseProfile = false)
{
    FlatTables flat = flattenTables(tables);
    SgxTimedRows out;
    out.stageMs.assign(ProfileStageCount, 0.0);
    int rows = 0;
    int cols = 0;
    sgx_status_t ecallStatus = SGX_SUCCESS;

    auto start = std::chrono::high_resolution_clock::now();
    if (stageProfile)
    {
        if (verboseProfile)
            out.callStatus = AcyclicJoinRunProfile(
                eid, &ecallStatus, threads, mode, flat.data.data(),
                (int)flat.data.size(), flat.offsets.data(), flat.rows.data(),
                flat.cols.data(), (int)tables.size(),
                const_cast<int *>(parent.data()), 0,
                const_cast<int *>(joinColInParent.data()),
                const_cast<int *>(joinColInChild.data()),
                const_cast<int *>(tableKeys.data()), std::max(1, outputRows),
                0, 1.0, 1e-9, &rows, &cols, out.stageMs.data(),
                (int)out.stageMs.size());
        else
            out.callStatus = AcyclicJoinRunStageSummary(
                eid, &ecallStatus, threads, mode, flat.data.data(),
                (int)flat.data.size(), flat.offsets.data(), flat.rows.data(),
                flat.cols.data(), (int)tables.size(),
                const_cast<int *>(parent.data()), 0,
                const_cast<int *>(joinColInParent.data()),
                const_cast<int *>(joinColInChild.data()),
                const_cast<int *>(tableKeys.data()), std::max(1, outputRows),
                0, 1.0, 1e-9, &rows, &cols, out.stageMs.data(),
                (int)out.stageMs.size());
    }
    else
    {
        out.callStatus = AcyclicJoinRunSummary(
            eid,
            &ecallStatus,
            threads,
            mode,
            flat.data.data(),
            (int)flat.data.size(),
            flat.offsets.data(),
            flat.rows.data(),
            flat.cols.data(),
            (int)tables.size(),
            const_cast<int *>(parent.data()),
            0,
            const_cast<int *>(joinColInParent.data()),
            const_cast<int *>(joinColInChild.data()),
            const_cast<int *>(tableKeys.data()),
            std::max(1, outputRows),
            0,
            1.0,
            1e-9,
            &rows,
            &cols);
    }
    auto end = std::chrono::high_resolution_clock::now();

    out.ecallStatus = ecallStatus;
    out.ms = elapsedMs(start, end);
    out.rows = rows;
    out.cols = cols;
    return out;
}

SgxTimedRows runSgxPosjCDOnce(sgx_enclave_id_t eid,
                               int threads,
                               const vector<Table> &tables,
                               const vector<PosjCDBranch> &branches,
                               int baselineMode = 0,
                               int equalityRows = 0)
{
    FlatTables flat = flattenTables(tables);
    vector<int> child;
    vector<int> centerKey;
    vector<int> childKey;
    vector<int> centerValue;
    vector<int> childValue;
    vector<int> comparison;
    child.reserve(branches.size());
    centerKey.reserve(branches.size());
    childKey.reserve(branches.size());
    centerValue.reserve(branches.size());
    childValue.reserve(branches.size());
    comparison.reserve(branches.size());
    for (const PosjCDBranch &branch : branches)
    {
        child.push_back(branch.child);
        centerKey.push_back(branch.centerKeyCol);
        childKey.push_back(branch.childKeyCol);
        centerValue.push_back(branch.centerValueCol);
        childValue.push_back(branch.childValueCol);
        comparison.push_back((int)branch.comparison);
    }

    SgxTimedRows out;
    out.stageMs.assign(ProfileStageCount, 0.0);
    int rows = 0;
    int cols = 0;
    sgx_status_t ecallStatus = SGX_SUCCESS;

    auto start = std::chrono::high_resolution_clock::now();
    if (baselineMode == 1)
        out.callStatus = PosjCDBaselineRunStageSummary(
            eid, &ecallStatus, threads, flat.data.data(), (int)flat.data.size(),
            flat.offsets.data(), flat.rows.data(), flat.cols.data(), (int)tables.size(), 0,
            child.empty() ? nullptr : child.data(),
            centerKey.empty() ? nullptr : centerKey.data(),
            childKey.empty() ? nullptr : childKey.data(),
            centerValue.empty() ? nullptr : centerValue.data(),
            childValue.empty() ? nullptr : childValue.data(),
            comparison.empty() ? nullptr : comparison.data(), (int)branches.size(),
            &rows, &cols, &out.heapEntryLiveBytes, &out.heapPeakLiveBytes,
            &out.heapEndLiveBytes, &out.heapAllocationCount,
            out.stageMs.data(), (int)out.stageMs.size());
    else if (baselineMode == 2)
        out.callStatus = PosjCDSeqBaselineRunStageSummary(
            eid, &ecallStatus, threads, flat.data.data(), (int)flat.data.size(),
            flat.offsets.data(), flat.rows.data(), flat.cols.data(), (int)tables.size(), 0,
            child.empty() ? nullptr : child.data(),
            centerKey.empty() ? nullptr : centerKey.data(),
            childKey.empty() ? nullptr : childKey.data(),
            centerValue.empty() ? nullptr : centerValue.data(),
            childValue.empty() ? nullptr : childValue.data(),
            comparison.empty() ? nullptr : comparison.data(), (int)branches.size(),
            equalityRows, &rows, &cols, out.stageMs.data(), (int)out.stageMs.size());
    else
        out.callStatus = PosjCDRunStageSummary(
            eid, &ecallStatus, threads, flat.data.data(), (int)flat.data.size(),
            flat.offsets.data(), flat.rows.data(), flat.cols.data(), (int)tables.size(), 0,
            child.empty() ? nullptr : child.data(),
            centerKey.empty() ? nullptr : centerKey.data(),
            childKey.empty() ? nullptr : childKey.data(),
            centerValue.empty() ? nullptr : centerValue.data(),
            childValue.empty() ? nullptr : childValue.data(),
            comparison.empty() ? nullptr : comparison.data(), (int)branches.size(),
            &rows, &cols, &out.heapEntryLiveBytes, &out.heapPeakLiveBytes,
            &out.heapEndLiveBytes, &out.heapAllocationCount,
            out.stageMs.data(), (int)out.stageMs.size());
    auto end = std::chrono::high_resolution_clock::now();

    out.ecallStatus = ecallStatus;
    out.ms = elapsedMs(start, end);
    out.rows = rows;
    out.cols = cols;
    return out;
}

SgxTimedRows runSgxPosjDDOnce(sgx_enclave_id_t eid,
                               int threads,
                               const vector<Table> &tables,
                               const PosjDDPlan &plan,
                               int baselineMode = 0,
                               int equalityRows = 0)
{
    FlatTables flat = flattenTables(tables);
    vector<int> ordinaryChild;
    vector<int> ordinaryCenterKey;
    vector<int> ordinaryChildKey;
    ordinaryChild.reserve(plan.ordinaryBranches.size());
    ordinaryCenterKey.reserve(plan.ordinaryBranches.size());
    ordinaryChildKey.reserve(plan.ordinaryBranches.size());
    for (const PosjDDBranch &branch : plan.ordinaryBranches)
    {
        ordinaryChild.push_back(branch.child);
        ordinaryCenterKey.push_back(branch.centerKeyCol);
        ordinaryChildKey.push_back(branch.childKeyCol);
    }

    SgxTimedRows out;
    out.stageMs.assign(ProfileStageCount, 0.0);
    int rows = 0;
    int cols = 0;
    sgx_status_t ecallStatus = SGX_SUCCESS;

    auto start = std::chrono::high_resolution_clock::now();
    auto callMain = [&]() {
        return PosjDDRunStageSummary(
        eid, &ecallStatus, threads,
        flat.data.data(),
        (int)flat.data.size(),
        flat.offsets.data(),
        flat.rows.data(),
        flat.cols.data(),
        (int)tables.size(),
        0,
        plan.pair.leftChild,
        plan.pair.rightChild,
        plan.pair.centerKeyCol,
        plan.pair.rightCenterKeyCol,
        plan.pair.leftKeyCol,
        plan.pair.rightKeyCol,
        plan.pair.leftValueCol,
        plan.pair.rightValueCol,
        (int)plan.pair.comparison,
        ordinaryChild.empty() ? nullptr : ordinaryChild.data(),
        ordinaryCenterKey.empty() ? nullptr : ordinaryCenterKey.data(),
        ordinaryChildKey.empty() ? nullptr : ordinaryChildKey.data(),
        (int)plan.ordinaryBranches.size(),
        &rows,
        &cols,
        &out.heapEntryLiveBytes,
        &out.heapPeakLiveBytes,
        &out.heapEndLiveBytes,
        &out.heapAllocationCount,
        out.stageMs.data(),
        (int)out.stageMs.size());
    };
    auto callJTFPosjEQBaseline = [&]() {
        return PosjDDBaselineRunStageSummary(
        eid, &ecallStatus, threads, flat.data.data(), (int)flat.data.size(),
        flat.offsets.data(), flat.rows.data(), flat.cols.data(), (int)tables.size(), 0,
        plan.pair.leftChild, plan.pair.rightChild, plan.pair.centerKeyCol,
        plan.pair.rightCenterKeyCol, plan.pair.leftKeyCol, plan.pair.rightKeyCol,
        plan.pair.leftValueCol, plan.pair.rightValueCol, (int)plan.pair.comparison,
        ordinaryChild.empty() ? nullptr : ordinaryChild.data(),
        ordinaryCenterKey.empty() ? nullptr : ordinaryCenterKey.data(),
        ordinaryChildKey.empty() ? nullptr : ordinaryChildKey.data(),
        (int)plan.ordinaryBranches.size(), &rows, &cols,
        &out.heapEntryLiveBytes, &out.heapPeakLiveBytes,
        &out.heapEndLiveBytes, &out.heapAllocationCount,
        out.stageMs.data(), (int)out.stageMs.size());
    };
    auto callSeqBaseline = [&]() {
        return PosjDDSeqBaselineRunStageSummary(
        eid, &ecallStatus, threads, flat.data.data(), (int)flat.data.size(),
        flat.offsets.data(), flat.rows.data(), flat.cols.data(), (int)tables.size(), 0,
        plan.pair.leftChild, plan.pair.rightChild, plan.pair.centerKeyCol,
        plan.pair.rightCenterKeyCol, plan.pair.leftKeyCol, plan.pair.rightKeyCol,
        plan.pair.leftValueCol, plan.pair.rightValueCol, (int)plan.pair.comparison,
        ordinaryChild.empty() ? nullptr : ordinaryChild.data(),
        ordinaryCenterKey.empty() ? nullptr : ordinaryCenterKey.data(),
        ordinaryChildKey.empty() ? nullptr : ordinaryChildKey.data(),
        (int)plan.ordinaryBranches.size(), equalityRows, &rows, &cols,
        out.stageMs.data(), (int)out.stageMs.size());
    };
    if (baselineMode == 1)
        out.callStatus = callJTFPosjEQBaseline();
    else if (baselineMode == 2)
        out.callStatus = callSeqBaseline();
    else
        out.callStatus = callMain();
    auto end = std::chrono::high_resolution_clock::now();

    out.ecallStatus = ecallStatus;
    out.ms = elapsedMs(start, end);
    out.rows = rows;
    out.cols = cols;
    return out;
}

void printSgxStages(const SgxTimedRows &run)
{
    std::cout << "    enclave stages:";
    for (int i = 0; i < (int)run.stageMs.size(); ++i)
    {
        if (run.stageMs[i] == 0.0)
            continue;
        std::cout << " " << stageName(i) << "=" << run.stageMs[i];
    }
    std::cout << "\n";
}

double stageTime(const SgxTimedRows &run, int idx)
{
    if (idx < 0 || idx >= (int)run.stageMs.size())
        return 0.0;
    return run.stageMs[idx];
}

int primitivePhaseStageIndex(int phase, int kind)
{
    return StagePrimitivePhaseBase + phase * PrimitiveKindCount + kind;
}

double primitivePhaseTime(const SgxTimedRows &run, int phase, int kind)
{
    return stageTime(run, primitivePhaseStageIndex(phase, kind));
}

double usefulFullMs(const SgxTimedRows &run, std::initializer_list<int> stages)
{
    double sum = 0.0;
    for (int idx : stages)
        sum += stageTime(run, idx);
    if (sum > 0.0)
        return sum;
    if (stageTime(run, StageInsideTotal) > 0.0)
        return stageTime(run, StageInsideTotal);
    return run.ms;
}

double jtfPosjEQFullMs(const SgxTimedRows &run)
{
    double full = stageTime(run, StageJTFMWJUpFilter) + stageTime(run, StageJTFMWJ);
    if (full > 0.0)
        return full;
    return usefulFullMs(run, {StageCore1, StageCore2});
}

double jtfWarmupFullMs(const SgxTimedRows &run)
{
    double full = stageTime(run, StageJTFWarmupUpFilter) +
                  stageTime(run, StageJTFWarmupDownFilter) +
                  stageTime(run, StageJTFWarmupJoin);
    if (full > 0.0)
        return full;
    return usefulFullMs(run, {StageCore1, StageCore2});
}

double jtfMWJFullMs(const SgxTimedRows &run)
{
    double full = stageTime(run, StageJTFMWJUpFilter) +
                  stageTime(run, StageJTFMWJDownFilter) +
                  stageTime(run, StageJTFMWJ);
    if (full > 0.0)
        return full;
    return usefulFullMs(run, {StageCore1});
}

double posjSpecialFullMs(const SgxTimedRows &run)
{
    return usefulFullMs(run, {StageCore1, StageCore2});
}

void printProjectedRunProgress(const char *scheme, int threads, int repeat, int repeats)
{
    (void)scheme;
    (void)threads;
    (void)repeat;
    (void)repeats;
}

void printProjectedRunDone(const char *scheme, int threads, int repeat, int repeats,
                           const SgxTimedRows &run)
{
    (void)scheme;
    (void)threads;
    (void)repeat;
    (void)repeats;
    (void)run;
}

void printPrimitiveTotals(const char *label, const SgxTimedRows &run)
{
    std::cout << "  " << label << " primitives:"
              << " sort=" << stageTime(run, StagePrimitiveSort) << " ms"
              << "  expand=" << stageTime(run, StagePrimitiveExpand) << " ms"
              << "  compact=" << stageTime(run, StagePrimitiveCompact) << " ms"
              << "  aggtree=" << stageTime(run, StagePrimitiveAggtree) << " ms\n";
}

void printPrimitivePhaseRow(const char *label, const SgxTimedRows &run, int phase)
{
    double sort = primitivePhaseTime(run, phase, 0);
    double expand = primitivePhaseTime(run, phase, 1);
    double compact = primitivePhaseTime(run, phase, 2);
    double aggtree = primitivePhaseTime(run, phase, 3);
    if (sort == 0.0 && expand == 0.0 && compact == 0.0 && aggtree == 0.0)
        return;
    std::cout << "  " << label
              << ": sort=" << sort << " ms"
              << "  expand=" << expand << " ms"
              << "  compact=" << compact << " ms"
              << "  aggtree=" << aggtree << " ms\n";
}

void printJTFPosjEQComparisonSummary(const SgxTimedRows &jtfPosjEQ,
                                 const SgxTimedRows &jtfWarmup,
                                 const SgxTimedRows &jtfMWJ)
{
    double jtfPosjEQDegree = stageTime(jtfPosjEQ, StageJTFMWJUpFilter);
    double jtfPosjEQOIDA = stageTime(jtfPosjEQ, StageJTFMWJ);
    double jtfPosjEQFull = jtfPosjEQFullMs(jtfPosjEQ);

    double jtfWarmupUp = stageTime(jtfWarmup, StageJTFWarmupUpFilter);
    double jtfWarmupDown = stageTime(jtfWarmup, StageJTFWarmupDownFilter);
    double jtfWarmupJoin = stageTime(jtfWarmup, StageJTFWarmupJoin);
    double jtfWarmupCompare = jtfWarmupDown + jtfWarmupJoin;
    double jtfWarmupFull = jtfWarmupFullMs(jtfWarmup);

    double seqUp = stageTime(jtfMWJ, StageJTFMWJUpFilter);
    double seqDown = stageTime(jtfMWJ, StageJTFMWJDownFilter);
    double seqJoin = stageTime(jtfMWJ, StageJTFMWJ);
    double seqFull = jtfMWJFullMs(jtfMWJ);

    std::cout << "\nSummary:\n";
    std::cout << "  JTF-PosjEQ: degree=" << jtfPosjEQDegree
              << " ms  OIDA(total=" << jtfPosjEQOIDA
              << " ms, prepare=" << stageTime(jtfPosjEQ, StageJTFPosjEQPrepare)
              << " ms, expand=" << stageTime(jtfPosjEQ, StageJTFPosjEQExpand)
              << " ms, TopDown=" << stageTime(jtfPosjEQ, StageJTFPosjEQTopDown)
              << " ms)  full=" << jtfPosjEQFull
              << " ms\n";
    std::cout << "  JTF-Warmup: upFilter=" << jtfWarmupUp
              << " ms  downFilter=" << jtfWarmupDown
              << " ms  join=" << jtfWarmupJoin
              << " ms  full=" << jtfWarmupFull
              << " ms  compare=" << jtfWarmupCompare;
    if (jtfPosjEQFull > 0.0 && jtfWarmupFull > 0.0)
        std::cout << " ms  ratio=" << (jtfWarmupFull / jtfPosjEQFull) << "x";
    std::cout << "\n";
    double parJoinDetail = stageTime(jtfWarmup, StageJTFWarmupJoinAugment) +
                           stageTime(jtfWarmup, StageJTFWarmupJoinFillDim) +
                           stageTime(jtfWarmup, StageJTFWarmupJoinExpandDetail) +
                           stageTime(jtfWarmup, StageJTFWarmupJoinAlign) +
                           stageTime(jtfWarmup, StageJTFWarmupJoinResult);
    if (parJoinDetail > 0.0)
    {
        std::cout << "    JTF-Warmup.join detail: augment=" << stageTime(jtfWarmup, StageJTFWarmupJoinAugment)
                  << " ms  fillDim=" << stageTime(jtfWarmup, StageJTFWarmupJoinFillDim)
                  << " ms  expand=" << stageTime(jtfWarmup, StageJTFWarmupJoinExpandDetail)
                  << " ms  align=" << stageTime(jtfWarmup, StageJTFWarmupJoinAlign)
                  << " ms  result=" << stageTime(jtfWarmup, StageJTFWarmupJoinResult)
                  << " ms  accounted=" << parJoinDetail
                  << " ms  other=" << std::max(0.0, jtfWarmupJoin - parJoinDetail) << " ms\n";
    }
    std::cout << "  JTF-MWJ: upFilter=" << seqUp
              << " ms  downFilter=" << seqDown
              << " ms  join=" << seqJoin
              << " ms  full=" << seqFull;
    if (jtfPosjEQFull > 0.0 && seqFull > 0.0)
        std::cout << " ms  ratio=" << (seqFull / jtfPosjEQFull) << "x";
    std::cout << "\n";

    std::cout << "  Ratios:";
    if (jtfPosjEQFull > 0.0 && seqFull > 0.0)
        std::cout << " JTF-MWJ/JTF-PosjEQ=" << (seqFull / jtfPosjEQFull) << "x";
    if (jtfPosjEQFull > 0.0 && jtfWarmupFull > 0.0)
        std::cout << " JTF-Warmup/JTF-PosjEQ=" << (jtfWarmupFull / jtfPosjEQFull) << "x";
    if (jtfWarmupFull > 0.0 && seqFull > 0.0)
        std::cout << " JTF-MWJ/JTF-Warmup=" << (seqFull / jtfWarmupFull) << "x";
    std::cout << "\n";

    std::cout << "  Primitive totals:\n";
    printPrimitiveTotals("JTF-PosjEQ", jtfPosjEQ);
    printPrimitiveTotals("JTF-Warmup", jtfWarmup);
    printPrimitiveTotals("JTF-MWJ", jtfMWJ);

    std::cout << "  Primitive by stage:\n";
    printPrimitivePhaseRow("JTF-PosjEQ.degree", jtfPosjEQ, 0);
    printPrimitivePhaseRow("JTF-PosjEQ.OIDA", jtfPosjEQ, 1);
    printPrimitivePhaseRow("JTF-Warmup.upFilter", jtfWarmup, 3);
    printPrimitivePhaseRow("JTF-Warmup.downFilter", jtfWarmup, 4);
    printPrimitivePhaseRow("JTF-Warmup.join", jtfWarmup, 5);
    printPrimitivePhaseRow("JTF-MWJ.upFilter", jtfMWJ, 6);
    printPrimitivePhaseRow("JTF-MWJ.downFilter", jtfMWJ, 7);
    printPrimitivePhaseRow("JTF-MWJ.join", jtfMWJ, 8);
}

void printPosjCDComparisonSummary(const SgxTimedRows &posjCD,
                                   const SgxTimedRows &baseline,
                                   const SgxTimedRows &seqBaseline)
{
    double cpDegree = stageTime(posjCD, StageCore1);
    double cpOIDA = stageTime(posjCD, StageCore2);
    double cpFull = posjSpecialFullMs(posjCD);
    double baselineJTFPosjEQ = stageTime(baseline, StagePosjCDBaselineJTFPosjEQ);
    double baselinePredicate = stageTime(baseline, StagePosjCDBaselinePredicate);
    double baselineCompact = stageTime(baseline, StagePosjCDBaselineCompact);
    double baselineFull = posjSpecialFullMs(baseline);
    double seqFull = posjSpecialFullMs(seqBaseline);

    std::cout << "\nSummary:\n";
    std::cout << "  PosjCD: degree=" << cpDegree
              << " ms  OIDA(total=" << cpOIDA
              << " ms, prepare=" << stageTime(posjCD, StageJTFPosjEQPrepare)
              << " ms, expand=" << stageTime(posjCD, StageJTFPosjEQExpand)
              << " ms, materialize=" << stageTime(posjCD, StageJTFPosjEQTopDown)
              << " ms)  full=" << cpFull << " ms\n";
    std::cout << "  JTF-PosjEQ+Compact: JTF-PosjEQ(total=" << baselineJTFPosjEQ
              << " ms, degree=" << stageTime(baseline, StagePosjCDBaselineDegree)
              << " ms, OIDA=" << stageTime(baseline, StagePosjCDBaselineOIDA)
              << " ms)  predicate=" << baselinePredicate
              << " ms  compact=" << baselineCompact
              << " ms  full=" << baselineFull << " ms";
    if (cpFull > 0.0)
        std::cout << "  ratio=" << (baselineFull / cpFull) << "x";
    std::cout << "\n";
    std::cout << "  JTF-MWJ+Compact: JTF-MWJ(total="
              << stageTime(seqBaseline, StagePosjCDSeqTotal)
              << " ms, up=" << stageTime(seqBaseline, StagePosjCDSeqUp)
              << " ms, down=" << stageTime(seqBaseline, StagePosjCDSeqDown)
              << " ms, join=" << stageTime(seqBaseline, StagePosjCDSeqJoin)
              << " ms)  predicate=" << stageTime(seqBaseline, StagePosjCDSeqPredicate)
              << " ms  compact=" << stageTime(seqBaseline, StagePosjCDSeqCompact)
              << " ms  full=" << seqFull << " ms";
    if (cpFull > 0.0)
        std::cout << "  ratio=" << (seqFull / cpFull) << "x";
    std::cout << "\n";

    std::cout << "  Critical-path primitive totals:\n";
    printPrimitiveTotals("PosjCD", posjCD);
    printPrimitiveTotals("JTF-PosjEQ+Compact", baseline);
    printPrimitiveTotals("JTF-MWJ+Compact", seqBaseline);
    std::cout << "  Critical-path primitive by stage:\n";
    printPrimitivePhaseRow("PosjCD.degree", posjCD, 9);
    printPrimitivePhaseRow("PosjCD.OIDA", posjCD, 10);
    printPrimitivePhaseRow("JTF-PosjEQ+Compact.JTF-PosjEQ.degree", baseline, 11);
    printPrimitivePhaseRow("JTF-PosjEQ+Compact.JTF-PosjEQ.OIDA", baseline, 12);
    printPrimitivePhaseRow("JTF-PosjEQ+Compact.compact", baseline, 13);
    printPrimitivePhaseRow("JTF-MWJ+Compact.upFilter", seqBaseline, 14);
    printPrimitivePhaseRow("JTF-MWJ+Compact.downFilter", seqBaseline, 15);
    printPrimitivePhaseRow("JTF-MWJ+Compact.join", seqBaseline, 16);
    printPrimitivePhaseRow("JTF-MWJ+Compact.compact", seqBaseline, 17);
}

void printPosjDDComparisonSummary(const SgxTimedRows &posjDD,
                                   const SgxTimedRows &baseline,
                                   const SgxTimedRows &seqBaseline)
{
    double ddFull = posjSpecialFullMs(posjDD);
    double baselineFull = posjSpecialFullMs(baseline);
    double seqFull = posjSpecialFullMs(seqBaseline);
    std::cout << "\nSummary:\n";
    std::cout << "  PosjDD: degree=" << stageTime(posjDD, StageCore1)
              << " ms  OIDA(total=" << stageTime(posjDD, StageCore2)
              << " ms, expand=" << stageTime(posjDD, StageJTFMWJDownFilter)
              << " ms)  full=" << ddFull << " ms\n";
    std::cout << "  JTF-PosjEQ+Compact: JTF-PosjEQ(total="
              << stageTime(baseline, StagePosjDDBaselineJTFPosjEQ)
              << " ms, degree=" << stageTime(baseline, StagePosjDDBaselineDegree)
              << " ms, OIDA=" << stageTime(baseline, StagePosjDDBaselineOIDA)
              << " ms)  predicate=" << stageTime(baseline, StagePosjDDBaselinePredicate)
              << " ms  compact=" << stageTime(baseline, StagePosjDDBaselineCompact)
              << " ms  full=" << baselineFull << " ms";
    if (ddFull > 0.0) std::cout << "  ratio=" << baselineFull / ddFull << "x";
    std::cout << "\n";
    std::cout << "  JTF-MWJ+Compact: JTF-MWJ(total="
              << stageTime(seqBaseline, StagePosjDDSeqTotal)
              << " ms, up=" << stageTime(seqBaseline, StagePosjDDSeqUp)
              << " ms, down=" << stageTime(seqBaseline, StagePosjDDSeqDown)
              << " ms, join=" << stageTime(seqBaseline, StagePosjDDSeqJoin)
              << " ms)  predicate=" << stageTime(seqBaseline, StagePosjDDSeqPredicate)
              << " ms  compact=" << stageTime(seqBaseline, StagePosjDDSeqCompact)
              << " ms  full=" << seqFull << " ms";
    if (ddFull > 0.0) std::cout << "  ratio=" << seqFull / ddFull << "x";
    std::cout << "\n";

    std::cout << "  Critical-path primitive totals:\n";
    printPrimitiveTotals("PosjDD", posjDD);
    printPrimitiveTotals("JTF-PosjEQ+Compact", baseline);
    printPrimitiveTotals("JTF-MWJ+Compact", seqBaseline);
    std::cout << "  Critical-path primitive by stage:\n";
    printPrimitivePhaseRow("PosjDD.degree", posjDD, 18);
    printPrimitivePhaseRow("PosjDD.OIDA", posjDD, 19);
    printPrimitivePhaseRow("JTF-PosjEQ+Compact.JTF-PosjEQ.degree", baseline, 20);
    printPrimitivePhaseRow("JTF-PosjEQ+Compact.JTF-PosjEQ.OIDA", baseline, 21);
    printPrimitivePhaseRow("JTF-PosjEQ+Compact.compact", baseline, 22);
    printPrimitivePhaseRow("JTF-MWJ+Compact.upFilter", seqBaseline, 23);
    printPrimitivePhaseRow("JTF-MWJ+Compact.downFilter", seqBaseline, 24);
    printPrimitivePhaseRow("JTF-MWJ+Compact.join", seqBaseline, 25);
    printPrimitivePhaseRow("JTF-MWJ+Compact.compact", seqBaseline, 26);
}

void makeStarPlan(int childCount,
                  vector<int> &parent,
                  vector<int> &joinColInParent,
                  vector<int> &joinColInChild)
{
    int tableCount = childCount + 1;
    parent.assign(tableCount, 0);
    joinColInParent.assign(tableCount, 1);
    joinColInChild.assign(tableCount, 1);
    parent[0] = -1;
    joinColInParent[0] = -1;
    joinColInChild[0] = -1;
}

void runSyntheticJTFPosjEQSGX(const Config &cfg)
{
    vector<Table> tables = makeStarDataset(cfg, 101, cfg.childCount);
    vector<int> parent;
    vector<int> joinColInParent;
    vector<int> joinColInChild;
    makeStarPlan(cfg.childCount, parent, joinColInParent, joinColInChild);
    vector<int> tableKeys = tableWidths(tables);
    long long exactRows64 = jtfPosjEQExactRows(tables, parent,
                                           joinColInParent, joinColInChild);
    if (exactRows64 <= 0 || exactRows64 > std::numeric_limits<int>::max())
    {
        std::cerr << "Synthetic SGX output size is unsuitable: " << exactRows64 << "\n";
        std::exit(1);
    }
    int exactRows = (int)exactRows64;

    sgx_enclave_id_t eid = createEnclave();
    if (cfg.threadSweep)
    {
        std::cout << "\n[JTF-PosjEQ synthetic star thread sweep: SGX ECALL]\n";
        std::cout << "scheme,threads,full_ms,rows,rows_check\n";
        for (int threads : cfg.threads)
        {
            SgxTimedRows best;
            for (int repeat = 0; repeat < cfg.repeats; ++repeat)
            {
                SgxTimedRows current = runSgxAcyclicJoinOnce(
                    eid, threads, ModeJTFPosjEQ, tables, parent,
                    joinColInParent, joinColInChild, tableKeys, exactRows,
                    cfg.stageProfile, cfg.verboseProfile);
                if (repeat == 0 || current.ms < best.ms)
                    best = std::move(current);
            }
            if (best.callStatus != SGX_SUCCESS || best.ecallStatus != SGX_SUCCESS)
            {
                std::cerr << "JTF-PosjEQ SGX failed during thread sweep\n";
                sgx_destroy_enclave(eid);
                std::exit(1);
            }
            std::cout << "JTF-PosjEQ," << threads << "," << jtfPosjEQFullMs(best) << ","
                      << best.rows << "," << (best.rows == exactRows ? "OK" : "DIFF") << "\n";
        }
        sgx_destroy_enclave(eid);
        return;
    }

    auto bestRun = [&](int mode) {
        SgxTimedRows best;
        for (int repeat = 0; repeat < cfg.repeats; ++repeat)
        {
            SgxTimedRows current = runSgxAcyclicJoinOnce(
                eid, cfg.compareThreads, mode, tables, parent,
                joinColInParent, joinColInChild, tableKeys, exactRows,
                cfg.stageProfile, cfg.verboseProfile);
            if (repeat == 0 || current.ms < best.ms)
                best = std::move(current);
        }
        return best;
    };

    SgxTimedRows jtfPosjEQ = bestRun(ModeJTFPosjEQ);
    SgxTimedRows jtfWarmup = bestRun(ModeJTFWarmup);
    SgxTimedRows jtfMWJ = bestRun(ModeJTFMWJ);
    auto requireSuccess = [&](const char *name, const SgxTimedRows &run) {
        if (run.callStatus == SGX_SUCCESS && run.ecallStatus == SGX_SUCCESS)
            return;
        std::cerr << name << " SGX failed: call=" << std::hex << run.callStatus
                  << " (" << sgxStatusName(run.callStatus) << ") return="
                  << run.ecallStatus << " (" << sgxStatusName(run.ecallStatus)
                  << ")" << std::dec << "\n";
        sgx_destroy_enclave(eid);
        std::exit(1);
    };
    requireSuccess("JTF-PosjEQ", jtfPosjEQ);
    requireSuccess("JTF-Warmup", jtfWarmup);
    requireSuccess("JTF-MWJ", jtfMWJ);

    std::cout << "\n[JTF-PosjEQ synthetic star: SGX ECALL]\n";
    std::cout << "children=" << cfg.childCount
              << " rows/table=" << cfg.rowsPerTable
              << " keyRange=" << cfg.keyRange
              << " exactRows=" << exactRows
              << " threads=" << cfg.compareThreads << "\n";
    double jtfPosjEQFull = jtfPosjEQFullMs(jtfPosjEQ);
    double jtfWarmupFull = jtfWarmupFullMs(jtfWarmup);
    double seqFull = jtfMWJFullMs(jtfMWJ);
    std::cout << "scheme,full_ms,rows,rows_check\n";
    std::cout << "JTF-PosjEQ," << jtfPosjEQFull << "," << jtfPosjEQ.rows << ","
              << (jtfPosjEQ.rows == exactRows ? "OK" : "DIFF") << "\n";
    std::cout << "JTF-Warmup," << jtfWarmupFull << "," << jtfWarmup.rows << ","
              << (jtfWarmup.rows == exactRows ? "OK" : "DIFF") << "\n";
    std::cout << "JTF-MWJ," << seqFull << "," << jtfMWJ.rows << ","
              << (jtfMWJ.rows == exactRows ? "OK" : "DIFF") << "\n";
    if (jtfPosjEQFull > 0.0)
        std::cout << "Ratios: JTF-Warmup/JTF-PosjEQ=" << jtfWarmupFull / jtfPosjEQFull
                  << "x JTF-MWJ/JTF-PosjEQ=" << seqFull / jtfPosjEQFull << "x\n";
    if (cfg.stageProfile)
        printJTFPosjEQComparisonSummary(jtfPosjEQ, jtfWarmup, jtfMWJ);
    sgx_destroy_enclave(eid);
}

void runJTFPosjEQBenchmarks(const Config &cfg)
{
    if (cfg.syntheticSgx)
    {
        runSyntheticJTFPosjEQSGX(cfg);
        return;
    }

    vector<Table> tables = makeStarDataset(cfg, 101, cfg.childCount);
    vector<int> parent;
    vector<int> joinColInParent;
    vector<int> joinColInChild;
    makeStarPlan(cfg.childCount, parent, joinColInParent, joinColInChild);
    vector<int> tableKeys = tableWidths(tables);
    long long exactRows64 = jtfPosjEQExactRows(tables, parent,
                                           joinColInParent, joinColInChild);
    if (exactRows64 <= 0 || exactRows64 > std::numeric_limits<int>::max())
    {
        std::cerr << "Synthetic output size is unsuitable: " << exactRows64 << "\n";
        std::exit(1);
    }
    int exactRows = (int)exactRows64;

    if (cfg.threadSweep)
    {
        std::cout << "\n[JTF-PosjEQ same-dataset thread sweep]\n";
        std::cout << "scheme,threads,ms,rows,rows_check\n";
        for (int threads : cfg.threads)
        {
            omp_set_num_threads(threads);
            JTFPosjEQParts parts;
            TimedRows result = bestOfRepeats<JTFPosjEQParts>(
                cfg.repeats,
                [&](JTFPosjEQParts *p) {
                    return runJTFPosjEQOnce(tables, parent, joinColInParent,
                                        joinColInChild, tableKeys, exactRows, p);
                },
                &parts);
            std::cout << "JTF-PosjEQ," << threads << "," << result.ms << ","
                      << result.rows << "," << (result.rows == exactRows ? "OK" : "DIFF") << "\n";
            if (cfg.stageProfile)
                printJTFPosjEQParts(parts);
        }
        return;
    }

    std::cout << "\n[JTF-PosjEQ same-dataset comparison]\n";
    std::cout << "datasetSeed=" << cfg.seed + 101
              << " rows/table=" << cfg.rowsPerTable
              << " keyRange=" << cfg.keyRange
              << " exactRows=" << exactRows
              << " children=" << cfg.childCount
              << " threads=" << cfg.compareThreads << "\n";
    std::cout << "scheme,threads,ms,rows,rows_check\n";

    omp_set_num_threads(cfg.compareThreads);
    JTFPosjEQParts jtfPosjEQParts;
    TimedRows jtfPosjEQ = bestOfRepeats<JTFPosjEQParts>(
        cfg.repeats,
        [&](JTFPosjEQParts *p) {
            return runJTFPosjEQOnce(tables, parent, joinColInParent,
                                joinColInChild, tableKeys, exactRows, p);
        },
        &jtfPosjEQParts);
    std::cout << "JTF-PosjEQ," << cfg.compareThreads << "," << jtfPosjEQ.ms << ","
              << jtfPosjEQ.rows << "," << (jtfPosjEQ.rows == exactRows ? "OK" : "DIFF") << "\n";
    printJTFPosjEQParts(jtfPosjEQParts);

    TimedRows jtfWarmup = bestOfRepeats<TimedRows>(
        cfg.repeats,
        [&](TimedRows *) {
            return runJTFWarmupOnce(tables, parent, joinColInParent,
                                     joinColInChild, tableKeys, exactRows);
        },
        nullptr);
    std::cout << "JTF-Warmup," << cfg.compareThreads << "," << jtfWarmup.ms << ","
              << jtfWarmup.rows << "," << (jtfWarmup.rows >= exactRows ? "OK" : "DIFF") << "\n"
              << "    parts: twoPhase=" << getLastJTFWarmupFilterParallelMs()
              << " ms  up=" << getLastJTFWarmupFilterUpMs()
              << " ms  materialize=" << getLastJTFWarmupFilterMaterializeMs()
              << " ms  down=" << getLastJTFWarmupFilterDownMs()
              << " ms  join=" << getLastJTFWarmupJoinParallelMs() << " ms\n";

    TimedRows jtfMWJ = bestOfRepeats<TimedRows>(
        cfg.repeats,
        [&](TimedRows *) {
            return runJTFMWJOnce(tables, parent, joinColInParent,
                                  joinColInChild, exactRows);
        },
        nullptr);
    std::cout << "JTF-MWJ," << cfg.compareThreads << "," << jtfMWJ.ms << ","
              << jtfMWJ.rows << "," << (jtfMWJ.rows >= exactRows ? "OK" : "DIFF") << "\n"
              << "    parts: upFilter=" << getLastJTFMWJUpFilterMs()
              << " ms  downFilter=" << getLastJTFMWJDownFilterMs()
              << " ms  join=" << getLastJTFMWJMs() << " ms\n";

    if (jtfPosjEQ.ms > 0.0)
        std::cout << "ratios: JTF-Warmup/JTF-PosjEQ=" << jtfWarmup.ms / jtfPosjEQ.ms
                  << "x  JTF-MWJ/JTF-PosjEQ=" << jtfMWJ.ms / jtfPosjEQ.ms << "x\n";

}

void runCPBenchmarks(const Config &cfg)
{
    vector<PosjCDBranch> branches = {
        {1, 1, 1, 2, 2, PosjCDComparison::LessEqual},
        {2, 1, 1, -1, -1, PosjCDComparison::Equal},
    };

    std::cout << "\n[PosjCD multiple-dataset timing]\n";
    std::cout << "dataset,seed,scheme,threads,ms,rows\n";
    omp_set_num_threads(cfg.compareThreads);
    for (int d = 0; d < cfg.datasetCount; ++d)
    {
        int datasetSeed = cfg.seed + 202 + d * 1009;
        vector<Table> tables = makeStarDataset(cfg, 202 + d * 1009);
        CPParts parts;
        TimedRows result = bestOfRepeats<CPParts>(
            cfg.repeats,
            [&](CPParts *p) { return runPosjCDOnce(tables, branches, p); },
            cfg.stageProfile ? &parts : nullptr);
        std::cout << d << "," << datasetSeed << ",PosjCD,"
                  << cfg.compareThreads << "," << result.ms << "," << result.rows << "\n";
        if (cfg.stageProfile)
            printCPParts(parts);
    }

    std::cout << "\n[PosjCD same-dataset thread sweep]\n";
    vector<Table> tables = makeStarDataset(cfg, 202);
    std::cout << "scheme,threads,ms,rows,rows_check\n";
    long long baselineRows = -1;
    for (int t : cfg.threads)
    {
        omp_set_num_threads(t);
        CPParts parts;
        TimedRows result = bestOfRepeats<CPParts>(
            cfg.repeats,
            [&](CPParts *p) { return runPosjCDOnce(tables, branches, p); },
            &parts);
        if (baselineRows < 0)
            baselineRows = result.rows;
        std::cout << "PosjCD," << t << "," << result.ms << ","
                  << result.rows << "," << (result.rows == baselineRows ? "OK" : "DIFF") << "\n";
        if (cfg.stageProfile)
            printCPParts(parts);
    }
}

void runDDBenchmarks(const Config &cfg)
{
    PosjDDPlan plan;
    plan.pair = {1, 2, 1, 1, 1, 2, 2, PosjDDComparison::LessEqual};
    plan.ordinaryBranches = {{3, 1, 1}};

    std::cout << "\n[PosjDD multiple-dataset timing]\n";
    std::cout << "dataset,seed,scheme,threads,ms,rows\n";
    omp_set_num_threads(cfg.compareThreads);
    for (int d = 0; d < cfg.datasetCount; ++d)
    {
        int datasetSeed = cfg.seed + 303 + d * 1009;
        vector<Table> tables = makeDDDataset(cfg, 303 + d * 1009);
        DDParts parts;
        TimedRows result = bestOfRepeats<DDParts>(
            cfg.repeats,
            [&](DDParts *p) { return runPosjDDOnce(tables, plan, p); },
            cfg.stageProfile ? &parts : nullptr);
        std::cout << d << "," << datasetSeed << ",PosjDD,"
                  << cfg.compareThreads << "," << result.ms << "," << result.rows << "\n";
        if (cfg.stageProfile)
            printDDParts(parts);
    }

    std::cout << "\n[PosjDD same-dataset thread sweep]\n";
    vector<Table> tables = makeDDDataset(cfg, 303);
    std::cout << "scheme,threads,ms,rows,rows_check\n";
    long long baselineRows = -1;
    for (int t : cfg.threads)
    {
        omp_set_num_threads(t);
        DDParts parts;
        TimedRows result = bestOfRepeats<DDParts>(
            cfg.repeats,
            [&](DDParts *p) { return runPosjDDOnce(tables, plan, p); },
            &parts);
        if (baselineRows < 0)
            baselineRows = result.rows;
        std::cout << "PosjDD," << t << "," << result.ms << ","
                  << result.rows << "," << (result.rows == baselineRows ? "OK" : "DIFF") << "\n";
        if (cfg.stageProfile)
            printDDParts(parts);
    }
}

void runProjectedJTFPosjEQ(const Config &cfg, const std::filesystem::path &dir)
{
    vector<Table> tables = loadProjectedTables(dir);
    bool q27Input = isQ27ProjectedInput(cfg, dir);
    if (cfg.q27BranchExplicit && !q27Input)
    {
        std::cerr << "-branch is only valid for Q27 projected input.\n";
        std::exit(1);
    }
    int q27BranchCount = q27Input ? cfg.q27BranchCount : 0;
    if (q27Input)
    {
        int keepTables = q27BranchCount + 1;
        if ((int)tables.size() < keepTables)
        {
            std::cerr << "Q27 -branch " << q27BranchCount << " requires at least "
                      << keepTables << " projected tables, but found " << tables.size() << ".\n";
            std::exit(1);
        }
        tables.resize(keepTables);
    }
    int n = (int)tables.size();
    vector<int> widths = tableWidths(tables);
    vector<int> parent(n, 0);
    vector<int> joinColInParent(n, -1);
    vector<int> joinColInChild(n, -1);
    parent[0] = -1;
    for (int i = 1; i < n; ++i)
    {
        parent[i] = 0;
        joinColInParent[i] = i - 1;
        joinColInChild[i] = 0;
    }
    long long expectedRows = loadExpectedRows(dir);
    if (expectedRows < 0 || (q27Input && q27BranchCount != 4))
        expectedRows = jtfPosjEQExactRows(tables, parent, joinColInParent, joinColInChild);
    int outputRows = (int)std::max<long long>(1, expectedRows);

    std::cout << "\n[JTF-PosjEQ projected TPC-DS input: SGX ECALL]\n";
    std::cout << "dir=" << dir.string() << " tables=" << n;
    if (q27Input)
        std::cout << " branch=" << q27BranchCount;
    std::cout
              << " expected=" << expectedRows << "\n";
    printProjectedCardinalityStats(dir);
    sgx_enclave_id_t eid = createEnclave();
    std::cout << "scheme,threads,full_ms,rows,rows_check\n";

    if (cfg.threadSweep)
    {
        for (int threads : cfg.threads)
        {
            SgxTimedRows result;
            for (int repeat = 0; repeat < cfg.repeats; ++repeat)
            {
                printProjectedRunProgress("JTF-PosjEQ", threads, repeat, cfg.repeats);
                SgxTimedRows current = runSgxAcyclicJoinOnce(
                    eid, threads, ModeJTFPosjEQ, tables, parent,
                    joinColInParent, joinColInChild, widths, outputRows,
                    cfg.stageProfile, cfg.verboseProfile);
                printProjectedRunDone("JTF-PosjEQ", threads, repeat, cfg.repeats, current);
                if (repeat == 0 || current.ms < result.ms)
                    result = std::move(current);
            }
            if (result.callStatus != SGX_SUCCESS || result.ecallStatus != SGX_SUCCESS)
            {
                std::cerr << "JTF-PosjEQ SGX failed: call=" << std::hex << result.callStatus
                          << " (" << sgxStatusName(result.callStatus) << ") return="
                          << result.ecallStatus << " (" << sgxStatusName(result.ecallStatus)
                          << ")" << std::dec << "\n";
                sgx_destroy_enclave(eid);
                std::exit(1);
            }
            std::cout << "JTF-PosjEQ," << threads << "," << jtfPosjEQFullMs(result) << ","
                      << result.rows << ","
                      << (result.rows == expectedRows ? "OK" : "DIFF") << "\n";
            if (cfg.stageProfile)
                printSgxStages(result);
        }
        sgx_destroy_enclave(eid);
        return;
    }

    SgxTimedRows jtfPosjEQ;
    for (int r = 0; r < cfg.repeats; ++r)
    {
        printProjectedRunProgress("JTF-PosjEQ", cfg.compareThreads, r, cfg.repeats);
        SgxTimedRows cur = runSgxAcyclicJoinOnce(eid, cfg.compareThreads, ModeJTFPosjEQ,
                                                 tables, parent, joinColInParent,
                                                 joinColInChild, widths, outputRows,
                                                 cfg.stageProfile, cfg.verboseProfile);
        printProjectedRunDone("JTF-PosjEQ", cfg.compareThreads, r, cfg.repeats, cur);
        if (r == 0 || cur.ms < jtfPosjEQ.ms)
            jtfPosjEQ = std::move(cur);
    }
    if (jtfPosjEQ.callStatus != SGX_SUCCESS || jtfPosjEQ.ecallStatus != SGX_SUCCESS)
    {
        std::cerr << "JTF-PosjEQ SGX failed: call=" << std::hex << jtfPosjEQ.callStatus
                  << " (" << sgxStatusName(jtfPosjEQ.callStatus) << ") return="
                  << jtfPosjEQ.ecallStatus << " (" << sgxStatusName(jtfPosjEQ.ecallStatus)
                  << ")" << std::dec << "\n";
        sgx_destroy_enclave(eid);
        std::exit(1);
    }
    std::cout << "JTF-PosjEQ," << cfg.compareThreads << "," << jtfPosjEQFullMs(jtfPosjEQ) << ","
              << jtfPosjEQ.rows << "," << (jtfPosjEQ.rows == expectedRows ? "OK" : "DIFF") << "\n";

    if (cfg.jtfPosjEQOnly)
    {
        if (cfg.stageProfile)
            printSgxStages(jtfPosjEQ);
        sgx_destroy_enclave(eid);
        return;
    }

    SgxTimedRows jtfWarmup;
    for (int r = 0; r < cfg.repeats; ++r)
    {
        printProjectedRunProgress("JTF-Warmup", cfg.compareThreads, r, cfg.repeats);
        SgxTimedRows cur = runSgxAcyclicJoinOnce(eid, cfg.compareThreads, ModeJTFWarmup,
                                                 tables, parent, joinColInParent,
                                                 joinColInChild, widths, outputRows,
                                                 cfg.stageProfile, cfg.verboseProfile);
        printProjectedRunDone("JTF-Warmup", cfg.compareThreads, r, cfg.repeats, cur);
        if (r == 0 || cur.ms < jtfWarmup.ms)
            jtfWarmup = std::move(cur);
    }
    if (jtfWarmup.callStatus != SGX_SUCCESS || jtfWarmup.ecallStatus != SGX_SUCCESS)
    {
        std::cerr << "JTF-Warmup SGX failed: call=" << std::hex << jtfWarmup.callStatus
                  << " (" << sgxStatusName(jtfWarmup.callStatus) << ") return="
                  << jtfWarmup.ecallStatus << " (" << sgxStatusName(jtfWarmup.ecallStatus)
                  << ")" << std::dec << "\n";
        sgx_destroy_enclave(eid);
        std::exit(1);
    }
    std::cout << "JTF-Warmup," << cfg.compareThreads << "," << jtfWarmupFullMs(jtfWarmup) << ","
              << jtfWarmup.rows << "," << (jtfWarmup.rows >= expectedRows ? "OK" : "DIFF") << "\n";

    SgxTimedRows jtfMWJ;
    for (int r = 0; r < cfg.repeats; ++r)
    {
        printProjectedRunProgress("JTF-MWJ", cfg.compareThreads, r, cfg.repeats);
        SgxTimedRows cur = runSgxAcyclicJoinOnce(eid, cfg.compareThreads, ModeJTFMWJ,
                                                 tables, parent, joinColInParent,
                                                 joinColInChild, widths, outputRows,
                                                 cfg.stageProfile, cfg.verboseProfile);
        printProjectedRunDone("JTF-MWJ", cfg.compareThreads, r, cfg.repeats, cur);
        if (r == 0 || cur.ms < jtfMWJ.ms)
            jtfMWJ = std::move(cur);
    }
    if (jtfMWJ.callStatus != SGX_SUCCESS || jtfMWJ.ecallStatus != SGX_SUCCESS)
    {
        std::cerr << "JTF-MWJ SGX failed: call=" << std::hex << jtfMWJ.callStatus
                  << " (" << sgxStatusName(jtfMWJ.callStatus) << ") return="
                  << jtfMWJ.ecallStatus << " (" << sgxStatusName(jtfMWJ.ecallStatus)
                  << ")" << std::dec << "\n";
        sgx_destroy_enclave(eid);
        std::exit(1);
    }
    std::cout << "JTF-MWJ," << cfg.compareThreads << "," << jtfMWJFullMs(jtfMWJ) << ","
              << jtfMWJ.rows << "," << (jtfMWJ.rows >= expectedRows ? "OK" : "DIFF") << "\n";
    if (cfg.stageProfile)
        printJTFPosjEQComparisonSummary(jtfPosjEQ, jtfWarmup, jtfMWJ);

    sgx_destroy_enclave(eid);
}

vector<PosjCDBranch> projectedCPBranches(const vector<Table> &tables)
{
    int n = (int)tables.size();
    int centerValueCol = tables[0].empty() ? -1 : (int)tables[0][0].size() - 1;
    vector<PosjCDBranch> branches;
    branches.reserve(std::max(0, n - 1));
    for (int child = 1; child < n; ++child)
    {
        bool hasComparison = child == 1 && !tables[child].empty() && (int)tables[child][0].size() >= 3;
        branches.push_back({
            child,
            child - 1,
            0,
            hasComparison ? centerValueCol : -1,
            hasComparison ? 2 : -1,
            hasComparison ? PosjCDComparison::GreaterEqual : PosjCDComparison::Equal,
        });
    }
    return branches;
}

void runProjectedPosjCD(const Config &cfg, const std::filesystem::path &dir)
{
    vector<Table> tables = loadProjectedTables(dir);
    vector<PosjCDBranch> branches = projectedCPBranches(tables);
    long long expectedRows = loadExpectedRows(dir);
    int equalityRows = 0;
    if (cfg.stageProfile && !cfg.threadSweep && !cfg.memoryProfile)
    {
        long long equalityRows64 = loadStatsLong(dir, "equality_rows");
        if (equalityRows64 <= 0 || equalityRows64 > std::numeric_limits<int>::max())
        {
            std::cerr << "PosjCD comparison baselines require a valid equality_rows in stats.txt.\n";
            std::exit(1);
        }
        equalityRows = (int)equalityRows64;
    }

    std::cout << "\n[PosjCD projected TPC-DS input: SGX ECALL]\n";
    std::cout << "dir=" << dir.string() << " tables=" << tables.size()
              << " expected=" << expectedRows << "\n";
    printProjectedCardinalityStats(dir);
    if (cfg.memoryProfile)
    {
        const string workload = cfg.query.empty() ? dir.filename().string() : cfg.query;
        std::cout << "scheme,workload,scale_factor,threads,repeat,full_ms,rows,rows_check,"
                     "heap_entry_live_bytes,heap_peak_live_bytes,heap_peak_extra_bytes,"
                     "heap_end_live_bytes,heap_allocation_count\n";
        const vector<int> memoryThreads =
            cfg.threadSweep ? cfg.threads : vector<int>{cfg.compareThreads};
        const int baselineMode = cfg.memoryScheme == "posjcd" ? 0 : 1;
        const char *scheme = baselineMode == 0
                                 ? "PosjCD"
                                 : "JTF-PosjEQ+Compact";
        for (int t : memoryThreads)
        {
            for (int r = 0; r < cfg.repeats; ++r)
            {
                // A fresh enclave makes every scheme/repeat independent of
                // allocator fragmentation and prior OpenMP runtime state.
                sgx_enclave_id_t eid = createEnclave();
                printProjectedRunProgress(scheme, t, r, cfg.repeats);
                SgxTimedRows run =
                    runSgxPosjCDOnce(eid, t, tables, branches, baselineMode);
                printProjectedRunDone(scheme, t, r, cfg.repeats, run);
                sgx_destroy_enclave(eid);
                if (run.callStatus != SGX_SUCCESS ||
                    run.ecallStatus != SGX_SUCCESS)
                {
                    std::cerr << scheme << " SGX memory run failed: call="
                              << std::hex << run.callStatus << " ("
                              << sgxStatusName(run.callStatus) << ") return="
                              << run.ecallStatus << " ("
                              << sgxStatusName(run.ecallStatus) << ")"
                              << std::dec << "\n";
                    std::exit(1);
                }
                const std::uint64_t peakExtra =
                    run.heapPeakLiveBytes >= run.heapEntryLiveBytes
                        ? run.heapPeakLiveBytes - run.heapEntryLiveBytes
                        : 0;
                std::cout << scheme << "," << workload << "," << cfg.scale
                          << "," << t << "," << (r + 1) << ","
                          << posjSpecialFullMs(run) << "," << run.rows << ","
                          << (expectedRows < 0 || run.rows == expectedRows
                                  ? "OK"
                                  : "DIFF")
                          << "," << run.heapEntryLiveBytes
                          << "," << run.heapPeakLiveBytes
                          << "," << peakExtra
                          << "," << run.heapEndLiveBytes
                          << "," << run.heapAllocationCount << "\n";
            }
        }
        return;
    }
    std::cout << "scheme,threads,full_ms,rows,rows_check\n";
    vector<int> runThreads = cfg.threadSweep ? cfg.threads : vector<int>{cfg.compareThreads};
    for (int t : runThreads)
    {
        // SGX OpenMP worker/TCS state is initialized by the first parallel
        // region. Reusing one enclave while increasing the requested team size
        // can leave later sweep points waiting on workers created for an
        // earlier, smaller team. Give every thread count a fresh runtime.
        sgx_enclave_id_t eid = createEnclave();
        SgxTimedRows result;
        for (int r = 0; r < cfg.repeats; ++r)
        {
            printProjectedRunProgress("PosjCD", t, r, cfg.repeats);
            SgxTimedRows cur = runSgxPosjCDOnce(eid, t, tables, branches);
            printProjectedRunDone("PosjCD", t, r, cfg.repeats, cur);
            if (r == 0 || cur.ms < result.ms)
                result = std::move(cur);
        }
        if (result.callStatus != SGX_SUCCESS || result.ecallStatus != SGX_SUCCESS)
        {
            std::cerr << "PosjCD SGX failed: call=" << std::hex << result.callStatus
                      << " (" << sgxStatusName(result.callStatus) << ") return="
                      << result.ecallStatus << " (" << sgxStatusName(result.ecallStatus)
                      << ")" << std::dec << "\n";
            sgx_destroy_enclave(eid);
            std::exit(1);
        }
        std::cout << "PosjCD," << t << "," << posjSpecialFullMs(result) << ","
                  << result.rows << "," << (expectedRows < 0 || result.rows == expectedRows ? "OK" : "DIFF") << "\n"
                  << std::flush;
        // A thread sweep measures PosjCD scaling only. Baselines remain part
        // of a single-thread-count stage profile, where their summary is useful.
        if (!cfg.stageProfile || cfg.threadSweep)
        {
            sgx_destroy_enclave(eid);
            continue;
        }

        SgxTimedRows baseline;
        std::cout << "[baseline] JTF-PosjEQ+Compact running\n" << std::flush;
        for (int r = 0; r < cfg.repeats; ++r)
        {
            printProjectedRunProgress("JTF-PosjEQ+Compact", t, r, cfg.repeats);
            SgxTimedRows cur = runSgxPosjCDOnce(eid, t, tables, branches, 1);
            printProjectedRunDone("JTF-PosjEQ+Compact", t, r, cfg.repeats, cur);
            if (r == 0 || cur.ms < baseline.ms)
                baseline = std::move(cur);
        }
        if (baseline.callStatus != SGX_SUCCESS || baseline.ecallStatus != SGX_SUCCESS)
        {
            std::cerr << "JTF-PosjEQ+Compact SGX failed: call=" << std::hex << baseline.callStatus
                      << " (" << sgxStatusName(baseline.callStatus) << ") return="
                      << baseline.ecallStatus << " (" << sgxStatusName(baseline.ecallStatus)
                      << ")" << std::dec << "\n";
            sgx_destroy_enclave(eid);
            std::exit(1);
        }
        std::cout << "JTF-PosjEQ+Compact," << t << "," << posjSpecialFullMs(baseline) << ","
                  << baseline.rows << ","
                  << (expectedRows < 0 || baseline.rows == expectedRows ? "OK" : "DIFF") << "\n"
                  << std::flush;

        SgxTimedRows seqBaseline;
        std::cout << "[baseline] JTF-MWJ+Compact running (may take several minutes)\n"
                  << std::flush;
        for (int r = 0; r < cfg.repeats; ++r)
        {
            printProjectedRunProgress("JTF-MWJ+Compact", t, r, cfg.repeats);
            SgxTimedRows cur = runSgxPosjCDOnce(
                eid, t, tables, branches, 2, equalityRows);
            printProjectedRunDone("JTF-MWJ+Compact", t, r, cfg.repeats, cur);
            if (r == 0 || cur.ms < seqBaseline.ms)
                seqBaseline = std::move(cur);
        }
        if (seqBaseline.callStatus != SGX_SUCCESS || seqBaseline.ecallStatus != SGX_SUCCESS)
        {
            std::cerr << "JTF-MWJ+Compact SGX failed: call=" << std::hex << seqBaseline.callStatus
                      << " (" << sgxStatusName(seqBaseline.callStatus) << ") return="
                      << seqBaseline.ecallStatus << " (" << sgxStatusName(seqBaseline.ecallStatus)
                      << ")" << std::dec << "\n";
            sgx_destroy_enclave(eid);
            std::exit(1);
        }
        std::cout << "JTF-MWJ+Compact," << t << "," << posjSpecialFullMs(seqBaseline) << ","
                  << seqBaseline.rows << ","
                  << (expectedRows < 0 || seqBaseline.rows == expectedRows ? "OK" : "DIFF") << "\n"
                  << std::flush;
        printPosjCDComparisonSummary(result, baseline, seqBaseline);
        sgx_destroy_enclave(eid);
    }
}

PosjDDPlan projectedDDPlan(const vector<Table> &tables,
                            const std::filesystem::path &dir)
{
    PosjDDPlan plan;
    plan.pair = {1, 2, 0, 0, 0, 2, 2, PosjDDComparison::LessEqual};
    auto statOr = [&](const char *key, int fallback) {
        long long value = loadStatsLong(dir, key);
        return value >= 0 && value <= std::numeric_limits<int>::max()
                   ? (int)value
                   : fallback;
    };
    plan.pair.centerKeyCol = statOr("pair_center_key_col", 0);
    plan.pair.leftKeyCol = statOr("pair_left_key_col", 0);
    plan.pair.rightKeyCol = statOr("pair_right_key_col", 0);
    plan.pair.leftValueCol = statOr("pair_left_value_col", 2);
    plan.pair.rightValueCol = statOr("pair_right_value_col", 2);
    string comparison = loadStatsString(dir, "comparison");
    if (comparison == "equal")
        plan.pair.comparison = PosjDDComparison::Equal;
    else if (comparison == "greater" || comparison == "greater_equal")
        plan.pair.comparison = PosjDDComparison::GreaterEqual;
    else
        plan.pair.comparison = PosjDDComparison::LessEqual;
    int rightCenterKeyCol = statOr("pair_right_center_key_col", -1);
    bool sameKappa = rightCenterKeyCol < 0 || rightCenterKeyCol == plan.pair.centerKeyCol;
    if (!sameKappa && !tables[0].empty() &&
        rightCenterKeyCol < (int)tables[0][0].size())
    {
        sameKappa = true;
        for (const vector<int> &row : tables[0])
            sameKappa = sameKappa &&
                        row[plan.pair.centerKeyCol] == row[rightCenterKeyCol];
    }
    plan.pair.rightCenterKeyCol = sameKappa ? -1 : rightCenterKeyCol;
    int rootWidth = tables[0].empty() ? 1 : (int)tables[0][0].size();
    int ordinaryCount = statOr("ordinary_count", std::max(0, (int)tables.size() - 3));
    for (int q = 0; q < ordinaryCount; ++q)
    {
        string prefix = "ordinary_" + std::to_string(q) + "_";
        int child = statOr((prefix + "child").c_str(), q + 3);
        int centerKey = statOr((prefix + "center_key_col").c_str(),
                               std::min(q + 2, rootWidth - 1));
        int childKey = statOr((prefix + "child_key_col").c_str(), 0);
        plan.ordinaryBranches.push_back({child, centerKey, childKey});
    }
    return plan;
}

void runProjectedPosjDD(const Config &cfg, const std::filesystem::path &dir)
{
    vector<Table> tables = loadProjectedTables(dir);
    if (tables.size() < 3)
    {
        std::cerr << "PosjDD projected input requires at least R1, R2, and R3.\n";
        std::exit(1);
    }
    PosjDDPlan plan = projectedDDPlan(tables, dir);
    if (!isStrictPosjDDPlan(plan))
    {
        std::cerr << "Projected PosjDD input uses two different center keys, "
                  << "but Algorithm 4 requires one shared kappa_ab.\n";
        std::exit(1);
    }
    long long expectedRows = loadExpectedRows(dir);
    int equalityRows = 0;
    if (cfg.stageProfile && !cfg.threadSweep && !cfg.memoryProfile)
    {
        long long value = loadStatsLong(dir, "equality_rows");
        if (value <= 0 || value > std::numeric_limits<int>::max())
        {
            std::cerr << "PosjDD baselines require equality_rows in stats.txt.\n";
            std::exit(1);
        }
        equalityRows = (int)value;
    }

    std::cout << "\n[PosjDD projected TPC-DS input: SGX ECALL]\n";
    std::cout << "dir=" << dir.string() << " tables=" << tables.size()
              << " expected=" << expectedRows << "\n";
    printProjectedCardinalityStats(dir);
    if (cfg.memoryProfile)
    {
        const string workload = cfg.query.empty() ? dir.filename().string() : cfg.query;
        std::cout << "scheme,workload,scale_factor,threads,repeat,full_ms,rows,rows_check,"
                     "heap_entry_live_bytes,heap_peak_live_bytes,heap_peak_extra_bytes,"
                     "heap_end_live_bytes,heap_allocation_count\n";
        const vector<int> memoryThreads =
            cfg.threadSweep ? cfg.threads : vector<int>{cfg.compareThreads};
        const int baselineMode = cfg.memoryScheme == "posjdd" ? 0 : 1;
        const char *scheme = baselineMode == 0
                                 ? "PosjDD"
                                 : "JTF-PosjEQ+Compact";
        for (int t : memoryThreads)
        {
            for (int r = 0; r < cfg.repeats; ++r)
            {
                // A fresh enclave makes every scheme/repeat independent of
                // allocator fragmentation and prior OpenMP runtime state.
                sgx_enclave_id_t eid = createEnclave();
                printProjectedRunProgress(scheme, t, r, cfg.repeats);
                SgxTimedRows run =
                    runSgxPosjDDOnce(eid, t, tables, plan, baselineMode);
                printProjectedRunDone(scheme, t, r, cfg.repeats, run);
                sgx_destroy_enclave(eid);
                if (run.callStatus != SGX_SUCCESS ||
                    run.ecallStatus != SGX_SUCCESS)
                {
                    std::cerr << scheme << " SGX memory run failed: call="
                              << std::hex << run.callStatus << " ("
                              << sgxStatusName(run.callStatus) << ") return="
                              << run.ecallStatus << " ("
                              << sgxStatusName(run.ecallStatus) << ")"
                              << std::dec << "\n";
                    std::exit(1);
                }
                const std::uint64_t peakExtra =
                    run.heapPeakLiveBytes >= run.heapEntryLiveBytes
                        ? run.heapPeakLiveBytes - run.heapEntryLiveBytes
                        : 0;
                std::cout << scheme << "," << workload << "," << cfg.scale
                          << "," << t << "," << (r + 1) << ","
                          << posjSpecialFullMs(run) << "," << run.rows << ","
                          << (expectedRows < 0 || run.rows == expectedRows
                                  ? "OK"
                                  : "DIFF")
                          << "," << run.heapEntryLiveBytes
                          << "," << run.heapPeakLiveBytes
                          << "," << peakExtra
                          << "," << run.heapEndLiveBytes
                          << "," << run.heapAllocationCount << "\n";
            }
        }
        return;
    }
    std::cout << "scheme,threads,full_ms,rows,rows_check\n";
    vector<int> runThreads = cfg.threadSweep ? cfg.threads : vector<int>{cfg.compareThreads};
    for (int t : runThreads)
    {
        // One runtime per thread configuration; all three schemes for that
        // configuration still share this same enclave.
        sgx_enclave_id_t eid = createEnclave();
        SgxTimedRows result;
        for (int r = 0; r < cfg.repeats; ++r)
        {
            printProjectedRunProgress("PosjDD", t, r, cfg.repeats);
            SgxTimedRows cur = runSgxPosjDDOnce(eid, t, tables, plan);
            printProjectedRunDone("PosjDD", t, r, cfg.repeats, cur);
            if (r == 0 || cur.ms < result.ms)
                result = std::move(cur);
        }
        if (result.callStatus != SGX_SUCCESS || result.ecallStatus != SGX_SUCCESS)
        {
            std::cerr << "PosjDD SGX failed: call=" << std::hex << result.callStatus
                      << " (" << sgxStatusName(result.callStatus) << ") return="
                      << result.ecallStatus << " (" << sgxStatusName(result.ecallStatus)
                      << ")" << std::dec << "\n";
            sgx_destroy_enclave(eid);
            std::exit(1);
        }
        std::cout << "PosjDD," << t << "," << posjSpecialFullMs(result) << ","
                  << result.rows << "," << (expectedRows < 0 || result.rows == expectedRows ? "OK" : "DIFF") << "\n";
        if (!cfg.stageProfile || cfg.threadSweep)
        {
            sgx_destroy_enclave(eid);
            continue;
        }

        std::cout << "[baseline] JTF-PosjEQ+Compact running\n" << std::flush;
        SgxTimedRows baseline;
        for (int r = 0; r < cfg.repeats; ++r)
        {
            printProjectedRunProgress("JTF-PosjEQ+Compact", t, r, cfg.repeats);
            SgxTimedRows cur = runSgxPosjDDOnce(eid, t, tables, plan, 1);
            printProjectedRunDone("JTF-PosjEQ+Compact", t, r, cfg.repeats, cur);
            if (r == 0 || cur.ms < baseline.ms) baseline = std::move(cur);
        }
        if (baseline.callStatus != SGX_SUCCESS || baseline.ecallStatus != SGX_SUCCESS)
        {
            std::cerr << "PosjDD JTF-PosjEQ+Compact SGX failed\n";
            sgx_destroy_enclave(eid);
            std::exit(1);
        }
        std::cout << "JTF-PosjEQ+Compact," << t << "," << posjSpecialFullMs(baseline)
                  << "," << baseline.rows << ","
                  << (expectedRows < 0 || baseline.rows == expectedRows ? "OK" : "DIFF")
                  << "\n" << std::flush;

        std::cout << "[baseline] JTF-MWJ+Compact running (may take several minutes)\n"
                  << std::flush;
        SgxTimedRows seqBaseline;
        for (int r = 0; r < cfg.repeats; ++r)
        {
            printProjectedRunProgress("JTF-MWJ+Compact", t, r, cfg.repeats);
            SgxTimedRows cur = runSgxPosjDDOnce(eid, t, tables, plan, 2, equalityRows);
            printProjectedRunDone("JTF-MWJ+Compact", t, r, cfg.repeats, cur);
            if (r == 0 || cur.ms < seqBaseline.ms) seqBaseline = std::move(cur);
        }
        if (seqBaseline.callStatus != SGX_SUCCESS || seqBaseline.ecallStatus != SGX_SUCCESS)
        {
            std::cerr << "PosjDD JTF-MWJ+Compact SGX failed\n";
            sgx_destroy_enclave(eid);
            std::exit(1);
        }
        std::cout << "JTF-MWJ+Compact," << t << "," << posjSpecialFullMs(seqBaseline)
                  << "," << seqBaseline.rows << ","
                  << (expectedRows < 0 || seqBaseline.rows == expectedRows ? "OK" : "DIFF")
                  << "\n" << std::flush;
        printPosjDDComparisonSummary(result, baseline, seqBaseline);
        sgx_destroy_enclave(eid);
    }
}

void runProjectedBenchmarks(const Config &cfg)
{
    std::filesystem::path dir = projectedDir(cfg);
    if (cfg.scheme == "JTF-PosjEQ")
        runProjectedJTFPosjEQ(cfg, dir);
    else if (cfg.scheme == "PosjCD")
        runProjectedPosjCD(cfg, dir);
    else if (cfg.scheme == "PosjDD")
        runProjectedPosjDD(cfg, dir);
}
}

extern "C" void ocall_print(const char *s)
{
    if (s)
        std::printf("%s\n", s);
}

extern "C" void ocall_now_ms(double *out_ms)
{
    if (!out_ms)
        return;
    auto now = std::chrono::high_resolution_clock::now().time_since_epoch();
    *out_ms = std::chrono::duration<double, std::milli>(now).count();
}

int main(int argc, char **argv)
{
    Config cfg = parseArgs(argc, argv);
    omp_set_dynamic(0);
    setSgxProfileEnabled(cfg.verboseProfile);

    std::cout << std::fixed << std::setprecision(3);
    std::cout << "Benchmark config: scheme=" << cfg.scheme
              << " rows/table=" << cfg.rowsPerTable
              << " keyRange=" << cfg.keyRange
              << " valueRange=" << cfg.valueRange
              << " seed=" << cfg.seed
              << " repeats=" << cfg.repeats
              << " compareThreads=" << cfg.compareThreads
              << " datasetCount=" << cfg.datasetCount << "\n";

    if (!cfg.query.empty() || !cfg.dataDir.empty())
    {
        runProjectedBenchmarks(cfg);
        return 0;
    }

    if (cfg.scheme == "all" || cfg.scheme == "JTF-PosjEQ")
        runJTFPosjEQBenchmarks(cfg);
    if (cfg.scheme == "all" || cfg.scheme == "PosjCD")
        runCPBenchmarks(cfg);
    if (cfg.scheme == "all" || cfg.scheme == "PosjDD")
        runDDBenchmarks(cfg);

    return 0;
}
