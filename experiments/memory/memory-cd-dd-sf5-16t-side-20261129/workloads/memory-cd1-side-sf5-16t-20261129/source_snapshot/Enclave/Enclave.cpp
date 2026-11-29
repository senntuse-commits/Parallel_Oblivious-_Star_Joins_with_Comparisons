#include "Enclave_t.h"
#include "user_types.h"

#include <omp.h>
#include <algorithm>
#include <climits>
#include <climits>
#include <cstdio>
#include <new>
#include <utility>
#include <vector>

#include "BottomupSemiJoin.h"
#include "PrimitiveProfile.h"
#include "JTFMWJ.h"
#include "JTF-PosjEQ.h"
#include "PosjCD.h"
#include "PosjDD.h"
#include "OIDA.h"
#include "JTFWarmup.h"
#include "TopDown.h"
#include "SgxHeapTracker.h"
#include "sgx_profile.h"

using namespace std;

bool g_sgxProfileEnabled = false;
bool g_sgxProfileTimingEnabled = false;

namespace
{
enum JoinMode
{
    ModeOurs = 0,
    ModeJTFWarmup = 1,
    ModeJTFMWJ = 2,
    ModeJTFPosjEQ = 3
};

enum ProfileStage
{
    StageRestoreTables = 0,
    StageRestoreMeta = 1,
    StageSetup = 2,
    StageCore1 = 3,
    StageCore2 = 4,
    StageSummarize = 5,
    StageInsideTotal = 6,
    StageDoExactRows = 7,
    StageDoSensitivity = 8,
    StageDoProtectedRows = 9,
    StageOursUpFilter = 10,
    StageOursRootExpand = 11,
    StageOursTopDown = 12,
    StageJTFWarmupUpFilter = 13,
    StageJTFWarmupDownFilter = 14,
    StageJTFWarmupJoin = 15,
    StagePrimitiveSort = 16,
    StagePrimitiveExpand = 17,
    StagePrimitiveCompact = 18,
    StagePrimitiveAggtree = 19,
    StageJTFMWJUpFilter = 20,
    StageJTFMWJDownFilter = 21,
    StageJTFMWJ = 22,
    StagePrimitivePhaseBase = 23,
    PrimitiveKindCount = 4,
    PrimitivePhaseCount = 27,
    StageJTFPosjEQPrepare = StagePrimitivePhaseBase + PrimitiveKindCount * PrimitivePhaseCount,
    StageJTFPosjEQExpand = StageJTFPosjEQPrepare + 1,
    StageJTFPosjEQTopDown = StageJTFPosjEQExpand + 1,
    StagePrimitiveCompactSpanMs = StageJTFPosjEQTopDown + 1,
    StagePrimitiveCompactThreadMs = StagePrimitiveCompactSpanMs + 1,
    StagePrimitiveCompactCalls = StagePrimitiveCompactThreadMs + 1,
    StageJTFWarmupJoinAugment = StagePrimitiveCompactCalls + 1,
    StageJTFWarmupJoinFillDim = StageJTFWarmupJoinAugment + 1,
    StageJTFWarmupJoinExpandDetail = StageJTFWarmupJoinFillDim + 1,
    StageJTFWarmupJoinAlign = StageJTFWarmupJoinExpandDetail + 1,
    StageJTFWarmupJoinResult = StageJTFWarmupJoinAlign + 1,
    StagePosjCDBaselineJTFPosjEQ = StageJTFWarmupJoinResult + 1,
    StagePosjCDBaselineDegree = StagePosjCDBaselineJTFPosjEQ + 1,
    StagePosjCDBaselineOIDA = StagePosjCDBaselineDegree + 1,
    StagePosjCDBaselinePredicate = StagePosjCDBaselineOIDA + 1,
    StagePosjCDBaselineCompact = StagePosjCDBaselinePredicate + 1,
    StagePosjCDSeqTotal = StagePosjCDBaselineCompact + 1,
    StagePosjCDSeqUp = StagePosjCDSeqTotal + 1,
    StagePosjCDSeqDown = StagePosjCDSeqUp + 1,
    StagePosjCDSeqJoin = StagePosjCDSeqDown + 1,
    StagePosjCDSeqPredicate = StagePosjCDSeqJoin + 1,
    StagePosjCDSeqCompact = StagePosjCDSeqPredicate + 1,
    StagePosjDDBaselineJTFPosjEQ = StagePosjCDSeqCompact + 1,
    StagePosjDDBaselineDegree = StagePosjDDBaselineJTFPosjEQ + 1,
    StagePosjDDBaselineOIDA = StagePosjDDBaselineDegree + 1,
    StagePosjDDBaselinePredicate = StagePosjDDBaselineOIDA + 1,
    StagePosjDDBaselineCompact = StagePosjDDBaselinePredicate + 1,
    StagePosjDDSeqTotal = StagePosjDDBaselineCompact + 1,
    StagePosjDDSeqUp = StagePosjDDSeqTotal + 1,
    StagePosjDDSeqDown = StagePosjDDSeqUp + 1,
    StagePosjDDSeqJoin = StagePosjDDSeqDown + 1,
    StagePosjDDSeqPredicate = StagePosjDDSeqJoin + 1,
    StagePosjDDSeqCompact = StagePosjDDSeqPredicate + 1,
    StageCount = StagePosjDDSeqCompact + 1
};

void logLine(const char *s)
{
    sgxProfilePrint(s);
}

double nowMs()
{
    double ms = 0.0;
    ocall_now_ms(&ms);
    return ms;
}

void setStage(double *stageMs, int stageCount, int idx, double value)
{
    if (stageMs && idx >= 0 && idx < stageCount)
        stageMs[idx] = value;
}

void setPrimitiveStages(double *stageMs, int stageCount)
{
    setStage(stageMs, stageCount, StagePrimitiveCompactSpanMs,
             getPrimitiveProfileSpanMs(PrimitiveCompact));
    setStage(stageMs, stageCount, StagePrimitiveCompactThreadMs,
             getPrimitiveProfileThreadMs(PrimitiveCompact));
    setStage(stageMs, stageCount, StagePrimitiveCompactCalls,
             (double)getPrimitiveProfileCalls(PrimitiveCompact));
    double primitiveTotals[PrimitiveKindCount] = {};
    for (int phase = 0; phase < PrimitivePhaseCount; ++phase)
    {
        int profilePhase = PrimitivePhaseOursUpFilter + phase;
        double phaseWallMs = 0.0;
        switch (phase)
        {
        case 0:
            phaseWallMs = stageMs && StageJTFMWJUpFilter < stageCount ? stageMs[StageJTFMWJUpFilter] : 0.0;
            break;
        case 1:
            phaseWallMs = stageMs && StageJTFMWJ < stageCount ? stageMs[StageJTFMWJ] : 0.0;
            break;
        case 2:
            phaseWallMs = stageMs && StageOursTopDown < stageCount ? stageMs[StageOursTopDown] : 0.0;
            break;
        case 3:
            phaseWallMs = stageMs && StageJTFWarmupUpFilter < stageCount ? stageMs[StageJTFWarmupUpFilter] : 0.0;
            break;
        case 4:
            phaseWallMs = stageMs && StageJTFWarmupDownFilter < stageCount ? stageMs[StageJTFWarmupDownFilter] : 0.0;
            break;
        case 5:
            phaseWallMs = stageMs && StageJTFWarmupJoin < stageCount ? stageMs[StageJTFWarmupJoin] : 0.0;
            break;
        case 6:
            phaseWallMs = stageMs && StageJTFMWJUpFilter < stageCount ? stageMs[StageJTFMWJUpFilter] : 0.0;
            break;
        case 7:
            phaseWallMs = stageMs && StageJTFMWJDownFilter < stageCount ? stageMs[StageJTFMWJDownFilter] : 0.0;
            break;
        case 8:
            phaseWallMs = stageMs && StageJTFMWJ < stageCount ? stageMs[StageJTFMWJ] : 0.0;
            break;
        case 9:
            phaseWallMs = stageMs && StageCore1 < stageCount ? stageMs[StageCore1] : 0.0;
            break;
        case 10:
            phaseWallMs = stageMs && StageCore2 < stageCount ? stageMs[StageCore2] : 0.0;
            break;
        case 11:
            phaseWallMs = stageMs && StagePosjCDBaselineDegree < stageCount
                              ? stageMs[StagePosjCDBaselineDegree]
                              : 0.0;
            break;
        case 12:
            phaseWallMs = stageMs && StagePosjCDBaselineOIDA < stageCount
                              ? stageMs[StagePosjCDBaselineOIDA]
                              : 0.0;
            break;
        case 13:
            phaseWallMs = stageMs && StagePosjCDBaselineCompact < stageCount
                              ? stageMs[StagePosjCDBaselineCompact]
                              : 0.0;
            break;
        case 14:
            phaseWallMs = stageMs && StagePosjCDSeqUp < stageCount
                              ? stageMs[StagePosjCDSeqUp]
                              : 0.0;
            break;
        case 15:
            phaseWallMs = stageMs && StagePosjCDSeqDown < stageCount
                              ? stageMs[StagePosjCDSeqDown]
                              : 0.0;
            break;
        case 16:
            phaseWallMs = stageMs && StagePosjCDSeqJoin < stageCount
                              ? stageMs[StagePosjCDSeqJoin]
                              : 0.0;
            break;
        case 17:
            phaseWallMs = stageMs && StagePosjCDSeqCompact < stageCount
                              ? stageMs[StagePosjCDSeqCompact]
                              : 0.0;
            break;
        case 18:
            phaseWallMs = stageMs && StageCore1 < stageCount ? stageMs[StageCore1] : 0.0;
            break;
        case 19:
            phaseWallMs = stageMs && StageCore2 < stageCount ? stageMs[StageCore2] : 0.0;
            break;
        case 20:
            phaseWallMs = stageMs && StagePosjDDBaselineDegree < stageCount
                              ? stageMs[StagePosjDDBaselineDegree] : 0.0;
            break;
        case 21:
            phaseWallMs = stageMs && StagePosjDDBaselineOIDA < stageCount
                              ? stageMs[StagePosjDDBaselineOIDA] : 0.0;
            break;
        case 22:
            phaseWallMs = stageMs && StagePosjDDBaselineCompact < stageCount
                              ? stageMs[StagePosjDDBaselineCompact] : 0.0;
            break;
        case 23:
            phaseWallMs = stageMs && StagePosjDDSeqUp < stageCount
                              ? stageMs[StagePosjDDSeqUp] : 0.0;
            break;
        case 24:
            phaseWallMs = stageMs && StagePosjDDSeqDown < stageCount
                              ? stageMs[StagePosjDDSeqDown] : 0.0;
            break;
        case 25:
            phaseWallMs = stageMs && StagePosjDDSeqJoin < stageCount
                              ? stageMs[StagePosjDDSeqJoin] : 0.0;
            break;
        case 26:
            phaseWallMs = stageMs && StagePosjDDSeqCompact < stageCount
                              ? stageMs[StagePosjDDSeqCompact] : 0.0;
            break;
        default:
            break;
        }
        double phaseValues[PrimitiveKindCount] = {};
        double phasePrimitiveTotal = 0.0;
        for (int kind = 0; kind < PrimitiveKindCount; ++kind)
        {
            double value = (kind == PrimitiveCompact)
                               ? getPrimitiveProfileSpanMsForPhase(profilePhase, kind)
                               : getPrimitiveProfileMsForPhase(profilePhase, kind);
            if (kind == PrimitiveCompact && value <= 0.0)
                value = getPrimitiveProfileMsForPhase(profilePhase, kind);
            phaseValues[kind] = value;
            phasePrimitiveTotal += value;
        }
        double scale = 1.0;
        if (phaseWallMs > 0.0 && phasePrimitiveTotal > phaseWallMs)
            scale = phaseWallMs / phasePrimitiveTotal;
        for (int kind = 0; kind < PrimitiveKindCount; ++kind)
        {
            int stageIdx = StagePrimitivePhaseBase + phase * PrimitiveKindCount + kind;
            double value = phaseValues[kind] * scale;
            setStage(stageMs, stageCount, stageIdx,
                     value);
            primitiveTotals[kind] += value;
        }
    }
    setStage(stageMs, stageCount, StagePrimitiveSort, primitiveTotals[PrimitiveSort]);
    setStage(stageMs, stageCount, StagePrimitiveExpand, primitiveTotals[PrimitiveExpand]);
    setStage(stageMs, stageCount, StagePrimitiveCompact, primitiveTotals[PrimitiveCompact]);
    setStage(stageMs, stageCount, StagePrimitiveAggtree, primitiveTotals[PrimitiveAggtree]);
}

void configureThreads(int threads)
{
    omp_set_dynamic(0);
    if (threads > 0)
        omp_set_num_threads(threads);
    // SGX libgomp does not reliably provision nested teams across consecutive
    // ECALLs. A small outer team can start successfully while every inner sort
    // is silently serialized, leaving only 4-5 cores active for minutes.
    // TopDown therefore uses one outer worker and gives the complete public
    // thread budget to each oblivious primitive.
    omp_set_nested(0);
    omp_set_max_active_levels(1);
}

void configureThreadsForMode(int threads, int mode)
{
    (void)mode;
    configureThreads(threads);
}

bool protectedOutputTooLarge(const DOPaddingStats &stats)
{
    constexpr int MaxMaterializedProtectedRows = 50000000;
    return stats.protectedRowsExact > MaxMaterializedProtectedRows;
}

int exactOutputCap(const DOPaddingStats &stats)
{
    if (stats.exactRows <= 0)
        return 1;
    if (stats.exactRows > INT_MAX)
        return INT_MAX;
    return (int)stats.exactRows;
}

void logPaddingMaterializationChoice(const DOPaddingStats &stats, bool materializePadding, int materializedRows)
{
    (void)stats;
    (void)materializePadding;
    (void)materializedRows;
}

sgx_status_t rejectUnavailableRRS(const DOPaddingStats &stats)
{
    char buf[256];
    snprintf(buf, sizeof(buf),
             "DO RRS sensitivity unavailable for this query shape: exactRows=%lld genericSensitivity=%lld",
             stats.exactRows, stats.sensitivity);
    logLine(buf);
    return SGX_ERROR_UNEXPECTED;
}

sgx_status_t rejectOversizedProtectedOutput(const DOPaddingStats &stats)
{
    char buf[256];
    snprintf(buf, sizeof(buf),
             "DO protected output too large for enclave materialization: exactRows=%lld sensitivity=%lld protectedRows=%lld paddingRows=%lld",
             stats.exactRows, stats.sensitivity, stats.protectedRowsExact, stats.paddingRowsExact);
    logLine(buf);
    return SGX_ERROR_OUT_OF_MEMORY;
}

sgx_status_t rejectRRSTooExpensive(const DOPaddingStats &stats)
{
    char buf[256];
    snprintf(buf, sizeof(buf),
             "DO RRS intractable at this (epsilon,delta): the residual enumeration is too large for this many relations. "
             "Raise --do-epsilon (paper uses 4; try 8/16) or pass an explicit -tau. exactRows=%lld",
             stats.exactRows);
    logLine(buf);
    return SGX_ERROR_UNEXPECTED;
}

void logDOPadding(const DOPaddingStats &stats)
{
    (void)stats;
}

void logNoPaddingSizing(long long exactRows, int materializedRows)
{
    (void)exactRows;
    (void)materializedRows;
}

bool restoreTables(const int *tablesFlat,
                   int flatLen,
                   const int *tableOffsets,
                   const int *tableRows,
                   const int *tableCols,
                   int tableCount,
                   vector<Table> &tables)
{
    if (!tablesFlat || !tableOffsets || !tableRows || !tableCols || tableCount <= 0 || flatLen < 0)
        return false;

    tables.clear();
    tables.resize(tableCount);

    for (int t = 0; t < tableCount; ++t)
    {
        int rows = tableRows[t];
        int cols = tableCols[t];
        int offset = tableOffsets[t];
        if (rows < 0 || cols < 0 || offset < 0)
            return false;

        long long cellCount = (long long)rows * (long long)cols;
        if (cellCount < 0 || offset + cellCount > flatLen)
            return false;

        Table table(rows, vector<int>(cols));
        for (int i = 0; i < rows; ++i)
        {
            for (int j = 0; j < cols; ++j)
            {
                table[i][j] = tablesFlat[offset + i * cols + j];
            }
        }
        tables[t] = std::move(table);
    }
    return true;
}

bool restoreVector(const int *src, int count, vector<int> &dst)
{
    if (!src || count <= 0)
        return false;
    dst.assign(src, src + count);
    return true;
}

sgx_status_t copyResult(const Table &res, int *result, int maxSize, int *retRows, int *retCols)
{
    if (!result || !retRows || !retCols || maxSize < 0)
        return SGX_ERROR_INVALID_PARAMETER;

    *retRows = (int)res.size();
    *retCols = res.empty() ? 0 : (int)res[0].size();

    long long required = (long long)(*retRows) * (long long)(*retCols);
    if (required > maxSize)
    {
        char buf[160];
        snprintf(buf, sizeof(buf),
                 "Enclave result buffer too small. required=%lld, max=%d",
                 required, maxSize);
        logLine(buf);
        return SGX_ERROR_OUT_OF_MEMORY;
    }

    for (int i = 0; i < *retRows; ++i)
    {
        if ((int)res[i].size() != *retCols)
            return SGX_ERROR_UNEXPECTED;
        for (int j = 0; j < *retCols; ++j)
            result[i * (*retCols) + j] = res[i][j];
    }

    return SGX_SUCCESS;
}

sgx_status_t summarizeResult(const Table &res, int *retRows, int *retCols)
{
    if (!retRows || !retCols)
        return SGX_ERROR_INVALID_PARAMETER;

    *retRows = (int)res.size();
    *retCols = res.empty() ? 0 : (int)res[0].size();
    return SGX_SUCCESS;
}

sgx_status_t runJoin(int threads,
                     int mode,
                     int *tables_flat,
                     int flat_len,
                     int *table_offsets,
                     int *table_rows,
                     int *table_cols,
                     int table_count,
                     int *parent,
                     int root,
                     int *join_col_parent,
                     int *join_col_child,
                     int *table_keys,
                     int tau_or_out_size,
                     int materialize_padding,
                     double do_epsilon,
                     double do_delta,
                     Table &joinResult)
{
    configureThreadsForMode(threads, mode);

    if (table_count <= 0 || root < 0 || root >= table_count)
        return SGX_ERROR_INVALID_PARAMETER;

    vector<Table> tables;
    vector<int> parentVec;
    vector<int> joinParentVec;
    vector<int> joinChildVec;
    vector<int> tableKeysVec;

    if (!restoreTables(tables_flat, flat_len, table_offsets, table_rows, table_cols, table_count, tables) ||
        !restoreVector(parent, table_count, parentVec) ||
        !restoreVector(join_col_parent, table_count, joinParentVec) ||
        !restoreVector(join_col_child, table_count, joinChildVec) ||
        !restoreVector(table_keys, table_count, tableKeysVec))
    {
        return SGX_ERROR_INVALID_PARAMETER;
    }

    joinResult.clear();
    int materializedOutSize = 1;
    if (materialize_padding)
    {
        DOPaddingStats doStats = computeDOPaddingStats(tables, parentVec, root, joinParentVec, joinChildVec,
                                                       tau_or_out_size, do_epsilon, do_delta);
        logDOPadding(doStats);
        if (tau_or_out_size <= 0 && doStats.rrsTooExpensive)
            return rejectRRSTooExpensive(doStats);
        if (tau_or_out_size <= 0 && !doStats.rrsAvailable)
            return rejectUnavailableRRS(doStats);
        materializedOutSize = doStats.protectedRows;
        logPaddingMaterializationChoice(doStats, true, materializedOutSize);
        if (protectedOutputTooLarge(doStats))
            return rejectOversizedProtectedOutput(doStats);
    }
    else
    {
        long long exactRows = tau_or_out_size > 0
                                  ? (long long)tau_or_out_size
                                  : computeAcyclicJoinOutputSize(tables, parentVec, root,
                                                                 joinParentVec, joinChildVec);
        if (tau_or_out_size > 0)
            materializedOutSize = tau_or_out_size;
        else if (exactRows > INT_MAX)
            materializedOutSize = INT_MAX;
        else
            materializedOutSize = std::max(1, (int)exactRows);
        logNoPaddingSizing(exactRows, materializedOutSize);
    }
    if (mode == ModeOurs)
    {
        vector<Table> working = std::move(tables);
        working[root] = bottomUpSemiJoin(working, parentVec, root, joinParentVec, joinChildVec, materializedOutSize);
        if (!working[root].empty())
            joinResult = topDown(working, parentVec, root, joinParentVec, joinChildVec, tableKeysVec);
        setPrimitiveProfilePhase(PrimitivePhaseUnscoped);
    }
    else if (mode == ModeJTFWarmup)
    {
        vector<Table> working = std::move(tables);
        auto filtered = JTFWarmupFilter(working, parentVec, root, joinParentVec, joinChildVec, tableKeysVec);
        int outSize = std::max(materializedOutSize, (int)std::max<long long>(filtered.second, 1));
        joinResult = JoinByJTFWarmup(filtered.first, parentVec, root, joinParentVec, joinChildVec, tableKeysVec, outSize);
        setPrimitiveProfilePhase(PrimitivePhaseUnscoped);
    }
    else if (mode == ModeJTFMWJ)
    {
        joinResult = JTFMWJ(tables, parentVec, root, joinParentVec, joinChildVec, materializedOutSize);
    }
    else if (mode == ModeJTFPosjEQ)
    {
        if (!isJTFPosjEQShape(parentVec, root))
        {
            logLine("JTF-PosjEQ mode requires a star-shaped join tree.");
            return SGX_ERROR_INVALID_PARAMETER;
        }
        joinResult = JTFPosjEQ(tables, parentVec, root, joinParentVec, joinChildVec, tableKeysVec,
                           materializedOutSize);
        setPrimitiveProfilePhase(PrimitivePhaseUnscoped);
    }
    else
    {
        return SGX_ERROR_INVALID_PARAMETER;
    }

    return SGX_SUCCESS;
}

sgx_status_t runJoinProfile(int threads,
                            int mode,
                            int *tables_flat,
                            int flat_len,
                            int *table_offsets,
                            int *table_rows,
                            int *table_cols,
                            int table_count,
                            int *parent,
                            int root,
                            int *join_col_parent,
                            int *join_col_child,
                            int *table_keys,
                            int tau_or_out_size,
                            int materialize_padding,
                            double do_epsilon,
                            double do_delta,
                            Table &joinResult,
                            double *stageMs,
                            int stageCount)
{
    configureThreadsForMode(threads, mode);

    if (stageMs)
        for (int i = 0; i < stageCount; ++i)
            stageMs[i] = 0.0;

    // Primitive counters belong to one ECALL. Without this reset, repeated
    // benchmark runs accumulate primitive times across iterations.
    resetPrimitiveProfile();

    double totalStart = nowMs();

    if (table_count <= 0 || root < 0 || root >= table_count)
        return SGX_ERROR_INVALID_PARAMETER;

    vector<Table> tables;
    vector<int> parentVec;
    vector<int> joinParentVec;
    vector<int> joinChildVec;
    vector<int> tableKeysVec;

    double t0 = nowMs();
    if (!restoreTables(tables_flat, flat_len, table_offsets, table_rows, table_cols, table_count, tables))
        return SGX_ERROR_INVALID_PARAMETER;
    double t1 = nowMs();
    setStage(stageMs, stageCount, StageRestoreTables, t1 - t0);

    if (!restoreVector(parent, table_count, parentVec) ||
        !restoreVector(join_col_parent, table_count, joinParentVec) ||
        !restoreVector(join_col_child, table_count, joinChildVec) ||
        !restoreVector(table_keys, table_count, tableKeysVec))
    {
        return SGX_ERROR_INVALID_PARAMETER;
    }
    double t2 = nowMs();
    setStage(stageMs, stageCount, StageRestoreMeta, t2 - t1);

    joinResult.clear();
    int materializedOutSize = 1;
    if (materialize_padding)
    {
        DOPaddingStats doStats = computeDOPaddingStats(tables, parentVec, root, joinParentVec, joinChildVec,
                                                       tau_or_out_size, do_epsilon, do_delta);
        setStage(stageMs, stageCount, StageDoExactRows, (double)doStats.exactRows);
        setStage(stageMs, stageCount, StageDoSensitivity, (double)doStats.sensitivity);
        setStage(stageMs, stageCount, StageDoProtectedRows, (double)doStats.protectedRowsExact);
        logDOPadding(doStats);
        if (tau_or_out_size <= 0 && doStats.rrsTooExpensive)
            return rejectRRSTooExpensive(doStats);
        if (tau_or_out_size <= 0 && !doStats.rrsAvailable)
            return rejectUnavailableRRS(doStats);
        materializedOutSize = doStats.protectedRows;
        bool profileWithoutPadding = protectedOutputTooLarge(doStats);
        if (profileWithoutPadding)
        {
            char buf[256];
            constexpr int MaxMaterializedJoinOnlyRows = 50000000;
            if (doStats.exactRows > MaxMaterializedJoinOnlyRows)
            {
                snprintf(buf, sizeof(buf),
                         "DO protected output and exact output are too large to materialize; profile returns padding stats only: exactRows=%lld sensitivity=%lld protectedRows=%lld paddingRows=%lld",
                         doStats.exactRows, doStats.sensitivity, doStats.protectedRowsExact, doStats.paddingRowsExact);
                logLine(buf);
                double totalEnd = nowMs();
                setStage(stageMs, stageCount, StageInsideTotal, totalEnd - totalStart);
                return SGX_SUCCESS;
            }
            snprintf(buf, sizeof(buf),
                     "DO protected output too large to materialize; profile runs join-only with exactRows as the materialization cap: exactRows=%lld sensitivity=%lld protectedRows=%lld paddingRows=%lld",
                     doStats.exactRows, doStats.sensitivity, doStats.protectedRowsExact, doStats.paddingRowsExact);
            logLine(buf);
            materializedOutSize = exactOutputCap(doStats);
        }
        logPaddingMaterializationChoice(doStats, !profileWithoutPadding, materializedOutSize);
    }
    else
    {
        long long exactRows = tau_or_out_size > 0
                                  ? (long long)tau_or_out_size
                                  : computeAcyclicJoinOutputSize(tables, parentVec, root,
                                                                 joinParentVec, joinChildVec);
        if (tau_or_out_size > 0)
            materializedOutSize = tau_or_out_size;
        else if (exactRows > INT_MAX)
            materializedOutSize = INT_MAX;
        else
            materializedOutSize = std::max(1, (int)exactRows);
        setStage(stageMs, stageCount, StageDoExactRows, (double)exactRows);
        setStage(stageMs, stageCount, StageDoSensitivity, 0.0);
        setStage(stageMs, stageCount, StageDoProtectedRows, (double)materializedOutSize);
        logNoPaddingSizing(exactRows, materializedOutSize);
    }
    double afterPaddingStats = nowMs();
    if (mode == ModeOurs)
    {
        vector<Table> working = std::move(tables);
        double t3 = afterPaddingStats;
        setStage(stageMs, stageCount, StageSetup, 0.0);

        working[root] = bottomUpSemiJoin(working, parentVec, root, joinParentVec, joinChildVec, materializedOutSize);
        double t4 = nowMs();
        double bottomUpTotal = t4 - t3;
        double rootExpand = getLastBottomUpRootExpandMs();
        if (rootExpand < 0.0 || rootExpand > bottomUpTotal)
            rootExpand = 0.0;
        setStage(stageMs, stageCount, StageCore1, bottomUpTotal);
        setStage(stageMs, stageCount, StageOursUpFilter, bottomUpTotal - rootExpand);
        setStage(stageMs, stageCount, StageOursRootExpand, rootExpand);

        setPrimitiveProfilePhase(PrimitivePhaseOursTopDown);
        if (!working[root].empty())
            joinResult = topDown(working, parentVec, root, joinParentVec, joinChildVec, tableKeysVec);
        setPrimitiveProfilePhase(PrimitivePhaseUnscoped);
        double t5 = nowMs();
        setStage(stageMs, stageCount, StageCore2, t5 - t4);
        setStage(stageMs, stageCount, StageOursTopDown, t5 - t4);
    }
    else if (mode == ModeJTFWarmup)
    {
        vector<Table> working = std::move(tables);
        double t3 = afterPaddingStats;
        setStage(stageMs, stageCount, StageSetup, 0.0);

        auto filtered = JTFWarmupFilter(working, parentVec, root, joinParentVec, joinChildVec, tableKeysVec);
        double t4 = nowMs();
        setStage(stageMs, stageCount, StageCore1, t4 - t3);
        setStage(stageMs, stageCount, StageJTFWarmupUpFilter, getLastJTFWarmupFilterUpMs());
        setStage(stageMs, stageCount, StageJTFWarmupDownFilter, getLastJTFWarmupFilterDownMs());

        int outSize = std::max(materializedOutSize, (int)std::max<long long>(filtered.second, 1));
        joinResult = JoinByJTFWarmup(filtered.first, parentVec, root, joinParentVec, joinChildVec, tableKeysVec, outSize);
        setPrimitiveProfilePhase(PrimitivePhaseUnscoped);
        double t5 = nowMs();
        setStage(stageMs, stageCount, StageCore2, t5 - t4);
        setStage(stageMs, stageCount, StageJTFWarmupJoin, t5 - t4);
        setStage(stageMs, stageCount, StageJTFWarmupJoinAugment, getLastJTFWarmupJoinAugmentMs());
        setStage(stageMs, stageCount, StageJTFWarmupJoinFillDim, getLastJTFWarmupJoinFillDimMs());
        setStage(stageMs, stageCount, StageJTFWarmupJoinExpandDetail, getLastJTFWarmupJoinExpandMs());
        setStage(stageMs, stageCount, StageJTFWarmupJoinAlign, getLastJTFWarmupJoinAlignMs());
        setStage(stageMs, stageCount, StageJTFWarmupJoinResult, getLastJTFWarmupJoinResultMs());
    }
    else if (mode == ModeJTFMWJ)
    {
        double t3 = afterPaddingStats;
        setStage(stageMs, stageCount, StageSetup, 0.0);

        joinResult = JTFMWJ(tables, parentVec, root, joinParentVec, joinChildVec, materializedOutSize);
        double t4 = nowMs();
        setStage(stageMs, stageCount, StageCore1, t4 - t3);
        setStage(stageMs, stageCount, StageJTFMWJUpFilter, getLastJTFMWJUpFilterMs());
        setStage(stageMs, stageCount, StageJTFMWJDownFilter, getLastJTFMWJDownFilterMs());
        setStage(stageMs, stageCount, StageJTFMWJ, getLastJTFMWJMs());
    }
    else if (mode == ModeJTFPosjEQ)
    {
        if (!isJTFPosjEQShape(parentVec, root))
        {
            logLine("JTF-PosjEQ mode requires a star-shaped join tree.");
            return SGX_ERROR_INVALID_PARAMETER;
        }
        double t3 = afterPaddingStats;
        setStage(stageMs, stageCount, StageSetup, 0.0);

        joinResult = JTFPosjEQ(tables, parentVec, root, joinParentVec, joinChildVec, tableKeysVec,
                           materializedOutSize);
        double t4 = nowMs();
        double oidaMs = getLastOIDAMs();
        double jtfPosjEQDegreeMs = getLastJTFPosjEQDegreeMs();
        OIDATiming oidaTiming = getLastOIDATiming();
        setStage(stageMs, stageCount, StageCore1, jtfPosjEQDegreeMs);
        setStage(stageMs, stageCount, StageCore2, oidaMs);
        setStage(stageMs, stageCount, StageJTFMWJUpFilter, jtfPosjEQDegreeMs);
        setStage(stageMs, stageCount, StageJTFMWJDownFilter, 0.0);
        setStage(stageMs, stageCount, StageJTFMWJ, oidaMs);
        setStage(stageMs, stageCount, StageJTFPosjEQPrepare, oidaTiming.prepareMs);
        setStage(stageMs, stageCount, StageJTFPosjEQExpand, oidaTiming.expandMs);
        setStage(stageMs, stageCount, StageJTFPosjEQTopDown, oidaTiming.materializeMs);
        setPrimitiveProfilePhase(PrimitivePhaseUnscoped);
    }
    else
    {
        return SGX_ERROR_INVALID_PARAMETER;
    }

    double beforeSummary = nowMs();
    (void)beforeSummary;
    double totalEnd = nowMs();
    setPrimitiveStages(stageMs, stageCount);
    setStage(stageMs, stageCount, StageSummarize, totalEnd - beforeSummary);
    setStage(stageMs, stageCount, StageInsideTotal, totalEnd - totalStart);
    return SGX_SUCCESS;
}
}

