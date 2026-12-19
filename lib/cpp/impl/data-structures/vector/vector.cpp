#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "../../../vendor/doctest.h"

#include "vector.h"

#include <algorithm>
#include <memory>
#include <random>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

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

struct alignas(64) CacheLineAligned {
	long value;
};

TEST_CASE("default constructed vector is empty and owns nothing") {
	Vector<int> v;

	CHECK(v.size() == 0);
	CHECK(v.capacity() == 0);
	CHECK(v.empty());
}

TEST_CASE("push_back appends in order") {
	Vector<int> v;
	for (int i = 0; i < 5; ++i) {
		v.push_back(i);
	}

	REQUIRE(v.size() == 5);
	for (int i = 0; i < 5; ++i) {
		CHECK(v[i] == i);
	}
	CHECK(v.front() == 0);
	CHECK(v.back() == 4);
}

TEST_CASE("capacity doubles starting from one") {
	Vector<int> v;
	std::vector<std::size_t> capacities;
	for (int i = 0; i < 9; ++i) {
		v.push_back(i);
		capacities.push_back(v.capacity());
	}

	CHECK(capacities == std::vector<std::size_t>{1, 2, 4, 4, 8, 8, 8, 8, 16});
}

TEST_CASE("reserve allocates exactly the requested capacity and keeps elements") {
	Vector<std::string> v;
	v.push_back("a");
	v.push_back("b");
	v.reserve(10);

	CHECK(v.capacity() == 10);
	REQUIRE(v.size() == 2);
	CHECK(v[0] == "a");
	CHECK(v[1] == "b");
}

TEST_CASE("reserve with smaller or equal capacity keeps the buffer") {
	Vector<int> v;
	v.reserve(8);
	v.push_back(1);
	const int* address = &v[0];

	v.reserve(8);
	v.reserve(3);

	CHECK(v.capacity() == 8);
	CHECK(&v[0] == address);
}

TEST_CASE("push_back within reserved capacity keeps references valid") {
	Vector<int> v;
	v.reserve(4);
	v.push_back(1);
	const int* address = &v[0];
	v.push_back(2);
	v.push_back(3);
	v.push_back(4);

	CHECK(&v[0] == address);
	CHECK(v.capacity() == 4);
}

TEST_CASE("pop_back removes the last element and keeps capacity") {
	Vector<int> v;
	v.push_back(1);
	v.push_back(2);
	v.push_back(3);
	v.pop_back();

	CHECK(v.size() == 2);
	CHECK(v.back() == 2);
	CHECK(v.capacity() == 4);
}

TEST_CASE("clear destroys elements and keeps capacity") {
	Vector<std::string> v;
	v.push_back("a");
	v.push_back("b");
	v.push_back("c");
	v.clear();

	CHECK(v.empty());
	CHECK(v.capacity() == 4);

	v.push_back("d");
	CHECK(v.front() == "d");
}

TEST_CASE("every constructed element is destroyed exactly once") {
	Tracked::alive = 0;
	{
		Vector<Tracked> v;
		for (int i = 0; i < 100; ++i) {
			v.emplace_back(i);
			CHECK(Tracked::alive == static_cast<int>(v.size()));
		}
		for (int i = 0; i < 40; ++i) {
			v.pop_back();
			CHECK(Tracked::alive == static_cast<int>(v.size()));
		}
		v.reserve(1000);
		CHECK(Tracked::alive == 60);
	}
	CHECK(Tracked::alive == 0);
}

TEST_CASE("works with types without default constructor") {
	Vector<NoDefault> v;
	v.reserve(4);
	v.emplace_back(7);
	v.push_back(NoDefault(8));

	CHECK(v[0].value == 7);
	CHECK(v[1].value == 8);
}

TEST_CASE("push_back moves from rvalues") {
	Vector<std::string> v;
	std::string source(100, 'x');
	const char* buffer = source.data();
	v.push_back(std::move(source));

	CHECK(v.back().data() == buffer);
}

TEST_CASE("holds move-only types across reallocation") {
	Vector<std::unique_ptr<int>> v;
	for (int i = 0; i < 20; ++i) {
		v.push_back(std::make_unique<int>(i));
	}

	for (int i = 0; i < 20; ++i) {
		CHECK(*v[i] == i);
	}
}

TEST_CASE("emplace_back forwards constructor arguments and returns the element") {
	Vector<std::string> v;
	std::string& added = v.emplace_back(3, 'z');

	CHECK(added == "zzz");
	CHECK(&added == &v.back());
}

