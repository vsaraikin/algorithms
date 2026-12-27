#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "../../../vendor/doctest.h"

#include "mpmc_queue.h"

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
	MpmcQueue<int> q(4);
	int v = -1;

	CHECK(q.capacity() == 4);
	CHECK(q.size() == 0);
	CHECK(q.empty());
	CHECK_FALSE(q.try_pop(v));
	CHECK(v == -1);
}

TEST_CASE("zero capacity is rejected") {
	CHECK_THROWS_AS(MpmcQueue<int>(0), std::invalid_argument);
}

TEST_CASE("capacity is exactly what was asked, not rounded") {
	CHECK(MpmcQueue<int>(1).capacity() == 1);
	CHECK(MpmcQueue<int>(3).capacity() == 3);
	CHECK(MpmcQueue<int>(1000).capacity() == 1000);
}

TEST_CASE("push and pop keep FIFO order") {
	MpmcQueue<int> q(4);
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
	MpmcQueue<int> q(3);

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
	MpmcQueue<int> q(1);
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
	MpmcQueue<int> q(3);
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
	MpmcQueue<std::string> q(4);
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
	MpmcQueue<std::string> q(4);
	std::string s;

	REQUIRE(q.try_emplace(5, 'a'));
	REQUIRE(q.try_pop(s));
	CHECK(s == "aaaaa");
}

TEST_CASE("works with a type that has no default constructor") {
	MpmcQueue<NoDefault> q(2);
	NoDefault out(0);

	REQUIRE(q.try_emplace(7));
	REQUIRE(q.try_pop(out));
	CHECK(out.value == 7);
}

TEST_CASE("works with a move-only type") {
	MpmcQueue<std::unique_ptr<int>> q(2);
	std::unique_ptr<int> out;

	REQUIRE(q.try_push(std::make_unique<int>(42)));
	REQUIRE(q.try_pop(out));
	REQUIRE(out != nullptr);
	CHECK(*out == 42);
}

TEST_CASE("a rejected push leaves the argument untouched") {
	MpmcQueue<std::unique_ptr<int>> q(1);
	REQUIRE(q.try_push(std::make_unique<int>(1)));

	std::unique_ptr<int> extra = std::make_unique<int>(2);
	CHECK_FALSE(q.try_push(std::move(extra)));
	REQUIRE(extra != nullptr);
	CHECK(*extra == 2);
}