sgx_status_t empty_ecall(int threads)
{
    configureThreads(threads);
    return SGX_SUCCESS;
}

sgx_status_t AcyclicJoinRun(int threads,
                            int mode,
                            int *tables_flat,
                            int flat_len,
                            int *table_offsets,
                            int *table_rows,
                            int *table_cols,
                            int table_count,
                            int *parent,
                            int root,
                            int *join_col_parent,
                            int *join_col_child,
                            int *table_keys,
                            int tau_or_out_size,
                            int materialize_padding,
                            double do_epsilon,
                            double do_delta,
                            int *result,
                            int max_size,
                            int *ret_rows,
                            int *ret_cols)
{
    setSgxProfileEnabled(false);
    setSgxProfileTimingEnabled(false);
    if (ret_rows)
        *ret_rows = 0;
    if (ret_cols)
        *ret_cols = 0;

    Table joinResult;
    sgx_status_t status = runJoin(threads, mode, tables_flat, flat_len, table_offsets,
                                  table_rows, table_cols, table_count, parent, root,
                                  join_col_parent, join_col_child, table_keys,
                                  tau_or_out_size, materialize_padding, do_epsilon, do_delta, joinResult);
    if (status != SGX_SUCCESS)
        return status;

    return copyResult(joinResult, result, max_size, ret_rows, ret_cols);
}

