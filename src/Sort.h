#ifndef sort_h
#define sort_h

#include "DynamicArray.h"

//Top-down merge sort of items[low, high). Ties take the left item first, so equal items keep their order.
//Descending flips the comparison, not the list.
template <typename T>
void sortRange(DynamicArray<T>& items, T* buffer, int low, int high, int (*compare)(const T&, const T&),
               bool descending) {
    if (high - low < 2)
        return;
    int middle = low + (high - low) / 2;
    sortRange(items, buffer, low, middle, compare, descending);
    sortRange(items, buffer, middle, high, compare, descending);
    int left = low;
    int right = middle;
    int next = low;
    while (left < middle && right < high)
    {
        int order = compare(items.get(left), items.get(right));
        if (descending)
            order = -order;
        if (order <= 0)
            buffer[next++] = items.get(left++);
        else
            buffer[next++] = items.get(right++);
    }
    while (left < middle)
        buffer[next++] = items.get(left++);
    while (right < high)
        buffer[next++] = items.get(right++);
    for (int i = low; i < high; i++)
        items.set(i, buffer[i]);
}

template <typename T>
void stableSort(DynamicArray<T>& items, int (*compare)(const T&, const T&), bool descending) {
    if (items.size() < 2)
        return;
    T* buffer = new T[items.size()];
    sortRange(items, buffer, 0, items.size(), compare, descending);
    delete[] buffer;
}

#endif
