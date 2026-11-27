#ifndef dynamicarray_h
#define dynamicarray_h

//Growable array: when full it doubles, so push is O(1) amortised
template <typename T>
class DynamicArray {
public:
    DynamicArray() : items(new T[4]), count(0), allocated(4) {}

    DynamicArray(const DynamicArray& other) : items(nullptr), count(0), allocated(0) {
        *this = other;
    }

    DynamicArray& operator=(const DynamicArray& other) {
        if (this == &other)
            return *this;
        T* copy = new T[other.allocated];
        for (int i = 0; i < other.count; i++)
            copy[i] = other.items[i];
        delete[] items;
        items = copy;
        count = other.count;
        allocated = other.allocated;
        return *this;
    }

    ~DynamicArray() {
        delete[] items;
    }

    void push(const T& item) {
        if (count < allocated)
            items[count] = item;
        else
        {
            T* bigger = new T[allocated * 2];
            for (int i = 0; i < count; i++)
                bigger[i] = items[i];
            //Written before the old buffer is freed, because item may live in it
            bigger[count] = item;
            delete[] items;
            items = bigger;
            allocated = allocated * 2;
        }
        count++;
    }

    void pop() {
        count--;
    }

    T& get(int index) {
        return items[index];
    }

    const T& get(int index) const {
        return items[index];
    }

    void set(int index, const T& item) {
        items[index] = item;
    }

    T& back() {
        return items[count - 1];
    }

    const T& back() const {
        return items[count - 1];
    }

    int size() const {
        return count;
    }

    int capacity() const {
        return allocated;
    }

    void insertAt(int index, const T& item) {
        push(item);
        T value = items[count - 1];
        for (int i = count - 1; i > index; i--)
            items[i] = items[i - 1];
        items[index] = value;
    }

    void removeAt(int index) {
        for (int i = index; i < count - 1; i++)
            items[i] = items[i + 1];
        count--;
    }

    void clear() {
        count = 0;
    }

private:
    T* items;
    int count;
    int allocated;
};

#endif