sgx_status_t AcyclicJoinRunSummary(int threads,
                                   int mode,
                                   int *tables_flat,
                                   int flat_len,
                                   int *table_offsets,
                                   int *table_rows,
                                   int *table_cols,
                                   int table_count,
                                   int *parent,
                                   int root,
                                   int *join_col_parent,
                                   int *join_col_child,
                                   int *table_keys,
                                   int tau_or_out_size,
                                   int materialize_padding,
                                   double do_epsilon,
                                   double do_delta,
                                   int *ret_rows,
                                   int *ret_cols)
{
    setSgxProfileEnabled(false);
    setSgxProfileTimingEnabled(false);
    if (ret_rows)
        *ret_rows = 0;
    if (ret_cols)
        *ret_cols = 0;

    Table joinResult;
    sgx_status_t status = runJoin(threads, mode, tables_flat, flat_len, table_offsets,
                                  table_rows, table_cols, table_count, parent, root,
                                  join_col_parent, join_col_child, table_keys,
                                  tau_or_out_size, materialize_padding, do_epsilon, do_delta, joinResult);
    if (status != SGX_SUCCESS)
        return status;

    return summarizeResult(joinResult, ret_rows, ret_cols);
}

sgx_status_t AcyclicJoinRunProfile(int threads,
                                   int mode,
                                   int *tables_flat,
                                   int flat_len,
                                   int *table_offsets,
                                   int *table_rows,
                                   int *table_cols,
                                   int table_count,
                                   int *parent,
                                   int root,
                                   int *join_col_parent,
                                   int *join_col_child,
                                   int *table_keys,
                                   int tau_or_out_size,
                                   int materialize_padding,
                                   double do_epsilon,
                                   double do_delta,
                                   int *ret_rows,
                                   int *ret_cols,
                                   double *stage_ms,
                                   int stage_count)
{
    setSgxProfileEnabled(true);
    if (ret_rows)
        *ret_rows = 0;
    if (ret_cols)
        *ret_cols = 0;

    Table joinResult;
    sgx_status_t status = runJoinProfile(threads, mode, tables_flat, flat_len, table_offsets,
                                         table_rows, table_cols, table_count, parent, root,
                                         join_col_parent, join_col_child, table_keys,
                                         tau_or_out_size, materialize_padding, do_epsilon, do_delta, joinResult, stage_ms, stage_count);
    if (status != SGX_SUCCESS)
    {
        setSgxProfileEnabled(false);
        setSgxProfileTimingEnabled(false);
        return status;
    }

    double t0 = nowMs();
    status = summarizeResult(joinResult, ret_rows, ret_cols);
    double t1 = nowMs();
    setStage(stage_ms, stage_count, StageSummarize, t1 - t0);
    if (stage_ms && StageInsideTotal < stage_count)
        stage_ms[StageInsideTotal] += (t1 - t0);
    setSgxProfileEnabled(false);
    setSgxProfileTimingEnabled(false);
    return status;
}

