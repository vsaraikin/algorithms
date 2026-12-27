#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "../../../vendor/doctest.h"

#include "mpsc_queue.h"

#include <atomic>
#include <memory>
#include <string>
#include <thread>
#include <vector>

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
	MpscQueue<int> q(4);
	int v = -1;

	CHECK(q.capacity() == 4);
	CHECK(q.size() == 0);
	CHECK(q.empty());
	CHECK_FALSE(q.try_pop(v));
	CHECK(v == -1);
}

TEST_CASE("zero capacity is rejected") {
	CHECK_THROWS_AS(MpscQueue<int>(0), std::invalid_argument);
}

TEST_CASE("capacity is exactly what was asked, not rounded") {
	CHECK(MpscQueue<int>(1).capacity() == 1);
	CHECK(MpscQueue<int>(3).capacity() == 3);
	CHECK(MpscQueue<int>(1000).capacity() == 1000);
}

TEST_CASE("push and pop keep FIFO order") {
	MpscQueue<int> q(4);
	int v = -1;

	REQUIRE(q.try_push(10));
	REQUIRE(q.try_push(20));
	REQUIRE(q.try_push(30));
	CHECK(q.size() == 3);

	REQUIRE(q.try_pop(v));
	CHECK(v == 10);
	REQUIRE(q.try_pop(v));
	CHECK(v == 20);
	REQUIRE(q.try_pop(v));
	CHECK(v == 30);
	CHECK(q.empty());
	CHECK_FALSE(q.try_pop(v));
}

TEST_CASE("rejects push when full") {
	MpscQueue<int> q(3);

	for (int i = 0; i < 3; ++i) {
		REQUIRE(q.try_push(i));
	}
	CHECK_FALSE(q.try_push(3));
	CHECK(q.size() == 3);

	int v = -1;
	REQUIRE(q.try_pop(v));
	CHECK(v == 0);
	CHECK(q.try_push(3));
	CHECK_FALSE(q.try_push(4));
}

TEST_CASE("queue of one element") {
	MpscQueue<int> q(1);
	int v = -1;

	for (int lap = 0; lap < 100; ++lap) {
		REQUIRE(q.try_push(lap));
		REQUIRE_FALSE(q.try_push(lap + 1));
		REQUIRE(q.try_pop(v));
		REQUIRE(v == lap);
		REQUIRE_FALSE(q.try_pop(v));
	}
}

TEST_CASE("survives many laps with a capacity that is not a power of two") {
	MpscQueue<int> q(3);
	int v = -1;

	for (int i = 0; i < 10000; ++i) {
		REQUIRE(q.try_push(i));
		REQUIRE(q.try_push(i + 1));
		REQUIRE(q.size() == 2);
		REQUIRE(q.try_pop(v));
		REQUIRE(v == i);
		REQUIRE(q.try_pop(v));
		REQUIRE(v == i + 1);
	}
	CHECK(q.empty());
}

TEST_CASE("push copies an lvalue and moves an rvalue") {
	MpscQueue<std::string> q(4);
	std::string kept = "kept";
	std::string given = "given";
	std::string out;

	REQUIRE(q.try_push(kept));
	REQUIRE(q.try_push(std::move(given)));
	CHECK(kept == "kept");

	REQUIRE(q.try_pop(out));
	CHECK(out == "kept");
	REQUIRE(q.try_pop(out));
	CHECK(out == "given");
}

TEST_CASE("emplace constructs in place") {
	MpscQueue<std::string> q(4);
	std::string s;

	REQUIRE(q.try_emplace(5, 'a'));
	REQUIRE(q.try_pop(s));
	CHECK(s == "aaaaa");
}

TEST_CASE("works with a type that has no default constructor") {
	MpscQueue<NoDefault> q(2);
	NoDefault out(0);

	REQUIRE(q.try_emplace(7));
	REQUIRE(q.try_pop(out));
	CHECK(out.value == 7);
}

TEST_CASE("works with a move-only type") {
	MpscQueue<std::unique_ptr<int>> q(2);
	std::unique_ptr<int> out;

	REQUIRE(q.try_push(std::make_unique<int>(42)));
	REQUIRE(q.try_pop(out));
	REQUIRE(out != nullptr);
	CHECK(*out == 42);
}

TEST_CASE("a rejected push leaves the argument untouched") {
	MpscQueue<std::unique_ptr<int>> q(1);
	REQUIRE(q.try_push(std::make_unique<int>(1)));

	std::unique_ptr<int> extra = std::make_unique<int>(2);
	CHECK_FALSE(q.try_push(std::move(extra)));
	REQUIRE(extra != nullptr);
	CHECK(*extra == 2);
}

