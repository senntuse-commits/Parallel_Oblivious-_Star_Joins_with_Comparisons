#include "../include/JTF-PosjEQ.h"

#include <utility>

#include "../include/PrimitiveProfile.h"

bool isJTFPosjEQShape(const vector<int> &parent, int root)
{
    if (root < 0 || root >= (int)parent.size())
        return false;

    for (int i = 0; i < (int)parent.size(); ++i)
    {
        if (i == root)
        {
            if (parent[i] != -1)
                return false;
        }
        else if (parent[i] != root)
        {
            return false;
        }
    }
    return true;
}

Table JTFPosjEQ(vector<Table> tables,
            const vector<int> &parent,
            int root,
            const vector<int> &joinColInParent,
            const vector<int> &joinColInChild,
            const vector<int> &tableKeys,
            int materializedOutputRows)
{
    return JTFPosjEQWithProfilePhases(std::move(tables), parent, root,
                                  joinColInParent, joinColInChild, tableKeys,
                                  materializedOutputRows,
                                  PrimitivePhaseOursUpFilter,
                                  PrimitivePhaseOursRootExpand);
}

Table JTFPosjEQWithProfilePhases(vector<Table> tables,
                             const vector<int> &parent,
                             int root,
                             const vector<int> &joinColInParent,
                             const vector<int> &joinColInChild,
                             const vector<int> &tableKeys,
                             int materializedOutputRows,
                             int degreeProfilePhase,
                             int oidaProfilePhase)
{
    int previousPrimitivePhase = getPrimitiveProfilePhase();
    setPrimitiveProfilePhase(degreeProfilePhase);
    vector<vector<int>> delta = JTFPosjEQDegrees(tables, root, parent,
                                             joinColInParent, joinColInChild);
    setPrimitiveProfilePhase(oidaProfilePhase);
    Table result = OIDA(std::move(tables), parent, root, joinColInParent, joinColInChild,
                         tableKeys, delta, materializedOutputRows);
    setPrimitiveProfilePhase(previousPrimitivePhase);
    return result;
}