sgx_status_t AcyclicJoinRunStageSummary(int threads,
                                        int mode,
                                        int *tables_flat,
                                        int flat_len,
                                        int *table_offsets,
                                        int *table_rows,
                                        int *table_cols,
                                        int table_count,
                                        int *parent,
                                        int root,
                                        int *join_col_parent,
                                        int *join_col_child,
                                        int *table_keys,
                                        int tau_or_out_size,
                                        int materialize_padding,
                                        double do_epsilon,
                                        double do_delta,
                                        int *ret_rows,
                                        int *ret_cols,
                                        double *stage_ms,
                                        int stage_count)
{
    setSgxProfileEnabled(false);
    setSgxProfileTimingEnabled(true);
    if (ret_rows)
        *ret_rows = 0;
    if (ret_cols)
        *ret_cols = 0;

    Table joinResult;
    sgx_status_t status = runJoinProfile(threads, mode, tables_flat, flat_len, table_offsets,
                                         table_rows, table_cols, table_count, parent, root,
                                         join_col_parent, join_col_child, table_keys,
                                         tau_or_out_size, materialize_padding, do_epsilon, do_delta, joinResult, stage_ms, stage_count);
    if (status != SGX_SUCCESS)
    {
        setSgxProfileTimingEnabled(false);
        return status;
    }

    double t0 = nowMs();
    status = summarizeResult(joinResult, ret_rows, ret_cols);
    double t1 = nowMs();
    setStage(stage_ms, stage_count, StageSummarize, t1 - t0);
    if (stage_ms && StageInsideTotal < stage_count)
        stage_ms[StageInsideTotal] += (t1 - t0);
    setSgxProfileTimingEnabled(false);
    return status;
}