TEST_CASE("storage honours over-aligned types") {
	Vector<CacheLineAligned> v;
	for (long i = 0; i < 10; ++i) {
		v.push_back(CacheLineAligned{i});
		CHECK(reinterpret_cast<std::uintptr_t>(&v[0]) % 64 == 0);
	}
}

TEST_CASE("resize grows with value-initialized elements within capacity") {
	Vector<int> v;
	v.reserve(4);
	v.push_back(1);
	v.push_back(2);
	const int* address = &v[0];
	v.resize(4);

	REQUIRE(v.size() == 4);
	CHECK(v.capacity() == 4);
	CHECK(&v[0] == address);
	CHECK(v[0] == 1);
	CHECK(v[1] == 2);
	CHECK(v[2] == 0);
	CHECK(v[3] == 0);
}

TEST_CASE("resize beyond capacity reallocates to exactly the new size") {
	Vector<int> v;
	v.push_back(1);
	v.push_back(2);
	v.resize(5);

	REQUIRE(v.size() == 5);
	CHECK(v.capacity() == 5);
	CHECK(v[1] == 2);
	CHECK(v[4] == 0);
}

TEST_CASE("resize shrinks by destroying the tail and keeps capacity") {
	Vector<std::string> v;
	for (const char* s : {"a", "b", "c", "d"}) {
		v.push_back(s);
	}
	v.resize(1);

	REQUIRE(v.size() == 1);
	CHECK(v.capacity() == 4);
	CHECK(v[0] == "a");
}

TEST_CASE("resize to the same size changes nothing") {
	Vector<int> v;
	v.push_back(1);
	v.push_back(2);
	v.push_back(3);
	const int* address = &v[0];
	v.resize(3);

	CHECK(v.size() == 3);
	CHECK(v.capacity() == 4);
	CHECK(&v[0] == address);
}

TEST_CASE("resize to zero empties the vector") {
	Vector<std::string> v;
	v.push_back("a");
	v.push_back("b");
	v.resize(0);

	CHECK(v.empty());
	CHECK(v.capacity() == 2);
}

TEST_CASE("resize on an empty vector creates default elements") {
	Vector<std::string> v;
	v.resize(3);

	REQUIRE(v.size() == 3);
	CHECK(v.capacity() == 3);
	CHECK(v[0].empty());
	CHECK(v[2].empty());
}

TEST_CASE("resize down then up does not resurrect old values") {
	Vector<int> v;
	for (int x : {7, 8, 9}) {
		v.push_back(x);
	}
	v.resize(1);
	v.resize(3);

	CHECK(v[0] == 7);
	CHECK(v[1] == 0);
	CHECK(v[2] == 0);
}

TEST_CASE("resize with a value fills new elements with copies") {
	Vector<std::string> v;
	v.push_back("a");
	v.resize(3, "x");

	REQUIRE(v.size() == 3);
	CHECK(v[0] == "a");
	CHECK(v[1] == "x");
	CHECK(v[2] == "x");
}

TEST_CASE("resize balances constructions and destructions") {
	Tracked::alive = 0;
	{
		Vector<Tracked> v;
		v.resize(100, Tracked(1));
		CHECK(Tracked::alive == 100);
		v.resize(40, Tracked(1));
		CHECK(Tracked::alive == 40);
		v.resize(70, Tracked(1));
		CHECK(Tracked::alive == 70);
	}
	CHECK(Tracked::alive == 0);
}

TEST_CASE("resize default-constructs move-only types") {
	Vector<std::unique_ptr<int>> v;
	v.push_back(std::make_unique<int>(1));
	v.resize(3);

	REQUIRE(v.size() == 3);
	CHECK(*v[0] == 1);
	CHECK(v[2] == nullptr);
}

TEST_CASE("move constructor steals the buffer") {
	Vector<int> source;
	source.push_back(1);
	source.push_back(2);
	const int* address = &source[0];

	Vector<int> target(std::move(source));

	CHECK(&target[0] == address);
	CHECK(target.size() == 2);
	CHECK(source.empty());
	CHECK(source.capacity() == 0);

	source.push_back(9);
	CHECK(source.back() == 9);
}

