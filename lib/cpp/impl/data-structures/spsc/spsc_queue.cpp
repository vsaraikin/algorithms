#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "../../../vendor/doctest.h"

#include "spsc_queue.h"

#include <string>
#include <thread>

struct Tracked {
	static int alive;
	int value;

	explicit Tracked(int v) : value(v) { ++alive; }
	Tracked(const Tracked &other) : value(other.value) { ++alive; }
	Tracked(Tracked &&other) noexcept : value(other.value) { ++alive; }
	Tracked &operator=(const Tracked &) = default;
	Tracked &operator=(Tracked &&) noexcept = default;
	~Tracked() { --alive; }
};

int Tracked::alive = 0;

struct NoDefault {
	int value;
	explicit NoDefault(int v) : value(v) {}
};

TEST_CASE("empty queue") {
	SpscQueue<int> q(2);
	int v = -1;

	CHECK(q.capacity() == 2);
	CHECK(q.size() == 0);
	CHECK(q.empty());
	CHECK_FALSE(q.try_pop(v));
	CHECK(v == -1);
}

TEST_CASE("zero capacity is rejected") {
	CHECK_THROWS_AS(SpscQueue<int>(0), std::invalid_argument);
}

TEST_CASE("push and pop keep FIFO order") {
	SpscQueue<int> q(2);
	int v = -1;

	REQUIRE(q.try_push(10));
	REQUIRE(q.try_push(20));
	CHECK(q.size() == 2);

	REQUIRE(q.try_pop(v));
	CHECK(v == 10);
	REQUIRE(q.try_pop(v));
	CHECK(v == 20);
	CHECK(q.empty());
}

TEST_CASE("rejects push when full") {
	SpscQueue<int> q(2);

	REQUIRE(q.try_push(1));
	REQUIRE(q.try_push(2));
	CHECK_FALSE(q.try_push(3));
	CHECK(q.size() == 2);
}

TEST_CASE("survives many full laps") {
	SpscQueue<int> q(2);
	int v = -1;

	for (int i = 0; i < 1000; ++i) {
		REQUIRE(q.try_push(i));
		REQUIRE(q.try_pop(v));
		REQUIRE(v == i);
	}
	CHECK(q.empty());
}

TEST_CASE("emplace constructs in place") {
	SpscQueue<std::string> q(4);
	std::string s;

	REQUIRE(q.try_emplace(5, 'a'));
	REQUIRE(q.try_pop(s));
	CHECK(s == "aaaaa");
}

TEST_CASE("works with a type that has no default constructor") {
	SpscQueue<NoDefault> q(2);
	NoDefault out(0);

	REQUIRE(q.try_emplace(7));
	REQUIRE(q.try_pop(out));
	CHECK(out.value == 7);
}

TEST_CASE("destructor destroys what is left inside") {
	Tracked::alive = 0;
	{
		SpscQueue<Tracked> q(4);
		CHECK(Tracked::alive == 0);

		q.try_emplace(1);
		q.try_emplace(2);
		CHECK(Tracked::alive == 2);

		Tracked out(0);
		q.try_pop(out);
		CHECK(Tracked::alive == 2);
	}
	CHECK(Tracked::alive == 0);
}

TEST_CASE("one producer and one consumer pass a million items") {
	constexpr int kCount = 1000000;
	SpscQueue<int> q(1024);

	std::thread producer([&q] {
		for (int i = 0; i < kCount; ++i) {
			while (!q.try_push(i)) {
			}
		}
	});

	long long sum = 0;
	int v = 0;
	bool ordered = true;
	for (int i = 0; i < kCount; ++i) {
		while (!q.try_pop(v)) {
		}
		ordered = ordered && v == i;
		sum += v;
	}
	producer.join();

	CHECK(ordered);
	CHECK(sum == static_cast<long long>(kCount) * (kCount - 1) / 2);
	CHECK(q.empty());
}

TEST_CASE("front and pop consume without moving out") {
	SpscQueue<std::string> q(2);
	CHECK(q.front() == nullptr);
	REQUIRE(q.try_push("a"));
	REQUIRE(q.try_push("b"));
	REQUIRE(q.front() != nullptr);
	CHECK(*q.front() == "a");
	q.pop();
	CHECK(*q.front() == "b");
	q.pop();
	CHECK(q.front() == nullptr);
	CHECK(q.empty());
}

TEST_CASE("size across the wrap point") {
	SpscQueue<int> q(3);
	int v = 0;
	for (int lap = 0; lap < 10; ++lap) {
		REQUIRE(q.try_push(1));
		REQUIRE(q.try_push(2));
		CHECK(q.size() == 2);
		REQUIRE(q.try_pop(v));
		REQUIRE(q.try_pop(v));
		CHECK(q.size() == 0);
	}
}

TEST_CASE("front and pop across threads with strings") {
	constexpr int kCount = 200000;
	SpscQueue<std::string> q(64);
	std::thread producer([&q] {
		for (int i = 0; i < kCount; ++i) {
			while (!q.try_emplace(std::to_string(i))) {
			}
		}
	});
	bool ordered = true;
	for (int i = 0; i < kCount; ++i) {
		std::string *item = nullptr;
		while ((item = q.front()) == nullptr) {
		}
		ordered = ordered && *item == std::to_string(i);
		q.pop();
	}
	producer.join();
	CHECK(ordered);
	CHECK(q.empty());
}
