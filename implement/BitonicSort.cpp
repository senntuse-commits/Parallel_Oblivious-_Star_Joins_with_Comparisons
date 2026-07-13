#include "../include/BitonicSort.h"
#include "../include/PrimitiveProfile.h"

#include <utility>

#ifdef SGX_ENCLAVE_BUILD
#include "sgx_log.h"
#define cout sgx_cout
#define cerr sgx_cerr
#define endl sgx_endl
#endif

BitonicSorter::BitonicSorter(std::vector<std::vector<int>> arr, std::vector<int> keyColumns, bool direction)
    : length((int)arr.size()), array(std::move(arr)),
      keyCols(std::move(keyColumns)), dire(direction)
{
}

void BitonicSorter::packRows()
{
    rowWidth = array.empty() ? 0 : (int)array[0].size();
    wordsPerRow = (rowWidth + 1) / 2;
    packedRows.assign((size_t)length * wordsPerRow, 0);
    for (int row = 0; row < length; ++row)
    {
        for (int col = 0; col < rowWidth; ++col)
        {
            uint64_t &word = packedRows[(size_t)row * wordsPerRow + (col >> 1)];
            uint64_t value = (uint32_t)array[row][col];
            if (col & 1)
                word = (word & 0x00000000ffffffffULL) | (value << 32);
            else
                word = (word & 0xffffffff00000000ULL) | value;
        }
    }
    std::vector<std::vector<int>>().swap(array);
}

int BitonicSorter::packedValue(int row, int col) const
{
    uint64_t word = packedRows[(size_t)row * wordsPerRow + (col >> 1)];
    return (col & 1) ? (int)(uint32_t)(word >> 32)
                     : (int)(uint32_t)word;
}

void BitonicSorter::unpackRows()
{
    array.assign(length, std::vector<int>(rowWidth));
    for (int row = 0; row < length; ++row)
        for (int col = 0; col < rowWidth; ++col)
            array[row][col] = packedValue(row, col);
    std::vector<uint64_t>().swap(packedRows);
}

/*
Compare the values of the specified column between the i-th and j-th elements,
and decide whether to swap them based on the sort direction.
*/
void BitonicSorter::compare_and_swap(int i, int j, bool direction)
{
    if (i >= length || j >= length)
        return;

    // Determine the lexicographic order by examining every public key column.
    // The compare-exchange memory trace is independent of key values.
    unsigned int undecided = 1;
    unsigned int greater = 0;
    unsigned int less = 0;
    for (int k = 0; k < (int)keyCols.size(); ++k)
    {
        int col = keyCols[k];
        int left = packedValue(i, col);
        int right = packedValue(j, col);
        greater |= undecided & (unsigned int)(left > right);
        less |= undecided & (unsigned int)(left < right);
        undecided &= (unsigned int)(left == right);
    }

    unsigned int should_swap = direction ? greater : less;
    uint64_t mask = 0ULL - (uint64_t)should_swap;
    uint64_t *leftRow = packedRows.data() + (size_t)i * wordsPerRow;
    uint64_t *rightRow = packedRows.data() + (size_t)j * wordsPerRow;
    for (int word = 0; word < wordsPerRow; ++word)
    {
        uint64_t diff = (leftRow[word] ^ rightRow[word]) & mask;
        leftRow[word] ^= diff;
        rightRow[word] ^= diff;
    }
}

int BitonicSorter::greatest_power_of_two_less_than(int value)
{
    int power = 1;
    while ((power << 1) < value)
        power <<= 1;
    return power;
}

/*
Merge bitonic sequence: convert a segment of data into
a monotonic (ascending/descending) sequence.
*/
void BitonicSorter::bitonic_merge(int lowbound, int len, bool direction)
{
    if (len > 1)
    {
        int mid = greatest_power_of_two_less_than(len);
        for (int i = lowbound; i < lowbound + len - mid; ++i)
        {
            compare_and_swap(i, i + mid, direction);
        }
        bitonic_merge(lowbound, mid, direction);
        bitonic_merge(lowbound + mid, len - mid, direction);
    }
}

/*
Bitonic sort: first divide into an ascending and a descending sequence, then merge.
*/
void BitonicSorter::bitonic_sort(int lowbound, int len, bool direction)
{
    if (len > 1)
    {
        int left = len / 2;
        int right = len - left;
        bitonic_sort(lowbound, left, !direction);
        bitonic_sort(lowbound + left, right, direction);
        bitonic_merge(lowbound, len, direction);
    }
}

/* The sorting interface exposed to users */
void BitonicSorter::Sorter()
{
    PrimitiveProfileScope primitiveScope(PrimitiveSort);
    if(array.empty())
        return;
    packRows();
    bitonic_sort(0, length, dire);
    unpackRows();
}

void BitonicSorter::printData()
{
#ifdef SGX_ENCLAVE_BUILD
    return;
#else
    for (int i = 0; i < length; ++i)
    {
        for (int j = 0; j < array[i].size(); ++j)
        {
            std::cout << array[i][j] << " ";
        }
        std::cout << "\n";
    }
#endif
}

std::vector<std::vector<int>> BitonicSorter::getSortedData()
{
    return array;
}

std::vector<std::vector<int>> BitonicSorter::takeSortedData()
{
    return std::move(array);
}