TEST_CASE("constructs nothing until push and destroys on pop") {
	Tracked::alive = 0;
	{
		MpscQueue<Tracked> q(8);
		CHECK(Tracked::alive == 0);

		q.try_emplace(1);
		q.try_emplace(2);
		CHECK(Tracked::alive == 2);

		Tracked out(0);
		REQUIRE(q.try_pop(out));
		CHECK(out.value == 1);
		CHECK(Tracked::alive == 2);
	}
	CHECK(Tracked::alive == 0);
}

TEST_CASE("destructor destroys what is left inside after wrapping") {
	Tracked::alive = 0;
	{
		MpscQueue<Tracked> q(4);
		Tracked out(0);
		for (int i = 0; i < 3; ++i) {
			q.try_emplace(i);
			q.try_pop(out);
		}
		q.try_emplace(10);
		q.try_emplace(11);
		q.try_emplace(12);
		CHECK(Tracked::alive == 4);
	}
	CHECK(Tracked::alive == 0);
}

TEST_CASE("slots and counters do not share cache lines") {
	CHECK(sizeof(MpscQueue<char>) % 64 == 0);
	CHECK(alignof(MpscQueue<char>) == 64);
}

TEST_CASE("front and pop consume without moving out") {
	MpscQueue<std::string> q(2);

	CHECK(q.front() == nullptr);
	REQUIRE(q.try_push("a"));
	REQUIRE(q.try_push("b"));
	REQUIRE(q.front() != nullptr);
	CHECK(*q.front() == "a");
	CHECK(q.size() == 2);
	q.pop();
	REQUIRE(q.front() != nullptr);
	CHECK(*q.front() == "b");
	q.pop();
	CHECK(q.front() == nullptr);
	CHECK(q.empty());
}

TEST_CASE("many producers and one consumer keep every producer in order") {
	constexpr int producers = 4;
	constexpr int per_producer = 100000;
	struct Message {
		int producer;
		int number;
	};
	MpscQueue<Message> q(1024);

	std::vector<std::thread> threads;
	for (int p = 0; p < producers; ++p) {
		threads.emplace_back([&q, p] {
			for (int i = 0; i < per_producer; ++i) {
				while (!q.try_push(Message{p, i})) {
				}
			}
		});
	}

	std::vector<int> expected(producers, 0);
	bool ordered = true;
	Message message{-1, -1};
	for (int received = 0; received < producers * per_producer; ++received) {
		while (!q.try_pop(message)) {
		}
		ordered = ordered && message.number == expected[message.producer];
		++expected[message.producer];
	}
	for (std::thread &thread : threads) {
		thread.join();
	}

	CHECK(ordered);
	for (int p = 0; p < producers; ++p) {
		CHECK(expected[p] == per_producer);
	}
	CHECK(q.empty());
}

TEST_CASE("tiny queue under contention") {
	constexpr int producers = 3;
	constexpr int per_producer = 50000;
	constexpr long long total = static_cast<long long>(producers) * per_producer;
	MpscQueue<int> q(1);

	std::vector<std::thread> threads;
	for (int p = 0; p < producers; ++p) {
		threads.emplace_back([&q, p] {
			for (int i = 0; i < per_producer; ++i) {
				while (!q.try_push(p * per_producer + i)) {
				}
			}
		});
	}

	long long sum = 0;
	int v = -1;
	for (long long received = 0; received < total; ++received) {
		while (!q.try_pop(v)) {
		}
		sum += v;
	}
	for (std::thread &thread : threads) {
		thread.join();
	}

	CHECK(sum == total * (total - 1) / 2);
	CHECK(q.empty());
}

TEST_CASE("many producers pass strings, consumer reads through front and pop") {
	constexpr int producers = 3;
	constexpr int per_producer = 50000;
	MpscQueue<std::string> q(64);

	std::vector<std::thread> threads;
	for (int p = 0; p < producers; ++p) {
		threads.emplace_back([&q, p] {
			for (int i = 0; i < per_producer; ++i) {
				while (!q.try_emplace(std::to_string(p) + ":" + std::to_string(i))) {
				}
			}
		});
	}

	std::vector<int> expected(producers, 0);
	bool ordered = true;
	for (int received = 0; received < producers * per_producer; ++received) {
		std::string *text = nullptr;
		while ((text = q.front()) == nullptr) {
		}
		const int producer = (*text)[0] - '0';
		ordered = ordered && *text == std::to_string(producer) + ":" + std::to_string(expected[producer]);
		++expected[producer];
		q.pop();
	}
	for (std::thread &thread : threads) {
		thread.join();
	}

	CHECK(ordered);
	CHECK(q.empty());
}
