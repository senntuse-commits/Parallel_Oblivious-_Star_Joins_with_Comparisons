#pragma once
#include <iostream>
#include <vector>
#include <cstdint>

class BitonicSorter
{
private:
    int length;
    std::vector<std::vector<int>> array;
    std::vector<uint64_t> packedRows;
    int rowWidth = 0;
    int wordsPerRow = 0;
    std::vector<int> keyCols; // The specified sort column index.
    bool dire;                // Sort direction: true for ascending, false for descending.

    void bitonic_sort(int lowbound, int len, bool direction);

    void bitonic_merge(int lowbound, int len, bool direction);

    void compare_and_swap(int i, int j, bool direction);

    static int greatest_power_of_two_less_than(int value);

    void packRows();

    void unpackRows();

    int packedValue(int row, int col) const;

public:
    BitonicSorter(std::vector<std::vector<int>> arr, std::vector<int> keyColumns, bool direction);

    void Sorter();

    void printData();

    std::vector<std::vector<int>> getSortedData();

    std::vector<std::vector<int>> takeSortedData();
};
