#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "../../../vendor/doctest.h"

#include "deque.h"

#include <deque>
#include <random>
#include <string>
#include <utility>

struct Tracked {
	static int alive;
	int value;

	explicit Tracked(int v) : value(v) { ++alive; }
	Tracked(const Tracked& other) : value(other.value) { ++alive; }
	Tracked(Tracked&& other) noexcept : value(other.value) { ++alive; }
	Tracked& operator=(const Tracked&) = default;
	Tracked& operator=(Tracked&&) noexcept = default;
	~Tracked() { --alive; }
};

int Tracked::alive = 0;

struct NoDefault {
	int value;
	explicit NoDefault(int v) : value(v) {}
};

TEST_CASE("default constructed deque is empty") {
	Deque<int> d;

	CHECK(d.size() == 0);
	CHECK(d.empty());
}

TEST_CASE("push to empty deque with zero capacity grows") {
	Deque<int> back;
	back.push_back(1);
	CHECK(back.size() == 1);
	CHECK(back.front() == 1);
	CHECK(back.back() == 1);

	Deque<int> front;
	front.push_front(2);
	CHECK(front.size() == 1);
	CHECK(front.front() == 2);
	CHECK(front.back() == 2);
}

TEST_CASE("push_back keeps order") {
	Deque<int> d;
	for (int i = 0; i < 5; ++i) {
		d.push_back(i);
	}

	REQUIRE(d.size() == 5);
	for (int i = 0; i < 5; ++i) {
		CHECK(d[i] == i);
	}
}

TEST_CASE("push_front reverses order") {
	Deque<int> d;
	for (int i = 0; i < 5; ++i) {
		d.push_front(i);
	}

	REQUIRE(d.size() == 5);
	for (int i = 0; i < 5; ++i) {
		CHECK(d[i] == 4 - i);
	}
}

TEST_CASE("mixed pushes from both ends") {
	Deque<int> d(4);
	d.push_back(2);
	d.push_front(1);
	d.push_back(3);
	d.push_front(0);

	REQUIRE(d.size() == 4);
	for (int i = 0; i < 4; ++i) {
		CHECK(d[i] == i);
	}
	CHECK(d.front() == 0);
	CHECK(d.back() == 3);
}

TEST_CASE("pops from both ends") {
	Deque<int> d;
	for (int i = 0; i < 4; ++i) {
		d.push_back(i);
	}

	d.pop_front();
	CHECK(d.front() == 1);
	d.pop_back();
	CHECK(d.back() == 2);
	CHECK(d.size() == 2);

	d.pop_back();
	d.pop_front();
	CHECK(d.empty());
}

TEST_CASE("wraps around the end of storage without growing") {
	Deque<int> d(4);
	d.push_back(0);
	d.push_back(1);
	d.push_back(2);
	d.pop_front();
	d.pop_front();
	d.push_back(3);
	d.push_back(4);
	d.push_back(5);

	CHECK(d.capacity() == 4);
	REQUIRE(d.size() == 4);
	for (int i = 0; i < 4; ++i) {
		CHECK(d[i] == i + 2);
	}
}

TEST_CASE("push_front at physical slot zero wraps to the last slot") {
	Deque<int> d(4);
	d.push_back(1);
	d.push_front(0);

	CHECK(d.capacity() == 4);
	CHECK(d[0] == 0);
	CHECK(d[1] == 1);
}

TEST_CASE("grow preserves logical order of a wrapped buffer") {
	Deque<int> d(4);
	d.push_back(2);
	d.push_back(3);
	d.push_front(1);
	d.push_front(0);
	d.push_back(4);

	CHECK(d.capacity() > 4);
	REQUIRE(d.size() == 5);
	for (int i = 0; i < 5; ++i) {
		CHECK(d[i] == i);
	}
}

TEST_CASE("operator[] and front/back return mutable references") {
	Deque<int> d;
	d.push_back(1);
	d.push_back(2);
	d.push_back(3);

	d[1] = 20;
	d.front() = 10;
	d.back() = 30;

	CHECK(d[0] == 10);
	CHECK(d[1] == 20);
	CHECK(d[2] == 30);
}