TEST_CASE("random push and pop match std::vector") {
	std::mt19937 generator(42);
	Vector<int> actual;
	std::vector<int> expected;

	for (int step = 0; step < 20000; ++step) {
		if (expected.empty() || generator() % 3 != 0) {
			int value = static_cast<int>(generator() % 1000);
			actual.push_back(value);
			expected.push_back(value);
		} else {
			actual.pop_back();
			expected.pop_back();
		}

		REQUIRE(actual.size() == expected.size());
		if (!expected.empty()) {
			REQUIRE(actual.front() == expected.front());
			REQUIRE(actual.back() == expected.back());
		}
	}

	for (std::size_t i = 0; i < expected.size(); ++i) {
		REQUIRE(actual[i] == expected[i]);
	}
}

TEST_CASE("count constructor creates value-initialized elements") {
	Vector<int> v(4);

	REQUIRE(v.size() == 4);
	CHECK(v.capacity() == 4);
	for (std::size_t i = 0; i < v.size(); ++i) {
		CHECK(v[i] == 0);
	}

	Vector<int> empty(0);
	CHECK(empty.empty());
}

TEST_CASE("initializer list constructor keeps order") {
	Vector<std::string> v = {"a", "b", "c"};

	REQUIRE(v.size() == 3);
	CHECK(v.capacity() == 3);
	CHECK(v[0] == "a");
	CHECK(v[2] == "c");
}

TEST_CASE("braces pick the initializer list and parentheses pick the count") {
	Vector<int> braces{3};
	Vector<int> parentheses(3);

	CHECK(braces.size() == 1);
	CHECK(braces[0] == 3);
	CHECK(parentheses.size() == 3);
}

TEST_CASE("copy constructor makes an independent copy") {
	Vector<std::string> source = {"a", "b", "c"};
	source.reserve(10);
	Vector<std::string> copy(source);

	REQUIRE(copy.size() == 3);
	CHECK(copy.capacity() == 3);
	CHECK(&copy[0] != &source[0]);

	copy[0] = "changed";
	CHECK(source[0] == "a");
}

TEST_CASE("copy assignment replaces contents and releases old elements") {
	Tracked::alive = 0;
	{
		Vector<Tracked> source;
		Vector<Tracked> target;
		for (int i = 0; i < 3; ++i) {
			source.emplace_back(i);
		}
		for (int i = 0; i < 10; ++i) {
			target.emplace_back(100 + i);
		}

		target = source;

		REQUIRE(target.size() == 3);
		CHECK(target[2].value == 2);
		CHECK(Tracked::alive == 6);
	}
	CHECK(Tracked::alive == 0);
}

TEST_CASE("self assignment keeps contents") {
	Vector<int> v = {1, 2, 3};
	Vector<int>& alias = v;
	v = alias;

	REQUIRE(v.size() == 3);
	CHECK(v[0] == 1);
	CHECK(v[2] == 3);
}

TEST_CASE("move assignment steals the buffer") {
	Vector<int> source = {1, 2, 3};
	const int* address = &source[0];
	Vector<int> target = {9};

	target = std::move(source);

	CHECK(&target[0] == address);
	CHECK(target.size() == 3);
}

TEST_CASE("range-for visits every element in order") {
	Vector<int> v = {1, 2, 3, 4};
	int sum = 0;
	for (int& x : v) {
		x *= 2;
		sum += x;
	}

	CHECK(sum == 20);
	CHECK(v[3] == 8);

	const Vector<int>& view = v;
	int count = 0;
	for (const int& x : view) {
		count += x > 0;
	}
	CHECK(count == 4);
}

TEST_CASE("begin equals end for an empty vector") {
	Vector<int> v;

	CHECK(v.begin() == v.end());
}

TEST_CASE("iterators work with standard algorithms") {
	Vector<int> v = {3, 1, 2};
	std::sort(v.begin(), v.end());

	CHECK(v[0] == 1);
	CHECK(v[1] == 2);
	CHECK(v[2] == 3);
	CHECK(v.end() - v.begin() == 3);
}

TEST_CASE("at returns the element or throws out_of_range") {
	Vector<int> v = {1, 2, 3};
	const Vector<int>& view = v;

	CHECK(v.at(2) == 3);
	CHECK(view.at(0) == 1);
	CHECK_THROWS_AS(v.at(3), std::out_of_range);
	CHECK_THROWS_AS(view.at(100), std::out_of_range);
}