sgx_status_t PosjCDRunStageSummary(int threads,
                                    int *tables_flat,
                                    int flat_len,
                                    int *table_offsets,
                                    int *table_rows,
                                    int *table_cols,
                                    int table_count,
                                    int root,
                                    int *branch_child,
                                    int *branch_center_key_col,
                                    int *branch_child_key_col,
                                    int *branch_center_value_col,
                                    int *branch_child_value_col,
                                    int *branch_comparison,
                                    int branch_count,
                                    int *ret_rows,
                                    int *ret_cols,
                                    uint64_t *heap_entry_live_bytes,
                                    uint64_t *heap_peak_live_bytes,
                                    uint64_t *heap_end_live_bytes,
                                    uint64_t *heap_allocation_count,
                                    double *stage_ms,
                                    int stage_count)
{
    configureThreads(threads);
    if (stage_ms)
        for (int i = 0; i < stage_count; ++i)
            stage_ms[i] = 0.0;
    if (ret_rows)
        *ret_rows = 0;
    if (ret_cols)
        *ret_cols = 0;
    if (heap_entry_live_bytes)
        *heap_entry_live_bytes = 0;
    if (heap_peak_live_bytes)
        *heap_peak_live_bytes = 0;
    if (heap_end_live_bytes)
        *heap_end_live_bytes = 0;
    if (heap_allocation_count)
        *heap_allocation_count = 0;

    if (table_count <= 0 || root < 0 || root >= table_count || branch_count < 0 ||
        (branch_count > 0 &&
         (!branch_child || !branch_center_key_col || !branch_child_key_col ||
          !branch_center_value_col || !branch_child_value_col || !branch_comparison)))
        return SGX_ERROR_INVALID_PARAMETER;

    setSgxProfileTimingEnabled(true);
    double totalStart = nowMs();
    vector<Table> tables;
    double t0 = nowMs();
    if (!restoreTables(tables_flat, flat_len, table_offsets, table_rows, table_cols, table_count, tables))
    {
        setSgxProfileTimingEnabled(false);
        return SGX_ERROR_INVALID_PARAMETER;
    }
    double t1 = nowMs();
    setStage(stage_ms, stage_count, StageRestoreTables, t1 - t0);

    vector<PosjCDBranch> branches;
    branches.reserve(branch_count);
    for (int i = 0; i < branch_count; ++i)
    {
        PosjCDBranch branch;
        branch.child = branch_child[i];
        branch.centerKeyCol = branch_center_key_col[i];
        branch.childKeyCol = branch_child_key_col[i];
        branch.centerValueCol = branch_center_value_col[i];
        branch.childValueCol = branch_child_value_col[i];
        branch.comparison = static_cast<PosjCDComparison>(branch_comparison[i]);
        branches.push_back(branch);
    }
    double t2 = nowMs();
    setStage(stage_ms, stage_count, StageRestoreMeta, t2 - t1);
    setStage(stage_ms, stage_count, StageSetup, 0.0);
    resetPrimitiveProfile();
    setSgxProfileEnabled(false);
    setSgxProfileTimingEnabled(true);
    ScopedSgxHeapMeasurement heapMeasurement;
    if (!heapMeasurement.active())
    {
        setSgxProfileTimingEnabled(false);
        return SGX_ERROR_UNEXPECTED;
    }
    PosjCDFlatResult result;
    try
    {
        result = PosjCDFlat(tables, root, branches);
    }
    catch (const std::bad_alloc &)
    {
        setSgxProfileEnabled(false);
        setSgxProfileTimingEnabled(false);
        logLine("PosjCD: enclave heap allocation failed");
        return SGX_ERROR_OUT_OF_MEMORY;
    }
    catch (...)
    {
        setSgxProfileEnabled(false);
        setSgxProfileTimingEnabled(false);
        logLine("PosjCD: unhandled C++ exception");
        return SGX_ERROR_UNEXPECTED;
    }
    const SgxHeapMeasurement heap = heapMeasurement.finish();
    if (!heap.valid)
    {
        setSgxProfileEnabled(false);
        setSgxProfileTimingEnabled(false);
        logLine("PosjCD: heap side-table measurement failed");
        return SGX_ERROR_OUT_OF_MEMORY;
    }
    if (heap_entry_live_bytes)
        *heap_entry_live_bytes = heap.entryLiveBytes;
    if (heap_peak_live_bytes)
        *heap_peak_live_bytes = heap.peakLiveBytes;
    if (heap_end_live_bytes)
        *heap_end_live_bytes = heap.endLiveBytes;
    if (heap_allocation_count)
        *heap_allocation_count = heap.allocationCount;
    double t3 = nowMs();
    setSgxProfileEnabled(false);
    setSgxProfileTimingEnabled(false);

    if (ret_rows)
        *ret_rows = (int)result.rows;
    if (ret_cols)
        *ret_cols = result.cols;

    PosjCDTiming timing = getLastPosjCDTiming();
    double algorithmMs = t3 - t2;
    double oidaMs = timing.oidaMs;
    if (oidaMs <= 0.0 || oidaMs > algorithmMs)
        oidaMs = getLastOIDAMs();
    oidaMs = std::max(0.0, std::min(oidaMs, algorithmMs));
    double degreeMs = timing.degreeMs;
    if (degreeMs <= 0.0 || degreeMs + oidaMs > algorithmMs * 1.05)
        degreeMs = std::max(0.0, algorithmMs - oidaMs);
    setStage(stage_ms, stage_count, StageCore1, degreeMs);
    setStage(stage_ms, stage_count, StageCore2, oidaMs);
    setStage(stage_ms, stage_count, StageJTFMWJUpFilter, degreeMs);
    setStage(stage_ms, stage_count, StageJTFMWJDownFilter, oidaMs);
    setStage(stage_ms, stage_count, StageJTFMWJ, t3 - t2);
    OIDATiming oidaTiming = getLastOIDATiming();
    setStage(stage_ms, stage_count, StageJTFPosjEQPrepare, oidaTiming.prepareMs);
    setStage(stage_ms, stage_count, StageJTFPosjEQExpand, oidaTiming.expandMs);
    setStage(stage_ms, stage_count, StageJTFPosjEQTopDown, oidaTiming.materializeMs);
    setStage(stage_ms, stage_count, StageSummarize, 0.0);
    setPrimitiveStages(stage_ms, stage_count);
    setStage(stage_ms, stage_count, StageInsideTotal, t3 - totalStart);
    return SGX_SUCCESS;
}