TEST_CASE("move-only push accepts rvalues") {
	Deque<std::string> d;
	std::string s = "hello";
	d.push_back(std::move(s));
	d.push_front(std::string("world"));

	CHECK(d.front() == "world");
	CHECK(d.back() == "hello");
}

TEST_CASE("works with types without default constructor") {
	Deque<NoDefault> d(2);
	d.push_back(NoDefault(1));
	d.push_front(NoDefault(0));
	d.push_back(NoDefault(2));

	REQUIRE(d.size() == 3);
	CHECK(d[0].value == 0);
	CHECK(d[1].value == 1);
	CHECK(d[2].value == 2);
}

TEST_CASE("copy is deep and independent") {
	Deque<int> a;
	a.push_back(1);
	a.push_front(0);

	Deque<int> b = a;
	b.push_back(2);
	b[0] = 100;

	CHECK(a.size() == 2);
	CHECK(a[0] == 0);
	CHECK(b.size() == 3);
	CHECK(b[0] == 100);
}

TEST_CASE("copy of a wrapped deque keeps logical order") {
	Deque<int> a(4);
	a.push_back(2);
	a.push_front(1);
	a.push_front(0);

	Deque<int> b = a;

	REQUIRE(b.size() == 3);
	for (int i = 0; i < 3; ++i) {
		CHECK(b[i] == i);
	}
}

TEST_CASE("move leaves source empty") {
	Deque<int> a;
	a.push_back(1);
	a.push_back(2);

	Deque<int> b = std::move(a);

	CHECK(b.size() == 2);
	CHECK(b[1] == 2);
	CHECK(a.size() == 0);
	CHECK(a.empty());
}

TEST_CASE("assignment replaces contents") {
	Deque<int> a;
	a.push_back(1);
	Deque<int> b;
	b.push_back(7);
	b.push_back(8);

	a = b;
	CHECK(a.size() == 2);
	CHECK(a[0] == 7);

	a = std::move(b);
	CHECK(a.size() == 2);
	CHECK(a[1] == 8);
}

TEST_CASE("clear destroys elements and keeps deque usable") {
	Tracked::alive = 0;
	{
		Deque<Tracked> d;
		for (int i = 0; i < 5; ++i) {
			d.push_back(Tracked(i));
		}
		d.clear();
		CHECK(d.empty());
		CHECK(Tracked::alive == 0);

		d.push_front(Tracked(42));
		CHECK(d.front().value == 42);
	}
	CHECK(Tracked::alive == 0);
}

TEST_CASE("no leaks or double destroys across grow, pop, copy and move") {
	Tracked::alive = 0;
	{
		Deque<Tracked> d(2);
		for (int i = 0; i < 10; ++i) {
			if (i % 2 == 0) {
				d.push_back(Tracked(i));
			} else {
				d.push_front(Tracked(i));
			}
		}
		CHECK(Tracked::alive == 10);

		d.pop_front();
		d.pop_back();
		CHECK(Tracked::alive == 8);

		Deque<Tracked> copy = d;
		CHECK(Tracked::alive == 16);

		Deque<Tracked> moved = std::move(copy);
		CHECK(Tracked::alive == 16);
	}
	CHECK(Tracked::alive == 0);
}

TEST_CASE("matches std::deque on random operations") {
	std::mt19937 rng(12345);
	std::uniform_int_distribution<int> op(0, 3);
	Deque<int> mine;
	std::deque<int> expected;

	for (int step = 0; step < 20000; ++step) {
		int kind = op(rng);
		if (kind == 0) {
			mine.push_back(step);
			expected.push_back(step);
		} else if (kind == 1) {
			mine.push_front(step);
			expected.push_front(step);
		} else if (kind == 2 && !expected.empty()) {
			mine.pop_back();
			expected.pop_back();
		} else if (kind == 3 && !expected.empty()) {
			mine.pop_front();
			expected.pop_front();
		}

		REQUIRE(mine.size() == expected.size());
		if (!expected.empty()) {
			REQUIRE(mine.front() == expected.front());
			REQUIRE(mine.back() == expected.back());
		}
	}

	for (std::size_t i = 0; i < expected.size(); ++i) {
		REQUIRE(mine[i] == expected[i]);
	}
}
