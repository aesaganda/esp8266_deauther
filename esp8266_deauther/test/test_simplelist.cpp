/* This software is licensed under the MIT License: https://github.com/spacehuhntech/esp8266_deauther */

// Host self-check for SimpleList.h (no Arduino toolchain needed):
//   g++ -std=c++11 -Wall -Wextra test_simplelist.cpp -o test_simplelist && ./test_simplelist

#include "../SimpleList.h"
#include <cassert>
#include <cstdio>

static int compareInt(int& a, int& b) {
    if (a < b) return -1;
    if (a > b) return 1;
    return 0;
}

struct Big {
    int  value;
    char padding[32];
};

int main() {
    SimpleList<int> list;

    // cache should stay valid across every mutation
    for (int i = 0; i < 10; i++) list.add(i * 10);
    assert(list.size() == 10);
    assert(list.get(0) == 0);
    assert(list.get(9) == 90);

    list.add(0, 5);  // insert at front, before cached nodes
    assert(list.size() == 11);
    assert(list.get(0) == 5);
    assert(list.get(1) == 0);
    assert(list.get(10) == 90);

    list.remove(0);
    assert(list.size() == 10);
    assert(list.get(0) == 0);
    assert(list.get(9) == 90);

    list.swap(1, 8);
    assert(list.get(1) == 80);
    assert(list.get(8) == 10);

    list.replace(0, -5);
    assert(list.get(0) == -5);

    list.setCompare(compareInt);
    assert(list.isSorted());
    assert(list.get(0) == -5);
    assert(list.get(1) == 10);
    assert(list.get(9) == 90);

    list.insert(15);
    assert(list.get(2) == 15);
    assert(list.size() == 11);
    assert(list.isSorted());

    // larger-than-pointer type exercises the pointer-swap branch
    SimpleList<Big> bigList;
    for (int i = 0; i < 6; i++) {
        Big item;
        item.value = i;
        bigList.add(item);
    }

    bigList.swap(1, 4);
    assert(bigList.size() == 6);
    assert(bigList.get(0).value == 0);
    assert(bigList.get(1).value == 4);
    assert(bigList.get(2).value == 2);
    assert(bigList.get(3).value == 3);
    assert(bigList.get(4).value == 1);
    assert(bigList.get(5).value == 5);

    bigList.swap(0, 5);
    assert(bigList.get(0).value == 5);
    assert(bigList.get(5).value == 0);
    assert(bigList.get(1).value == 4);

    bigList.swap(1, 2);  // adjacent
    assert(bigList.get(1).value == 2);
    assert(bigList.get(2).value == 4);

    // out-of-range operations must be ignored safely
    bigList.swap(0, 99);
    assert(bigList.size() == 6);
    assert(bigList.get(100).value == 0);

    // moveToEnd must keep a single-element list intact
    SimpleList<int> single;
    single.add(42);
    single.moveToEnd();
    assert(single.size() == 1);
    assert(single.get(0) == 42);

    SimpleList<int> multi;
    multi.add(1);
    multi.add(2);
    multi.add(3);
    multi.moveToEnd();
    assert(multi.get(0) == 2);
    assert(multi.get(1) == 3);
    assert(multi.get(2) == 1);

    printf("test_simplelist: all assertions passed\n");
    return 0;
}