TEST_CASE("insert in the middle shifts the tail right") {
	Vector<std::string> v = {"a", "b", "c", "d"};
	auto inserted = v.insert(v.begin() + 1, "x");

	REQUIRE(v.size() == 5);
	CHECK(inserted == v.begin() + 1);
	CHECK(v[0] == "a");
	CHECK(v[1] == "x");
	CHECK(v[2] == "b");
	CHECK(v[3] == "c");
	CHECK(v[4] == "d");
}

TEST_CASE("insert at the front and at the end") {
	Vector<int> v = {2, 3};
	v.insert(v.begin(), 1);
	v.insert(v.end(), 4);

	REQUIRE(v.size() == 4);
	for (int i = 0; i < 4; ++i) {
		CHECK(v[i] == i + 1);
	}
}

TEST_CASE("insert into an empty vector") {
	Vector<std::string> v;
	auto inserted = v.insert(v.begin(), "a");

	REQUIRE(v.size() == 1);
	CHECK(*inserted == "a");
}

TEST_CASE("insert before the last element of a single element vector") {
	Vector<std::string> v = {"b"};
	v.insert(v.begin(), "a");

	REQUIRE(v.size() == 2);
	CHECK(v[0] == "a");
	CHECK(v[1] == "b");
}

TEST_CASE("insert an element of the vector itself without reallocation") {
	Vector<std::string> v = {"a", "b", "c"};
	v.reserve(8);
	v.insert(v.begin(), v[2]);

	REQUIRE(v.size() == 4);
	CHECK(v[0] == "c");
	CHECK(v[1] == "a");
	CHECK(v[2] == "b");
	CHECK(v[3] == "c");
}

TEST_CASE("insert an element of the vector itself with reallocation") {
	Vector<std::string> v = {"a", "b", "c"};
	REQUIRE(v.size() == v.capacity());
	v.insert(v.begin(), v[2]);

	REQUIRE(v.size() == 4);
	CHECK(v[0] == "c");
	CHECK(v[3] == "c");
}

TEST_CASE("erase shifts the tail left and returns the next element") {
	Vector<std::string> v = {"a", "b", "c", "d"};
	auto next = v.erase(v.begin() + 1);

	REQUIRE(v.size() == 3);
	CHECK(*next == "c");
	CHECK(v[0] == "a");
	CHECK(v[1] == "c");
	CHECK(v[2] == "d");
	CHECK(v.capacity() == 4);
}

TEST_CASE("erase the first, the last and the only element") {
	Vector<int> v = {1, 2, 3};
	v.erase(v.begin());
	CHECK(v.front() == 2);

	auto end = v.erase(v.begin() + 1);
	CHECK(end == v.end());
	CHECK(v.size() == 1);

	v.erase(v.begin());
	CHECK(v.empty());
}

TEST_CASE("erase in a loop removes matching elements") {
	Vector<int> v = {1, 2, 3, 4, 5, 6};
	for (auto it = v.begin(); it != v.end();) {
		if (*it % 2 == 0) {
			it = v.erase(it);
		} else {
			++it;
		}
	}

	REQUIRE(v.size() == 3);
	CHECK(v[0] == 1);
	CHECK(v[1] == 3);
	CHECK(v[2] == 5);
}

TEST_CASE("insert and erase keep the live object count balanced") {
	Tracked::alive = 0;
	{
		Vector<Tracked> v;
		for (int i = 0; i < 10; ++i) {
			v.insert(v.begin() + i / 2, Tracked(i));
			CHECK(Tracked::alive == static_cast<int>(v.size()));
		}
		for (int i = 0; i < 5; ++i) {
			v.erase(v.begin() + i);
			CHECK(Tracked::alive == static_cast<int>(v.size()));
		}
	}
	CHECK(Tracked::alive == 0);
}

TEST_CASE("random insert and erase match std::vector") {
	std::mt19937 generator(7);
	Vector<std::string> actual;
	std::vector<std::string> expected;

	for (int step = 0; step < 5000; ++step) {
		if (expected.empty() || generator() % 3 != 0) {
			std::size_t index = generator() % (expected.size() + 1);
			std::string value = std::to_string(generator() % 1000) + std::string(30, 'q');
			actual.insert(actual.begin() + index, value);
			expected.insert(expected.begin() + index, value);
		} else {
			std::size_t index = generator() % expected.size();
			actual.erase(actual.begin() + index);
			expected.erase(expected.begin() + index);
		}

		REQUIRE(actual.size() == expected.size());
		for (std::size_t i = 0; i < expected.size(); ++i) {
			REQUIRE(actual[i] == expected[i]);
		}
	}
}
