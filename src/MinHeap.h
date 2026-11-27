#ifndef minheap_h
#define minheap_h

#include "DynamicArray.h"

//Keeps the limit largest items offered; the root is the smallest of them
template <typename T>
class MinHeap {
public:
    MinHeap(int maxItems, bool (*less)(const T&, const T&)) : limit(maxItems), lessThan(less) {}

    void offer(const T& item) {
        if (items.size() < limit)
        {
            items.push(item);
            siftUp(items.size() - 1);
        }
        else if (limit > 0 && lessThan(items.get(0), item))
        {
            items.set(0, item);
            siftDown(0);
        }
    }

    T pop() {
        T smallest = items.get(0);
        items.set(0, items.back());
        items.pop();
        siftDown(0);
        return smallest;
    }

    const T& top() const {
        return items.get(0);
    }

    int size() const {
        return items.size();
    }

    //The array behind the heap, only for the unit tests
    const T& at(int index) const {
        return items.get(index);
    }

private:
    DynamicArray<T> items;
    int limit;
    bool (*lessThan)(const T&, const T&);

    void swapItems(int a, int b) {
        T saved = items.get(a);
        items.set(a, items.get(b));
        items.set(b, saved);
    }

    void siftUp(int index) {
        while (index > 0)
        {
            int parent = (index - 1) / 2;
            if (!lessThan(items.get(index), items.get(parent)))
                return;
            swapItems(index, parent);
            index = parent;
        }
    }

    void siftDown(int index) {
        while (true)
        {
            int smallest = index;
            int left = 2 * index + 1;
            int right = left + 1;
            if (left < items.size() && lessThan(items.get(left), items.get(smallest)))
                smallest = left;
            if (right < items.size() && lessThan(items.get(right), items.get(smallest)))
                smallest = right;
            if (smallest == index)
                return;
            swapItems(index, smallest);
            index = smallest;
        }
    }
};

#endif