TEST_CASE("constructs nothing until push and destroys on pop") {
	Tracked::alive = 0;
	{
		MpmcQueue<Tracked> q(8);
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
		MpmcQueue<Tracked> q(4);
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
	CHECK(sizeof(MpmcQueue<char>) % 64 == 0);
	CHECK(alignof(MpmcQueue<char>) == 64);
}

TEST_CASE("blocking push and pop in one thread") {
	MpmcQueue<std::string> q(2);
	std::string out;

	q.push("a");
	q.emplace(3, 'b');
	CHECK(q.size() == 2);
	q.pop(out);
	CHECK(out == "a");
	q.pop(out);
	CHECK(out == "bbb");
	CHECK(q.empty());
}

TEST_CASE("blocking pop waits for a push") {
	MpmcQueue<int> q(1);
	int v = -1;

	std::thread consumer([&q, &v] { q.pop(v); });
	q.push(7);
	consumer.join();

	CHECK(v == 7);
	CHECK(q.empty());
}

TEST_CASE("blocking push waits for room") {
	MpmcQueue<int> q(1);
	q.push(1);

	std::thread producer([&q] { q.push(2); });
	int v = -1;
	q.pop(v);
	CHECK(v == 1);
	q.pop(v);
	CHECK(v == 2);
	producer.join();
	CHECK(q.empty());
}

TEST_CASE("try operations: every item is delivered exactly once") {
	constexpr int producers = 4;
	constexpr int consumers = 4;
	constexpr int per_producer = 100000;
	constexpr int total = producers * per_producer;
	MpmcQueue<int> q(1000);

	std::vector<std::atomic<int>> seen(total);
	std::atomic<int> consumed{0};
	std::atomic<bool> ordered{true};

	std::vector<std::thread> threads;
	for (int p = 0; p < producers; ++p) {
		threads.emplace_back([&q, p] {
			for (int i = 0; i < per_producer; ++i) {
				while (!q.try_push(p * per_producer + i)) {
				}
			}
		});
	}
	for (int c = 0; c < consumers; ++c) {
		threads.emplace_back([&] {
			std::vector<int> last(producers, -1);
			int v = -1;
			while (consumed.load(std::memory_order_relaxed) < total) {
				if (!q.try_pop(v)) {
					continue;
				}
				consumed.fetch_add(1, std::memory_order_relaxed);
				seen[v].fetch_add(1, std::memory_order_relaxed);
				const int producer = v / per_producer;
				const int number = v % per_producer;
				if (number <= last[producer]) {
					ordered.store(false, std::memory_order_relaxed);
				}
				last[producer] = number;
			}
		});
	}
	for (std::thread &thread : threads) {
		thread.join();
	}

	bool exactly_once = true;
	for (int i = 0; i < total; ++i) {
		exactly_once = exactly_once && seen[i].load() == 1;
	}
	CHECK(consumed.load() == total);
	CHECK(exactly_once);
	CHECK(ordered.load());
	CHECK(q.empty());
}

TEST_CASE("blocking operations: every item is delivered exactly once") {
	constexpr int producers = 4;
	constexpr int consumers = 4;
	constexpr int per_producer = 50000;
	constexpr long long total = static_cast<long long>(producers) * per_producer;
	MpmcQueue<int> q(7);

	std::atomic<long long> sum{0};

	std::vector<std::thread> threads;
	for (int p = 0; p < producers; ++p) {
		threads.emplace_back([&q, p] {
			for (int i = 0; i < per_producer; ++i) {
				q.push(p * per_producer + i);
			}
		});
	}
	for (int c = 0; c < consumers; ++c) {
		threads.emplace_back([&q, &sum] {
			long long local = 0;
			int v = -1;
			for (int i = 0; i < per_producer; ++i) {
				q.pop(v);
				local += v;
			}
			sum.fetch_add(local, std::memory_order_relaxed);
		});
	}
	for (std::thread &thread : threads) {
		thread.join();
	}

	CHECK(sum.load() == total * (total - 1) / 2);
	CHECK(q.empty());
}

TEST_CASE("queue of one element under contention") {
	constexpr int producers = 3;
	constexpr int consumers = 3;
	constexpr int per_producer = 30000;
	constexpr long long total = static_cast<long long>(producers) * per_producer;
	MpmcQueue<int> q(1);

	std::atomic<long long> sum{0};
	std::atomic<long long> consumed{0};

	std::vector<std::thread> threads;
	for (int p = 0; p < producers; ++p) {
		threads.emplace_back([&q, p] {
			for (int i = 0; i < per_producer; ++i) {
				while (!q.try_push(p * per_producer + i)) {
				}
			}
		});
	}
	for (int c = 0; c < consumers; ++c) {
		threads.emplace_back([&] {
			int v = -1;
			while (consumed.load(std::memory_order_relaxed) < total) {
				if (q.try_pop(v)) {
					sum.fetch_add(v, std::memory_order_relaxed);
					consumed.fetch_add(1, std::memory_order_relaxed);
				}
			}
		});
	}
	for (std::thread &thread : threads) {
		thread.join();
	}

	CHECK(consumed.load() == total);
	CHECK(sum.load() == total * (total - 1) / 2);
	CHECK(q.empty());
}

TEST_CASE("strings across many producers and consumers") {
	constexpr int producers = 2;
	constexpr int consumers = 2;
	constexpr int per_producer = 50000;
	MpmcQueue<std::string> q(64);

	std::atomic<long long> length{0};

	std::vector<std::thread> threads;
	for (int p = 0; p < producers; ++p) {
		threads.emplace_back([&q] {
			for (int i = 0; i < per_producer; ++i) {
				q.emplace(static_cast<std::size_t>(i % 40 + 1), 'x');
			}
		});
	}
	for (int c = 0; c < consumers; ++c) {
		threads.emplace_back([&q, &length] {
			long long local = 0;
			std::string text;
			for (int i = 0; i < per_producer; ++i) {
				q.pop(text);
				local += static_cast<long long>(text.size());
			}
			length.fetch_add(local, std::memory_order_relaxed);
		});
	}
	for (std::thread &thread : threads) {
		thread.join();
	}

	long long expected = 0;
	for (int i = 0; i < per_producer; ++i) {
		expected += i % 40 + 1;
	}
	CHECK(length.load() == producers * expected);
	CHECK(q.empty());
}