sgx_status_t PosjCDBaselineRunStageSummary(int threads,
                                            int *tables_flat,
                                            int flat_len,
                                            int *table_offsets,
                                            int *table_rows,
                                            int *table_cols,
                                            int table_count,
                                            int root,
                                            int *branch_child,
                                            int *branch_center_key_col,
                                            int *branch_child_key_col,
                                            int *branch_center_value_col,
                                            int *branch_child_value_col,
                                            int *branch_comparison,
                                            int branch_count,
                                            int *ret_rows,
                                            int *ret_cols,
                                            uint64_t *heap_entry_live_bytes,
                                            uint64_t *heap_peak_live_bytes,
                                            uint64_t *heap_end_live_bytes,
                                            uint64_t *heap_allocation_count,
                                            double *stage_ms,
                                            int stage_count)
{
    configureThreads(threads);
    if (stage_ms)
        for (int i = 0; i < stage_count; ++i)
            stage_ms[i] = 0.0;
    if (ret_rows)
        *ret_rows = 0;
    if (ret_cols)
        *ret_cols = 0;
    if (heap_entry_live_bytes)
        *heap_entry_live_bytes = 0;
    if (heap_peak_live_bytes)
        *heap_peak_live_bytes = 0;
    if (heap_end_live_bytes)
        *heap_end_live_bytes = 0;
    if (heap_allocation_count)
        *heap_allocation_count = 0;

    if (table_count <= 0 || root < 0 || root >= table_count || branch_count < 0 ||
        (branch_count > 0 &&
         (!branch_child || !branch_center_key_col || !branch_child_key_col ||
          !branch_center_value_col || !branch_child_value_col || !branch_comparison)))
        return SGX_ERROR_INVALID_PARAMETER;

    setSgxProfileTimingEnabled(true);
    double totalStart = nowMs();
    vector<Table> tables;
    double t0 = nowMs();
    if (!restoreTables(tables_flat, flat_len, table_offsets, table_rows,
                       table_cols, table_count, tables))
    {
        setSgxProfileTimingEnabled(false);
        return SGX_ERROR_INVALID_PARAMETER;
    }
    double t1 = nowMs();
    setStage(stage_ms, stage_count, StageRestoreTables, t1 - t0);

    vector<PosjCDBranch> branches;
    branches.reserve(branch_count);
    for (int i = 0; i < branch_count; ++i)
    {
        branches.push_back({branch_child[i],
                            branch_center_key_col[i],
                            branch_child_key_col[i],
                            branch_center_value_col[i],
                            branch_child_value_col[i],
                            static_cast<PosjCDComparison>(branch_comparison[i])});
    }
    double t2 = nowMs();
    setStage(stage_ms, stage_count, StageRestoreMeta, t2 - t1);
    setStage(stage_ms, stage_count, StageSetup, 0.0);

    resetPrimitiveProfile();
    setSgxProfileEnabled(false);
    setSgxProfileTimingEnabled(true);
    ScopedSgxHeapMeasurement heapMeasurement;
    if (!heapMeasurement.active())
    {
        setSgxProfileTimingEnabled(false);
        return SGX_ERROR_UNEXPECTED;
    }
    PosjCDFlatResult result;
    try
    {
        result = PosjCDViaJTFPosjEQCompact(tables, root, branches);
    }
    catch (const std::bad_alloc &)
    {
        setSgxProfileEnabled(false);
        setSgxProfileTimingEnabled(false);
        logLine("JTF-PosjEQ+Compact: enclave heap allocation failed");
        return SGX_ERROR_OUT_OF_MEMORY;
    }
    catch (...)
    {
        setSgxProfileEnabled(false);
        setSgxProfileTimingEnabled(false);
        logLine("JTF-PosjEQ+Compact: unhandled C++ exception");
        return SGX_ERROR_UNEXPECTED;
    }
    const SgxHeapMeasurement heap = heapMeasurement.finish();
    if (!heap.valid)
    {
        setSgxProfileEnabled(false);
        setSgxProfileTimingEnabled(false);
        logLine("JTF-PosjEQ+Compact: heap side-table measurement failed");
        return SGX_ERROR_OUT_OF_MEMORY;
    }
    if (heap_entry_live_bytes)
        *heap_entry_live_bytes = heap.entryLiveBytes;
    if (heap_peak_live_bytes)
        *heap_peak_live_bytes = heap.peakLiveBytes;
    if (heap_end_live_bytes)
        *heap_end_live_bytes = heap.endLiveBytes;
    if (heap_allocation_count)
        *heap_allocation_count = heap.allocationCount;
    double t3 = nowMs();
    PosjCDBaselineTiming timing = getLastPosjCDBaselineTiming();
    OIDATiming oidaTiming = getLastOIDATiming();
    setSgxProfileEnabled(false);
    setSgxProfileTimingEnabled(false);

    if (ret_rows)
        *ret_rows = (int)result.rows;
    if (ret_cols)
        *ret_cols = result.cols;

    double algorithmMs = t3 - t2;
    double jtfPosjEQMs = std::max(0.0, std::min(timing.jtfPosjEQMs, algorithmMs));
    double postJTFPosjEQMs = std::max(0.0, algorithmMs - jtfPosjEQMs);
    setStage(stage_ms, stage_count, StageCore1, jtfPosjEQMs);
    setStage(stage_ms, stage_count, StageCore2, postJTFPosjEQMs);
    setStage(stage_ms, stage_count, StagePosjCDBaselineJTFPosjEQ, jtfPosjEQMs);
    setStage(stage_ms, stage_count, StagePosjCDBaselineDegree, timing.jtfPosjEQDegreeMs);
    setStage(stage_ms, stage_count, StagePosjCDBaselineOIDA, timing.jtfPosjEQOIDAMs);
    setStage(stage_ms, stage_count, StagePosjCDBaselinePredicate, timing.predicateMs);
    setStage(stage_ms, stage_count, StagePosjCDBaselineCompact, timing.compactMs);
    setStage(stage_ms, stage_count, StageJTFPosjEQPrepare, oidaTiming.prepareMs);
    setStage(stage_ms, stage_count, StageJTFPosjEQExpand, oidaTiming.expandMs);
    setStage(stage_ms, stage_count, StageJTFPosjEQTopDown, oidaTiming.materializeMs);
    setStage(stage_ms, stage_count, StageJTFMWJ, algorithmMs);
    setStage(stage_ms, stage_count, StageSummarize, 0.0);
    setPrimitiveStages(stage_ms, stage_count);
    setStage(stage_ms, stage_count, StageInsideTotal, t3 - totalStart);

    return SGX_SUCCESS;
}

sgx_status_t PosjCDSeqBaselineRunStageSummary(int threads,
                                               int *tables_flat,
                                               int flat_len,
                                               int *table_offsets,
                                               int *table_rows,
                                               int *table_cols,
                                               int table_count,
                                               int root,
                                               int *branch_child,
                                               int *branch_center_key_col,
                                               int *branch_child_key_col,
                                               int *branch_center_value_col,
                                               int *branch_child_value_col,
                                               int *branch_comparison,
                                               int branch_count,
                                               int equality_rows,
                                               int *ret_rows,
                                               int *ret_cols,
                                               double *stage_ms,
                                               int stage_count)
{
    configureThreads(threads);
    if (stage_ms)
        for (int i = 0; i < stage_count; ++i)
            stage_ms[i] = 0.0;
    if (ret_rows)
        *ret_rows = 0;
    if (ret_cols)
        *ret_cols = 0;
    if (table_count <= 0 || root < 0 || root >= table_count || branch_count < 0 ||
        equality_rows <= 0 ||
        (branch_count > 0 &&
         (!branch_child || !branch_center_key_col || !branch_child_key_col ||
          !branch_center_value_col || !branch_child_value_col || !branch_comparison)))
        return SGX_ERROR_INVALID_PARAMETER;

    setSgxProfileEnabled(false);
    setSgxProfileTimingEnabled(true);
    double totalStart = nowMs();
    vector<Table> tables;
    double t0 = nowMs();
    if (!restoreTables(tables_flat, flat_len, table_offsets, table_rows,
                       table_cols, table_count, tables))
    {
        setSgxProfileTimingEnabled(false);
        return SGX_ERROR_INVALID_PARAMETER;
    }
    double t1 = nowMs();
    setStage(stage_ms, stage_count, StageRestoreTables, t1 - t0);

    vector<PosjCDBranch> branches;
    branches.reserve(branch_count);
    for (int i = 0; i < branch_count; ++i)
        branches.push_back({branch_child[i], branch_center_key_col[i],
                            branch_child_key_col[i], branch_center_value_col[i],
                            branch_child_value_col[i],
                            static_cast<PosjCDComparison>(branch_comparison[i])});
    double t2 = nowMs();
    setStage(stage_ms, stage_count, StageRestoreMeta, t2 - t1);

    resetPrimitiveProfile();
    PosjCDFlatResult result;
    try
    {
        result = PosjCDViaJTFMWJCompact(tables, root, branches, equality_rows);
    }
    catch (const std::bad_alloc &)
    {
        setSgxProfileTimingEnabled(false);
        logLine("JTF-MWJ+Compact: enclave heap allocation failed");
        return SGX_ERROR_OUT_OF_MEMORY;
    }
    catch (...)
    {
        setSgxProfileTimingEnabled(false);
        logLine("JTF-MWJ+Compact: unhandled C++ exception");
        return SGX_ERROR_UNEXPECTED;
    }
    double t3 = nowMs();
    PosjCDSeqBaselineTiming timing = getLastPosjCDSeqBaselineTiming();

    if (ret_rows)
        *ret_rows = (int)result.rows;
    if (ret_cols)
        *ret_cols = result.cols;

    double algorithmMs = t3 - t2;
    double seqMs = std::max(0.0, std::min(timing.seqMs, algorithmMs));
    setStage(stage_ms, stage_count, StageCore1, seqMs);
    setStage(stage_ms, stage_count, StageCore2, std::max(0.0, algorithmMs - seqMs));
    setStage(stage_ms, stage_count, StagePosjCDSeqTotal, seqMs);
    setStage(stage_ms, stage_count, StagePosjCDSeqUp, timing.seqUpMs);
    setStage(stage_ms, stage_count, StagePosjCDSeqDown, timing.seqDownMs);
    setStage(stage_ms, stage_count, StagePosjCDSeqJoin, timing.seqJoinMs);
    setStage(stage_ms, stage_count, StagePosjCDSeqPredicate, timing.predicateMs);
    setStage(stage_ms, stage_count, StagePosjCDSeqCompact, timing.compactMs);
    setStage(stage_ms, stage_count, StageJTFMWJ, algorithmMs);
    setStage(stage_ms, stage_count, StageSummarize, 0.0);
    setPrimitiveStages(stage_ms, stage_count);
    setStage(stage_ms, stage_count, StageInsideTotal, t3 - totalStart);
    setSgxProfileTimingEnabled(false);
    return SGX_SUCCESS;
}

