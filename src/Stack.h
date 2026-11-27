#ifndef stack_h
#define stack_h

#include "DynamicArray.h"

template <typename T>
class Stack {
public:
    void push(const T& item) {
        items.push(item);
    }

    T pop() {
        T item = items.back();
        items.pop();
        return item;
    }

    T& top() {
        return items.back();
    }

    bool isEmpty() const {
        return items.size() == 0;
    }

    int size() const {
        return items.size();
    }

    void clear() {
        items.clear();
    }

private:
    DynamicArray<T> items;
};

#endif
