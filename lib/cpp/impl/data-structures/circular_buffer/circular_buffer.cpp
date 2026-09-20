#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "../../../vendor/doctest.h"

#include "circular_buffer.h"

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

TEST_CASE("empty buffer") {
	CircularBuffer<int> b(3);
	int v = -1;

	CHECK(b.capacity() == 3);
	CHECK(b.size() == 0);
	CHECK(b.empty());
	CHECK_FALSE(b.full());
	CHECK_FALSE(b.pop(v));
	CHECK(v == -1);
}

TEST_CASE("zero capacity is rejected") {
	CHECK_THROWS_AS(CircularBuffer<int>(0), std::invalid_argument);
}

TEST_CASE("push and pop keep FIFO order") {
	CircularBuffer<int> b(3);
	int v = -1;

	REQUIRE(b.push(1));
	REQUIRE(b.push(2));
	CHECK(b.size() == 2);
	CHECK(b.front() == 1);
	CHECK(b.back() == 2);

	REQUIRE(b.pop(v));
	CHECK(v == 1);
	CHECK(b.front() == 2);
	CHECK(b.size() == 1);
}

TEST_CASE("rejects push when full") {
	CircularBuffer<int> b(3);

	REQUIRE(b.push(1));
	REQUIRE(b.push(2));
	REQUIRE(b.push(3));
	CHECK(b.full());

	CHECK_FALSE(b.push(4));
	CHECK(b.size() == 3);
	CHECK(b.front() == 1);
	CHECK(b.back() == 3);
}

TEST_CASE("indices wrap around the array") {
	CircularBuffer<int> b(3);
	int v = -1;

	b.push(1);
	b.push(2);
	b.push(3);
	b.pop(v);
	b.pop(v);
	REQUIRE(b.push(4));
	REQUIRE(b.push(5));

	CHECK(b.size() == 3);
	CHECK(b.front() == 3);
	CHECK(b.back() == 5);

	REQUIRE(b.pop(v));
	CHECK(v == 3);
	REQUIRE(b.pop(v));
	CHECK(v == 4);
	REQUIRE(b.pop(v));
	CHECK(v == 5);
	CHECK(b.empty());
}

TEST_CASE("survives many full laps") {
	CircularBuffer<int> b(4);
	int v = -1;

	for (int i = 0; i < 1000; ++i) {
		REQUIRE(b.push(i));
		REQUIRE(b.back() == i);
		REQUIRE(b.pop(v));
		REQUIRE(v == i);
	}
	CHECK(b.empty());
}

TEST_CASE("clear resets the buffer") {
	CircularBuffer<int> b(2);
	int v = -1;

	b.push(1);
	b.push(2);
	b.clear();

	CHECK(b.empty());
	CHECK_FALSE(b.pop(v));
	REQUIRE(b.push(3));
	REQUIRE(b.pop(v));
	CHECK(v == 3);
}

TEST_CASE("works with a non-trivial type") {
	CircularBuffer<std::string> b(2);
	std::string s;

	REQUIRE(b.push("hello"));
	REQUIRE(b.push("world"));
	CHECK_FALSE(b.push("!"));

	REQUIRE(b.pop(s));
	CHECK(s == "hello");
	REQUIRE(b.pop(s));
	CHECK(s == "world");
}

TEST_CASE("works with a type that has no default constructor") {
	CircularBuffer<NoDefault> b(2);
	NoDefault out(0);

	REQUIRE(b.push(NoDefault(7)));
	REQUIRE(b.pop(out));
	CHECK(out.value == 7);
}

TEST_CASE("constructs nothing until push, destroys everything at the end") {
	Tracked::alive = 0;
	{
		CircularBuffer<Tracked> b(4);
		CHECK(Tracked::alive == 0);

		b.push(Tracked(1));
		b.push(Tracked(2));
		CHECK(Tracked::alive == 2);

		Tracked out(0);
		b.pop(out);
		CHECK(Tracked::alive == 2);

		b.push(Tracked(3));
		b.clear();
		CHECK(Tracked::alive == 1);

		b.push(Tracked(4));
	}
	CHECK(Tracked::alive == 0);
}

TEST_CASE("copy constructor makes an independent buffer") {
	Tracked::alive = 0;
	{
		CircularBuffer<Tracked> a(3);
		a.push(Tracked(1));
		a.push(Tracked(2));

		CircularBuffer<Tracked> copy(a);
		CHECK(copy.size() == 2);
		CHECK(copy.capacity() == 3);
		CHECK(copy.front().value == 1);
		CHECK(copy.back().value == 2);
		CHECK(Tracked::alive == 4);

		Tracked out(0);
		copy.pop(out);
		CHECK(a.size() == 2);
		CHECK(a.front().value == 1);
	}
	CHECK(Tracked::alive == 0);
}

TEST_CASE("copy keeps the logical order after a wrap") {
	CircularBuffer<int> a(3);
	int v = -1;

	a.push(1);
	a.push(2);
	a.push(3);
	a.pop(v);
	a.pop(v);
	a.push(4);
	a.push(5);

	CircularBuffer<int> copy(a);
	REQUIRE(copy.pop(v));
	CHECK(v == 3);
	REQUIRE(copy.pop(v));
	CHECK(v == 4);
	REQUIRE(copy.pop(v));
	CHECK(v == 5);
}

TEST_CASE("move constructor steals the storage") {
	Tracked::alive = 0;
	{
		CircularBuffer<Tracked> a(3);
		a.push(Tracked(1));
		a.push(Tracked(2));

		CircularBuffer<Tracked> moved(std::move(a));
		CHECK(moved.size() == 2);
		CHECK(moved.front().value == 1);
		CHECK(Tracked::alive == 2);

		CHECK(a.size() == 0);
		CHECK(a.capacity() == 0);
	}
	CHECK(Tracked::alive == 0);
}

TEST_CASE("assignment copies and moves") {
	Tracked::alive = 0;
	{
		CircularBuffer<Tracked> a(3);
		a.push(Tracked(1));
		a.push(Tracked(2));

		CircularBuffer<Tracked> assigned(1);
		assigned.push(Tracked(9));
		assigned = a;
		CHECK(assigned.size() == 2);
		CHECK(assigned.capacity() == 3);
		CHECK(assigned.front().value == 1);
		CHECK(Tracked::alive == 4);

		CircularBuffer<Tracked> moveAssigned(1);
		moveAssigned = std::move(assigned);
		CHECK(moveAssigned.size() == 2);
		CHECK(moveAssigned.front().value == 1);
	}
	CHECK(Tracked::alive == 0);
}

TEST_CASE("self-assignment leaves the buffer intact") {
	CircularBuffer<int> a(3);
	a.push(1);
	a.push(2);

	CircularBuffer<int>& ref = a;
	a = ref;

	CHECK(a.size() == 2);
	CHECK(a.front() == 1);
	CHECK(a.back() == 2);
}

TEST_CASE("swap exchanges contents") {
	CircularBuffer<int> a(2);
	CircularBuffer<int> b(4);
	a.push(1);
	b.push(7);
	b.push(8);

	a.swap(b);

	CHECK(a.capacity() == 4);
	CHECK(a.size() == 2);
	CHECK(a.front() == 7);
	CHECK(b.capacity() == 2);
	CHECK(b.size() == 1);
	CHECK(b.front() == 1);
}