sgx_status_t PosjDDRunStageSummary(int threads,
                                    int *tables_flat,
                                    int flat_len,
                                    int *table_offsets,
                                    int *table_rows,
                                    int *table_cols,
                                    int table_count,
                                    int root,
                                    int pair_left_child,
                                    int pair_right_child,
                                    int pair_center_key_col,
                                    int pair_right_center_key_col,
                                    int pair_left_key_col,
                                    int pair_right_key_col,
                                    int pair_left_value_col,
                                    int pair_right_value_col,
                                    int pair_comparison,
                                    int *ordinary_child,
                                    int *ordinary_center_key_col,
                                    int *ordinary_child_key_col,
                                    int ordinary_count,
                                    int *ret_rows,
                                    int *ret_cols,
                                    uint64_t *heap_entry_live_bytes,
                                    uint64_t *heap_peak_live_bytes,
                                    uint64_t *heap_end_live_bytes,
                                    uint64_t *heap_allocation_count,
                                    double *stage_ms,
                                    int stage_count)
{
    configureThreads(threads);
    if (stage_ms)
        for (int i = 0; i < stage_count; ++i)
            stage_ms[i] = 0.0;
    if (ret_rows)
        *ret_rows = 0;
    if (ret_cols)
        *ret_cols = 0;
    if (heap_entry_live_bytes)
        *heap_entry_live_bytes = 0;
    if (heap_peak_live_bytes)
        *heap_peak_live_bytes = 0;
    if (heap_end_live_bytes)
        *heap_end_live_bytes = 0;
    if (heap_allocation_count)
        *heap_allocation_count = 0;

    if (table_count <= 0 || root < 0 || root >= table_count || ordinary_count < 0 ||
        (ordinary_count > 0 && (!ordinary_child || !ordinary_center_key_col || !ordinary_child_key_col)))
        return SGX_ERROR_INVALID_PARAMETER;

    setSgxProfileTimingEnabled(true);
    double totalStart = nowMs();
    vector<Table> tables;
    double t0 = nowMs();
    logLine("PosjDD: restore tables start");
    if (!restoreTables(tables_flat, flat_len, table_offsets, table_rows, table_cols, table_count, tables))
    {
        setSgxProfileTimingEnabled(false);
        return SGX_ERROR_INVALID_PARAMETER;
    }
    double t1 = nowMs();
    setStage(stage_ms, stage_count, StageRestoreTables, t1 - t0);
    {
        char buf[176];
        snprintf(buf, sizeof(buf), "PosjDD: restore tables done ms=%.2f tables=%d ordinary=%d",
                 t1 - t0, table_count, ordinary_count);
        logLine(buf);
    }

    PosjDDPlan plan;
    plan.pair.leftChild = pair_left_child;
    plan.pair.rightChild = pair_right_child;
    plan.pair.centerKeyCol = pair_center_key_col;
    plan.pair.rightCenterKeyCol = pair_right_center_key_col;
    plan.pair.leftKeyCol = pair_left_key_col;
    plan.pair.rightKeyCol = pair_right_key_col;
    plan.pair.leftValueCol = pair_left_value_col;
    plan.pair.rightValueCol = pair_right_value_col;
    plan.pair.comparison = static_cast<PosjDDComparison>(pair_comparison);
    plan.ordinaryBranches.reserve(ordinary_count);
    for (int i = 0; i < ordinary_count; ++i)
        plan.ordinaryBranches.push_back({ordinary_child[i], ordinary_center_key_col[i], ordinary_child_key_col[i]});

    if (!isStrictPosjDDPlan(plan))
    {
        setSgxProfileTimingEnabled(false);
        logLine("PosjDD: Algorithm 4 requires one shared center key kappa_ab");
        return SGX_ERROR_INVALID_PARAMETER;
    }

    double t2 = nowMs();
    setStage(stage_ms, stage_count, StageRestoreMeta, t2 - t1);
    setStage(stage_ms, stage_count, StageSetup, 0.0);
    {
        char buf[128];
        snprintf(buf, sizeof(buf), "PosjDD: plan metadata ready ms=%.2f", t2 - t1);
        logLine(buf);
    }

    resetPrimitiveProfile();
    logLine("PosjDD: degree start");
    setSgxProfileEnabled(false);
    setSgxProfileTimingEnabled(true);
    setPrimitiveProfilePhase(PrimitivePhasePosjDDDegree);
    ScopedSgxHeapMeasurement heapMeasurement;
    if (!heapMeasurement.active())
    {
        setPrimitiveProfilePhase(PrimitivePhaseUnscoped);
        setSgxProfileTimingEnabled(false);
        return SGX_ERROR_UNEXPECTED;
    }
    PosjDDStats stats;
    PosjDDFlatResult result;
    try
    {
        stats = PosjDDDegrees(tables, root, plan);
    }
    catch (const std::bad_alloc &)
    {
        setSgxProfileEnabled(false);
        setSgxProfileTimingEnabled(false);
        return SGX_ERROR_OUT_OF_MEMORY;
    }
    double t3 = nowMs();
    {
        char buf[128];
        snprintf(buf, sizeof(buf), "PosjDD: degree done ms=%.2f", t3 - t2);
        logLine(buf);
    }
    logLine("PosjDD: OIDADDFlat start");
    setPrimitiveProfilePhase(PrimitivePhasePosjDDOIDA);
    try
    {
        result = OIDADDFlat(tables, root, plan, stats);
    }
    catch (const std::bad_alloc &)
    {
        setPrimitiveProfilePhase(PrimitivePhaseUnscoped);
        setSgxProfileEnabled(false);
        setSgxProfileTimingEnabled(false);
        return SGX_ERROR_OUT_OF_MEMORY;
    }
    setPrimitiveProfilePhase(PrimitivePhaseUnscoped);
    const SgxHeapMeasurement heap = heapMeasurement.finish();
    if (!heap.valid)
    {
        setSgxProfileEnabled(false);
        setSgxProfileTimingEnabled(false);
        logLine("PosjDD: heap side-table measurement failed");
        return SGX_ERROR_OUT_OF_MEMORY;
    }
    if (heap_entry_live_bytes)
        *heap_entry_live_bytes = heap.entryLiveBytes;
    if (heap_peak_live_bytes)
        *heap_peak_live_bytes = heap.peakLiveBytes;
    if (heap_end_live_bytes)
        *heap_end_live_bytes = heap.endLiveBytes;
    if (heap_allocation_count)
        *heap_allocation_count = heap.allocationCount;
    double t4 = nowMs();
    setSgxProfileEnabled(false);
    setSgxProfileTimingEnabled(false);
    {
        char buf[160];
        snprintf(buf, sizeof(buf), "PosjDD: OIDADDFlat done ms=%.2f rows=%lld cols=%d",
                 t4 - t3, result.rows, result.cols);
        logLine(buf);
    }

    if (ret_rows)
        *ret_rows = (int)result.rows;
    if (ret_cols)
        *ret_cols = result.cols;

    OIDADDTiming timing = getLastOIDADDTiming();
    setStage(stage_ms, stage_count, StageCore1, t3 - t2);
    setStage(stage_ms, stage_count, StageCore2, t4 - t3);
    setStage(stage_ms, stage_count, StageJTFMWJUpFilter, getLastPosjDDMs());
    setStage(stage_ms, stage_count, StageJTFMWJDownFilter, timing.expandMs);
    setStage(stage_ms, stage_count, StageJTFMWJ, t4 - t2);
    setStage(stage_ms, stage_count, StageSummarize, 0.0);
    setPrimitiveStages(stage_ms, stage_count);
    setStage(stage_ms, stage_count, StageInsideTotal, t4 - totalStart);
    return SGX_SUCCESS;
}

