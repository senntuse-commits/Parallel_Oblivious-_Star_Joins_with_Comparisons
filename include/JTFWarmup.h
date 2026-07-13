#pragma once
#include <vector>
#include <queue>
#include <algorithm>
#include <iostream>

using namespace std;
using Table = vector<vector<int>>;

pair<vector<Table>, long long> JTFWarmupFilter(vector<Table> &tables, const vector<int> &parent, int root,
                             const vector<int> &joinColInParent, const vector<int> &joinColInChild, const vector<int> &tableKeys);

Table JoinByJTFWarmup(vector<Table> &tables, const vector<int> &parent, int root,
                             const vector<int> &joinColInParent, const vector<int> &joinColInChild, const vector<int> &tableKeys,const int out_size);                        

double getLastJTFWarmupJoinParallelMs();
double getLastJTFWarmupJoinAugmentMs();
double getLastJTFWarmupJoinFillDimMs();
double getLastJTFWarmupJoinExpandMs();
double getLastJTFWarmupJoinAlignMs();
double getLastJTFWarmupJoinResultMs();
double getLastJTFWarmupFilterParallelMs();
double getLastJTFWarmupFilterUpMs();
double getLastJTFWarmupFilterMaterializeMs();
double getLastJTFWarmupFilterDownMs();
