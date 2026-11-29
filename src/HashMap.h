#ifndef hashmap_h
#define hashmap_h

#include <string>
#include "Hashing.h"
#include "DynamicArray.h"

inline unsigned long long hashKey(unsigned long long key) {
    return intHash(key);
}

inline unsigned long long hashKey(const std::string& key) {
    return fnv1a(key);
}

//Separate chaining; a new entry goes to the end of its chain
template <typename K, typename V>
class HashMap {
public:
    HashMap() : buckets(new Entry*[8]()), bucketTotal(8), count(0) {}

    HashMap(const HashMap&) = delete;
    HashMap& operator=(const HashMap&) = delete;

    ~HashMap() {
        clear();
        delete[] buckets;
    }

    void put(const K& key, const V& value) {
        Entry* existing = entryFor(key);
        if (existing != nullptr)
        {
            existing->value = value;
            return;
        }
        appendEntry(new Entry{key, value, nullptr});
        count++;
        //Load factor above 0.75, kept in integers
        if (4 * count > 3 * bucketTotal)
            grow();
    }

    V* find(const K& key) {
        Entry* entry = entryFor(key);
        if (entry == nullptr)
            return nullptr;
        return &entry->value;
    }

    const V* find(const K& key) const {
        Entry* entry = entryFor(key);
        if (entry == nullptr)
            return nullptr;
        return &entry->value;
    }

    bool contains(const K& key) const {
        return entryFor(key) != nullptr;
    }

    bool remove(const K& key) {
        int index = bucketOf(key);
        Entry* previous = nullptr;
        for (Entry* entry = buckets[index]; entry != nullptr; entry = entry->next)
        {
            if (entry->key == key)
            {
                if (previous == nullptr)
                    buckets[index] = entry->next;
                else
                    previous->next = entry->next;
                delete entry;
                count--;
                return true;
            }
            previous = entry;
        }
        return false;
    }

    int size() const {
        return count;
    }

    void clear() {
        for (int i = 0; i < bucketTotal; i++)
        {
            Entry* entry = buckets[i];
            while (entry != nullptr)
            {
                Entry* next = entry->next;
                delete entry;
                entry = next;
            }
            buckets[i] = nullptr;
        }
        count = 0;
    }

    //Swaps the whole contents in O(1), only the pointers and counts move
    void swapWith(HashMap& other) {
        Entry** myBuckets = buckets;
        int myTotal = bucketTotal;
        int myCount = count;
        buckets = other.buckets;
        bucketTotal = other.bucketTotal;
        count = other.count;
        other.buckets = myBuckets;
        other.bucketTotal = myTotal;
        other.count = myCount;
    }

    //Bucket order: never print in this order, sort first or walk by ID
    void collectKeys(DynamicArray<K>& out) const {
        for (int i = 0; i < bucketTotal; i++)
        {
            for (Entry* entry = buckets[i]; entry != nullptr; entry = entry->next)
                out.push(entry->key);
        }
    }

    //Raw layout, only for the unit tests
    int bucketCount() const {
        return bucketTotal;
    }

    void chainKeys(int bucket, DynamicArray<K>& out) const {
        for (Entry* entry = buckets[bucket]; entry != nullptr; entry = entry->next)
            out.push(entry->key);
    }

private:
    struct Entry {
        K key;
        V value;
        Entry* next;
    };

    Entry** buckets;
    int bucketTotal;
    int count;

    int bucketOf(const K& key) const {
        return (int)(hashKey(key) % bucketTotal);
    }

    Entry* entryFor(const K& key) const {
        for (Entry* entry = buckets[bucketOf(key)]; entry != nullptr; entry = entry->next)
        {
            if (entry->key == key)
                return entry;
        }
        return nullptr;
    }

    void appendEntry(Entry* entry) {
        int index = bucketOf(entry->key);
        if (buckets[index] == nullptr)
        {
            buckets[index] = entry;
            return;
        }
        Entry* last = buckets[index];
        while (last->next != nullptr)
            last = last->next;
        last->next = entry;
    }

    void grow() {
        Entry** old = buckets;
        int oldTotal = bucketTotal;
        bucketTotal = oldTotal * 2;
        buckets = new Entry*[bucketTotal]();
        //Old buckets in order, each chain front to back, every entry appended at its new chain's end
        for (int i = 0; i < oldTotal; i++)
        {
            Entry* entry = old[i];
            while (entry != nullptr)
            {
                Entry* next = entry->next;
                entry->next = nullptr;
                appendEntry(entry);
                entry = next;
            }
        }
        delete[] old;
    }
};

template <typename K>
class HashSet {
public:
    //False when the key was already there
    bool add(const K& key) {
        if (map.contains(key))
            return false;
        map.put(key, 1);
        return true;
    }

    bool contains(const K& key) const {
        return map.contains(key);
    }

    bool remove(const K& key) {
        return map.remove(key);
    }

    int size() const {
        return map.size();
    }

    void clear() {
        map.clear();
    }

    void collect(DynamicArray<K>& out) const {
        map.collectKeys(out);
    }

private:
    HashMap<K, char> map;
};

#endif
