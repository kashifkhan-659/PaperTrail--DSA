#ifndef ringqueue_h
#define ringqueue_h

//Growable circular buffer: push at the back, pop at the front, get(i) counts from the front
template <typename T>
class RingQueue {
public:
    RingQueue() : slots(new T[4]), head(0), count(0), allocated(4) {}

    RingQueue(const RingQueue& other) : slots(nullptr), head(0), count(0), allocated(0) {
        *this = other;
    }

    RingQueue& operator=(const RingQueue& other) {
        if (this == &other)
            return *this;
        T* copy = new T[other.allocated];
        for (int i = 0; i < other.count; i++)
            copy[i] = other.get(i);
        delete[] slots;
        slots = copy;
        head = 0;
        count = other.count;
        allocated = other.allocated;
        return *this;
    }

    ~RingQueue() {
        delete[] slots;
    }

    void push(const T& item) {
        if (count < allocated)
            slots[(head + count) % allocated] = item;
        else
        {
            //Full: copy front to back into a buffer twice the size, never overwrite
            T* bigger = new T[allocated * 2];
            for (int i = 0; i < count; i++)
                bigger[i] = get(i);
            bigger[count] = item;
            delete[] slots;
            slots = bigger;
            head = 0;
            allocated = allocated * 2;
        }
        count++;
    }

    T pop() {
        T item = slots[head];
        head = (head + 1) % allocated;
        count--;
        return item;
    }

    T& front() {
        return slots[head];
    }

    T& get(int index) {
        return slots[(head + index) % allocated];
    }

    const T& get(int index) const {
        return slots[(head + index) % allocated];
    }

    int size() const {
        return count;
    }

    void clear() {
        head = 0;
        count = 0;
    }

    //Raw layout, only for the unit tests
    int capacity() const {
        return allocated;
    }

    int headIndex() const {
        return head;
    }

    const T& slotAt(int index) const {
        return slots[index];
    }

private:
    T* slots;
    int head;
    int count;
    int allocated;
};

#endif