static sgx_status_t runPosjDDBaselineStageSummary(
    int threads, int *tables_flat, int flat_len, int *table_offsets,
    int *table_rows, int *table_cols, int table_count, int root,
    int pair_left_child, int pair_right_child, int pair_center_key_col,
    int pair_right_center_key_col, int pair_left_key_col,
    int pair_right_key_col, int pair_left_value_col,
    int pair_right_value_col, int pair_comparison, int *ordinary_child,
    int *ordinary_center_key_col, int *ordinary_child_key_col,
    int ordinary_count, int equality_rows, bool sequential,
    int *ret_rows, int *ret_cols, uint64_t *heap_entry_live_bytes,
    uint64_t *heap_peak_live_bytes, uint64_t *heap_end_live_bytes,
    uint64_t *heap_allocation_count, double *stage_ms, int stage_count)
{
    configureThreads(threads);
    if (stage_ms)
        for (int i = 0; i < stage_count; ++i)
            stage_ms[i] = 0.0;
    if (ret_rows) *ret_rows = 0;
    if (ret_cols) *ret_cols = 0;
    if (heap_entry_live_bytes) *heap_entry_live_bytes = 0;
    if (heap_peak_live_bytes) *heap_peak_live_bytes = 0;
    if (heap_end_live_bytes) *heap_end_live_bytes = 0;
    if (heap_allocation_count) *heap_allocation_count = 0;
    if (table_count <= 0 || root < 0 || root >= table_count ||
        ordinary_count < 0 || (sequential && equality_rows <= 0) ||
        (ordinary_count > 0 &&
         (!ordinary_child || !ordinary_center_key_col || !ordinary_child_key_col)))
        return SGX_ERROR_INVALID_PARAMETER;

    setSgxProfileEnabled(false);
    setSgxProfileTimingEnabled(true);
    double totalStart = nowMs();
    vector<Table> tables;
    double t0 = nowMs();
    if (!restoreTables(tables_flat, flat_len, table_offsets, table_rows,
                       table_cols, table_count, tables))
    {
        setSgxProfileTimingEnabled(false);
        return SGX_ERROR_INVALID_PARAMETER;
    }
    double t1 = nowMs();
    setStage(stage_ms, stage_count, StageRestoreTables, t1 - t0);

    PosjDDPlan plan;
    plan.pair = {pair_left_child, pair_right_child, pair_center_key_col,
                 pair_left_key_col, pair_right_key_col,
                 pair_left_value_col, pair_right_value_col,
                 static_cast<PosjDDComparison>(pair_comparison)};
    plan.pair.rightCenterKeyCol = pair_right_center_key_col;
    for (int i = 0; i < ordinary_count; ++i)
        plan.ordinaryBranches.push_back({ordinary_child[i],
                                         ordinary_center_key_col[i],
                                         ordinary_child_key_col[i]});
    if (!isStrictPosjDDPlan(plan))
    {
        setSgxProfileTimingEnabled(false);
        return SGX_ERROR_INVALID_PARAMETER;
    }
    double t2 = nowMs();
    setStage(stage_ms, stage_count, StageRestoreMeta, t2 - t1);
    resetPrimitiveProfile();

    ScopedSgxHeapMeasurement heapMeasurement(!sequential);
    if (!sequential && !heapMeasurement.active())
    {
        setSgxProfileTimingEnabled(false);
        return SGX_ERROR_UNEXPECTED;
    }
    PosjDDFlatResult result;
    try
    {
        result = sequential
                     ? PosjDDViaJTFMWJCompact(tables, root, plan, equality_rows)
                     : PosjDDViaJTFPosjEQCompact(tables, root, plan);
    }
    catch (const std::bad_alloc &)
    {
        setSgxProfileTimingEnabled(false);
        return SGX_ERROR_OUT_OF_MEMORY;
    }
    catch (...)
    {
        setSgxProfileTimingEnabled(false);
        return SGX_ERROR_UNEXPECTED;
    }
    if (!sequential)
    {
        const SgxHeapMeasurement heap = heapMeasurement.finish();
        if (!heap.valid)
        {
            setSgxProfileTimingEnabled(false);
            logLine("JTF-PosjEQ+Compact: heap side-table measurement failed");
            return SGX_ERROR_OUT_OF_MEMORY;
        }
        if (heap_entry_live_bytes) *heap_entry_live_bytes = heap.entryLiveBytes;
        if (heap_peak_live_bytes) *heap_peak_live_bytes = heap.peakLiveBytes;
        if (heap_end_live_bytes) *heap_end_live_bytes = heap.endLiveBytes;
        if (heap_allocation_count) *heap_allocation_count = heap.allocationCount;
    }
    double t3 = nowMs();
    if (ret_rows) *ret_rows = (int)result.rows;
    if (ret_cols) *ret_cols = result.cols;

    if (sequential)
    {
        PosjDDSeqBaselineTiming timing = getLastPosjDDSeqBaselineTiming();
        setStage(stage_ms, stage_count, StageCore1, timing.seqMs);
        setStage(stage_ms, stage_count, StageCore2,
                 std::max(0.0, timing.totalMs - timing.seqMs));
        setStage(stage_ms, stage_count, StagePosjDDSeqTotal, timing.seqMs);
        setStage(stage_ms, stage_count, StagePosjDDSeqUp, timing.seqUpMs);
        setStage(stage_ms, stage_count, StagePosjDDSeqDown, timing.seqDownMs);
        setStage(stage_ms, stage_count, StagePosjDDSeqJoin, timing.seqJoinMs);
        setStage(stage_ms, stage_count, StagePosjDDSeqPredicate, timing.predicateMs);
        setStage(stage_ms, stage_count, StagePosjDDSeqCompact, timing.compactMs);
    }
    else
    {
        PosjDDBaselineTiming timing = getLastPosjDDBaselineTiming();
        setStage(stage_ms, stage_count, StageCore1, timing.jtfPosjEQMs);
        setStage(stage_ms, stage_count, StageCore2,
                 std::max(0.0, timing.totalMs - timing.jtfPosjEQMs));
        setStage(stage_ms, stage_count, StagePosjDDBaselineJTFPosjEQ, timing.jtfPosjEQMs);
        setStage(stage_ms, stage_count, StagePosjDDBaselineDegree, timing.jtfPosjEQDegreeMs);
        setStage(stage_ms, stage_count, StagePosjDDBaselineOIDA, timing.jtfPosjEQOIDAMs);
        setStage(stage_ms, stage_count, StagePosjDDBaselinePredicate, timing.predicateMs);
        setStage(stage_ms, stage_count, StagePosjDDBaselineCompact, timing.compactMs);
    }
    setPrimitiveStages(stage_ms, stage_count);
    setStage(stage_ms, stage_count, StageInsideTotal, t3 - totalStart);
    setSgxProfileTimingEnabled(false);
    return SGX_SUCCESS;
}

sgx_status_t PosjDDBaselineRunStageSummary(
    int threads, int *tables_flat, int flat_len, int *table_offsets,
    int *table_rows, int *table_cols, int table_count, int root,
    int pair_left_child, int pair_right_child, int pair_center_key_col,
    int pair_right_center_key_col, int pair_left_key_col,
    int pair_right_key_col, int pair_left_value_col,
    int pair_right_value_col, int pair_comparison, int *ordinary_child,
    int *ordinary_center_key_col, int *ordinary_child_key_col,
    int ordinary_count, int *ret_rows, int *ret_cols,
    uint64_t *heap_entry_live_bytes, uint64_t *heap_peak_live_bytes,
    uint64_t *heap_end_live_bytes, uint64_t *heap_allocation_count,
    double *stage_ms, int stage_count)
{
    return runPosjDDBaselineStageSummary(
        threads, tables_flat, flat_len, table_offsets, table_rows, table_cols,
        table_count, root, pair_left_child, pair_right_child,
        pair_center_key_col, pair_right_center_key_col, pair_left_key_col,
        pair_right_key_col, pair_left_value_col, pair_right_value_col,
        pair_comparison, ordinary_child, ordinary_center_key_col,
        ordinary_child_key_col, ordinary_count, 0, false, ret_rows, ret_cols,
        heap_entry_live_bytes, heap_peak_live_bytes, heap_end_live_bytes,
        heap_allocation_count, stage_ms, stage_count);
}

sgx_status_t PosjDDSeqBaselineRunStageSummary(
    int threads, int *tables_flat, int flat_len, int *table_offsets,
    int *table_rows, int *table_cols, int table_count, int root,
    int pair_left_child, int pair_right_child, int pair_center_key_col,
    int pair_right_center_key_col, int pair_left_key_col,
    int pair_right_key_col, int pair_left_value_col,
    int pair_right_value_col, int pair_comparison, int *ordinary_child,
    int *ordinary_center_key_col, int *ordinary_child_key_col,
    int ordinary_count, int equality_rows, int *ret_rows, int *ret_cols,
    double *stage_ms, int stage_count)
{
    return runPosjDDBaselineStageSummary(
        threads, tables_flat, flat_len, table_offsets, table_rows, table_cols,
        table_count, root, pair_left_child, pair_right_child,
        pair_center_key_col, pair_right_center_key_col, pair_left_key_col,
        pair_right_key_col, pair_left_value_col, pair_right_value_col,
        pair_comparison, ordinary_child, ordinary_center_key_col,
        ordinary_child_key_col, ordinary_count, equality_rows, true,
        ret_rows, ret_cols, nullptr, nullptr, nullptr, nullptr,
        stage_ms, stage_count);
}
