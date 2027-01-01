#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "../../../vendor/doctest.h"

#include "list.h"

#include <algorithm>
#include <cstdlib>
#include <iterator>
#include <list>
#include <memory>
#include <numeric>
#include <string>
#include <type_traits>
#include <utility>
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

struct Point {
	int x;
	int y;
};

template <typename T> std::vector<T> contents(const List<T> &list) {
	return std::vector<T>(list.begin(), list.end());
}

template <typename T> std::vector<T> backwards(const List<T> &list) {
	std::vector<T> result;
	for (auto it = list.end(); it != list.begin();) {
		--it;
		result.push_back(*it);
	}
	return result;
}

static_assert(std::bidirectional_iterator<List<int>::iterator>);
static_assert(std::bidirectional_iterator<List<int>::const_iterator>);
static_assert(std::is_convertible_v<List<int>::iterator, List<int>::const_iterator>);
static_assert(!std::is_convertible_v<List<int>::const_iterator, List<int>::iterator>);
static_assert(std::is_same_v<decltype(*std::declval<List<int>::iterator>()), int &>);
static_assert(std::is_same_v<decltype(*std::declval<List<int>::const_iterator>()), const int &>);
static_assert(std::is_nothrow_move_constructible_v<List<int>>);

TEST_CASE("new list is empty") {
	List<int> list;

	CHECK(list.empty());
	CHECK(list.size() == 0);
	CHECK(list.begin() == list.end());
}

TEST_CASE("push_back appends") {
	List<int> list;

	list.push_back(1);
	CHECK(list.front() == 1);
	CHECK(list.back() == 1);
	list.push_back(2);
	list.push_back(3);
	CHECK(list.size() == 3);
	CHECK(list.front() == 1);
	CHECK(list.back() == 3);
	CHECK(contents(list) == std::vector<int>{1, 2, 3});
}

TEST_CASE("push_front prepends") {
	List<int> list;

	list.push_front(1);
	list.push_front(2);
	list.push_front(3);
	CHECK(list.size() == 3);
	CHECK(list.front() == 3);
	CHECK(list.back() == 1);
	CHECK(contents(list) == std::vector<int>{3, 2, 1});
}

TEST_CASE("links are consistent in both directions") {
	List<int> list;
	list.push_back(2);
	list.push_front(1);
	list.push_back(3);
	list.push_front(0);

	CHECK(contents(list) == std::vector<int>{0, 1, 2, 3});
	CHECK(backwards(list) == std::vector<int>{3, 2, 1, 0});
}

TEST_CASE("pop_back and pop_front") {
	List<int> list{1, 2, 3, 4};

	list.pop_back();
	CHECK(contents(list) == std::vector<int>{1, 2, 3});
	list.pop_front();
	CHECK(contents(list) == std::vector<int>{2, 3});
	CHECK(backwards(list) == std::vector<int>{3, 2});
	list.pop_front();
	list.pop_back();
	CHECK(list.empty());
	CHECK(list.begin() == list.end());
}

TEST_CASE("list works again after it was emptied") {
	List<int> list;

	for (int round = 0; round < 100; ++round) {
		list.push_back(round);
		REQUIRE(list.front() == round);
		list.pop_front();
		REQUIRE(list.empty());
		list.push_front(round);
		REQUIRE(list.back() == round);
		list.pop_back();
		REQUIRE(list.empty());
	}
}

TEST_CASE("initializer list constructor") {
	List<std::string> list{"a", "b", "c"};

	CHECK(list.size() == 3);
	CHECK(contents(list) == std::vector<std::string>{"a", "b", "c"});
}

TEST_CASE("front and back return references") {
	List<std::string> list{"a", "b"};

	list.front() += "!";
	list.back() = "z";
	CHECK(contents(list) == std::vector<std::string>{"a!", "z"});

	const List<std::string> &view = list;
	CHECK(view.front() == "a!");
	CHECK(view.back() == "z");
}

TEST_CASE("push copies an lvalue and moves an rvalue") {
	List<std::string> list;
	std::string kept = "kept";
	std::string given = "a string long enough to live on the heap";
	std::string other = "another string long enough to live on the heap";

	list.push_back(kept);
	list.push_back(std::move(given));
	list.push_front(std::move(other));
	CHECK(kept == "kept");
	CHECK(given.empty());
	CHECK(other.empty());
	CHECK(list.size() == 3);
}

TEST_CASE("emplace_back and emplace_front construct in place") {
	List<std::string> list;

	std::string &last = list.emplace_back(3, 'x');
	std::string &first = list.emplace_front(2, 'y');
	CHECK(last == "xxx");
	CHECK(first == "yy");
	CHECK(&last == &list.back());
	CHECK(&first == &list.front());
}

TEST_CASE("works with a type that has no default constructor") {
	List<NoDefault> list;

	list.emplace_back(7);
	list.push_front(NoDefault(6));
	CHECK(list.front().value == 6);
	CHECK(list.back().value == 7);
}

TEST_CASE("works with a move-only type") {
	List<std::unique_ptr<int>> list;

	list.push_back(std::make_unique<int>(2));
	list.push_front(std::make_unique<int>(1));
	list.emplace_back(std::make_unique<int>(3));
	int sum = 0;
	for (const std::unique_ptr<int> &item : list) {
		sum += *item;
	}
	CHECK(sum == 6);
}

TEST_CASE("every element is destroyed exactly once") {
	Tracked::alive = 0;
	{
		List<Tracked> list;
		list.emplace_back(1);
		list.emplace_front(2);
		list.emplace_back(3);
		CHECK(Tracked::alive == 3);
		list.pop_front();
		CHECK(Tracked::alive == 2);
		list.pop_back();
		CHECK(Tracked::alive == 1);
	}
	CHECK(Tracked::alive == 0);
}

TEST_CASE("clear removes everything and the list stays usable") {
	Tracked::alive = 0;
	List<Tracked> list;
	for (int i = 0; i < 10; ++i) {
		list.emplace_back(i);
	}

	list.clear();
	CHECK(list.empty());
	CHECK(list.begin() == list.end());
	CHECK(Tracked::alive == 0);

	list.clear();
	list.emplace_back(42);
	CHECK(list.front().value == 42);
	CHECK(list.back().value == 42);
	list.clear();
}

TEST_CASE("iterator walks forward and backward") {
	List<int> list{1, 2, 3};

	auto it = list.begin();
	CHECK(*it == 1);
	++it;
	CHECK(*it == 2);
	CHECK(*it++ == 2);
	CHECK(*it == 3);
	++it;
	CHECK(it == list.end());
	--it;
	CHECK(*it == 3);
	CHECK(*it-- == 3);
	CHECK(*it == 2);
	--it;
	CHECK(it == list.begin());
}

TEST_CASE("iterator gives write access, const_iterator read access") {
	List<int> list{1, 2, 3};

	for (int &value : list) {
		value *= 10;
	}
	CHECK(contents(list) == std::vector<int>{10, 20, 30});

	List<int>::const_iterator read = list.begin();
	CHECK(*read == 10);
	CHECK(read == list.begin());
	CHECK(list.cbegin() == list.begin());
	CHECK(list.cend() == list.end());
}

TEST_CASE("arrow operator reaches members") {
	List<Point> list;
	list.push_back(Point{1, 2});

	auto it = list.begin();
	it->x = 5;
	CHECK(it->x == 5);
	CHECK(it->y == 2);
	CHECK(list.cbegin()->x == 5);
}

TEST_CASE("works with standard algorithms") {
	List<int> list{3, 1, 4, 1, 5, 9, 2, 6};

	CHECK(std::distance(list.begin(), list.end()) == 8);
	CHECK(std::accumulate(list.begin(), list.end(), 0) == 31);
	CHECK(*std::find(list.begin(), list.end(), 5) == 5);
	CHECK(std::find(list.begin(), list.end(), 7) == list.end());
	CHECK(std::count(list.begin(), list.end(), 1) == 2);
	CHECK(*std::max_element(list.begin(), list.end()) == 9);

	std::reverse(list.begin(), list.end());
	CHECK(contents(list) == std::vector<int>{6, 2, 9, 5, 1, 4, 1, 3});

	std::vector<int> reversed(std::make_reverse_iterator(list.end()), std::make_reverse_iterator(list.begin()));
	CHECK(reversed == std::vector<int>{3, 1, 4, 1, 5, 9, 2, 6});
}

TEST_CASE("insert puts the element before the position and returns it") {
	List<int> list{1, 3};

	auto middle = list.insert(++list.begin(), 2);
	CHECK(*middle == 2);
	CHECK(contents(list) == std::vector<int>{1, 2, 3});

	auto first = list.insert(list.begin(), 0);
	CHECK(first == list.begin());
	auto last = list.insert(list.end(), 4);
	CHECK(*last == 4);
	CHECK(++last == list.end());

	CHECK(list.size() == 5);
	CHECK(contents(list) == std::vector<int>{0, 1, 2, 3, 4});
	CHECK(backwards(list) == std::vector<int>{4, 3, 2, 1, 0});
}

TEST_CASE("insert into an empty list") {
	List<std::string> list;
	std::string text = "a string long enough to live on the heap";

	list.insert(list.end(), std::move(text));
	CHECK(text.empty());
	CHECK(list.size() == 1);
	CHECK(list.front() == list.back());
}

TEST_CASE("emplace constructs in the middle") {
	List<std::string> list{"a", "c"};

	auto it = list.emplace(++list.begin(), 2, 'b');
	CHECK(*it == "bb");
	CHECK(contents(list) == std::vector<std::string>{"a", "bb", "c"});
}

TEST_CASE("erase removes the element and returns the next one") {
	List<int> list{1, 2, 3, 4};

	auto after = list.erase(++list.begin());
	CHECK(*after == 3);
	CHECK(contents(list) == std::vector<int>{1, 3, 4});

	after = list.erase(list.begin());
	CHECK(after == list.begin());
	CHECK(*after == 3);

	after = list.erase(--list.end());
	CHECK(after == list.end());
	CHECK(contents(list) == std::vector<int>{3});
	CHECK(backwards(list) == std::vector<int>{3});

	after = list.erase(list.begin());
	CHECK(after == list.end());
	CHECK(list.empty());
}

TEST_CASE("erase in a loop removes every even number") {
	List<int> list{1, 2, 3, 4, 5, 6, 8, 9};

	for (auto it = list.begin(); it != list.end();) {
		if (*it % 2 == 0) {
			it = list.erase(it);
		} else {
			++it;
		}
	}
	CHECK(contents(list) == std::vector<int>{1, 3, 5, 9});
	CHECK(list.size() == 4);
}

TEST_CASE("iterators and references survive changes elsewhere") {
	List<int> list{1, 2, 3};
	auto second = ++list.begin();
	int &value = *second;

	list.push_front(0);
	list.push_back(4);
	list.insert(second, 9);
	list.erase(list.begin());
	list.pop_back();

	CHECK(*second == 2);
	CHECK(&value == &*second);
	CHECK(contents(list) == std::vector<int>{1, 9, 2, 3});
	CHECK(*std::prev(second) == 9);
	CHECK(*std::next(second) == 3);
}

TEST_CASE("copy constructor makes an independent copy") {
	List<std::string> original{"a", "b", "c"};

	List<std::string> copy(original);
	copy.front() = "changed";
	copy.push_back("d");

	CHECK(contents(original) == std::vector<std::string>{"a", "b", "c"});
	CHECK(contents(copy) == std::vector<std::string>{"changed", "b", "c", "d"});
	CHECK(backwards(copy) == std::vector<std::string>{"d", "c", "b", "changed"});
}

TEST_CASE("copy of an empty list is empty and usable") {
	List<int> original;

	List<int> copy(original);
	CHECK(copy.empty());
	CHECK(copy.begin() == copy.end());
	copy.push_back(1);
	CHECK(copy.front() == 1);
	CHECK(original.empty());
}

TEST_CASE("copy assignment replaces the old contents") {
	Tracked::alive = 0;
	{
		List<Tracked> source;
		source.emplace_back(1);
		source.emplace_back(2);
		List<Tracked> target;
		target.emplace_back(7);
		target.emplace_back(8);
		target.emplace_back(9);

		target = source;
		CHECK(target.size() == 2);
		CHECK(target.front().value == 1);
		CHECK(target.back().value == 2);
		CHECK(source.size() == 2);
		CHECK(Tracked::alive == 4);
	}
	CHECK(Tracked::alive == 0);
}

TEST_CASE("self assignment keeps the contents") {
	List<int> list{1, 2, 3};

	List<int> &same = list;
	list = same;
	CHECK(contents(list) == std::vector<int>{1, 2, 3});
	CHECK(backwards(list) == std::vector<int>{3, 2, 1});
}

TEST_CASE("move constructor takes the nodes and leaves the source empty") {
	List<std::string> source{"a", "b", "c"};
	const std::string *first = &source.front();
	auto second = ++source.begin();

	List<std::string> target(std::move(source));
	CHECK(&target.front() == first);
	CHECK(*second == "b");
	CHECK(contents(target) == std::vector<std::string>{"a", "b", "c"});
	CHECK(backwards(target) == std::vector<std::string>{"c", "b", "a"});
	CHECK(++++second == target.end());

	CHECK(source.empty());
	CHECK(source.begin() == source.end());
	source.push_back("again");
	source.push_front("once");
	CHECK(contents(source) == std::vector<std::string>{"once", "again"});
	CHECK(target.size() == 3);
}

TEST_CASE("moving an empty list") {
	List<int> source;

	List<int> target(std::move(source));
	CHECK(target.empty());
	CHECK(target.begin() == target.end());
	target.push_back(1);
	source.push_back(2);
	CHECK(contents(target) == std::vector<int>{1});
	CHECK(contents(source) == std::vector<int>{2});
}

TEST_CASE("move assignment replaces the old contents") {
	Tracked::alive = 0;
	{
		List<Tracked> source;
		source.emplace_back(1);
		source.emplace_back(2);
		List<Tracked> target;
		target.emplace_back(9);

		target = std::move(source);
		CHECK(target.size() == 2);
		CHECK(target.front().value == 1);
		CHECK(target.back().value == 2);
	}
	CHECK(Tracked::alive == 0);
}

TEST_CASE("swap exchanges the contents") {
	List<int> a{1, 2, 3};
	List<int> b{9};

	a.swap(b);
	CHECK(contents(a) == std::vector<int>{9});
	CHECK(backwards(a) == std::vector<int>{9});
	CHECK(contents(b) == std::vector<int>{1, 2, 3});
	CHECK(backwards(b) == std::vector<int>{3, 2, 1});
	CHECK(a.size() == 1);
	CHECK(b.size() == 3);

	a.push_back(10);
	b.push_front(0);
	CHECK(contents(a) == std::vector<int>{9, 10});
	CHECK(contents(b) == std::vector<int>{0, 1, 2, 3});
}

TEST_CASE("swap with an empty list in both directions") {
	List<int> full{1, 2};
	List<int> empty;

	full.swap(empty);
	CHECK(full.empty());
	CHECK(full.begin() == full.end());
	CHECK(contents(empty) == std::vector<int>{1, 2});
	CHECK(backwards(empty) == std::vector<int>{2, 1});

	full.swap(empty);
	CHECK(empty.empty());
	CHECK(empty.begin() == empty.end());
	CHECK(contents(full) == std::vector<int>{1, 2});

	empty.push_back(7);
	CHECK(contents(empty) == std::vector<int>{7});
}

TEST_CASE("swap of two empty lists and swap with itself") {
	List<int> a;
	List<int> b;

	a.swap(b);
	CHECK(a.begin() == a.end());
	CHECK(b.begin() == b.end());

	List<int> c{1, 2, 3};
	c.swap(c);
	CHECK(contents(c) == std::vector<int>{1, 2, 3});
	CHECK(backwards(c) == std::vector<int>{3, 2, 1});
}

TEST_CASE("splice moves a whole list without copying") {
	Tracked::alive = 0;
	List<Tracked> target;
	target.emplace_back(1);
	target.emplace_back(4);
	List<Tracked> source;
	source.emplace_back(2);
	source.emplace_back(3);
	const Tracked *moved = &source.front();

	target.splice(--target.end(), source);
	CHECK(Tracked::alive == 4);
	CHECK(source.empty());
	CHECK(source.begin() == source.end());
	CHECK(target.size() == 4);
	CHECK(&*++target.begin() == moved);

	std::vector<int> values;
	for (const Tracked &item : target) {
		values.push_back(item.value);
	}
	CHECK(values == std::vector<int>{1, 2, 3, 4});

	source.emplace_back(5);
	CHECK(source.front().value == 5);
	target.clear();
	source.clear();
	CHECK(Tracked::alive == 0);
}

TEST_CASE("splice at the ends and with empty lists") {
	List<int> target{3, 4};
	List<int> head{1, 2};
	List<int> tail{5, 6};
	List<int> nothing;

	target.splice(target.begin(), head);
	target.splice(target.end(), tail);
	target.splice(target.begin(), nothing);
	CHECK(contents(target) == std::vector<int>{1, 2, 3, 4, 5, 6});
	CHECK(backwards(target) == std::vector<int>{6, 5, 4, 3, 2, 1});
	CHECK(target.size() == 6);

	nothing.splice(nothing.end(), target);
	CHECK(target.empty());
	CHECK(contents(nothing) == std::vector<int>{1, 2, 3, 4, 5, 6});
}

TEST_CASE("splice moves one element from another list") {
	List<int> target{1, 3};
	List<int> source{7, 2, 8};
	auto element = ++source.begin();

	target.splice(++target.begin(), source, element);
	CHECK(contents(target) == std::vector<int>{1, 2, 3});
	CHECK(contents(source) == std::vector<int>{7, 8});
	CHECK(backwards(source) == std::vector<int>{8, 7});
	CHECK(target.size() == 3);
	CHECK(source.size() == 2);
	CHECK(*element == 2);
}

TEST_CASE("splice moves an element inside the same list") {
	List<int> list{1, 2, 3, 4};
	auto third = ++++list.begin();

	list.splice(list.begin(), list, third);
	CHECK(contents(list) == std::vector<int>{3, 1, 2, 4});
	CHECK(backwards(list) == std::vector<int>{4, 2, 1, 3});
	CHECK(list.size() == 4);
	CHECK(third == list.begin());

	list.splice(list.end(), list, list.begin());
	CHECK(contents(list) == std::vector<int>{1, 2, 4, 3});

	list.splice(list.begin(), list, list.begin());
	list.splice(++list.begin(), list, list.begin());
	CHECK(contents(list) == std::vector<int>{1, 2, 4, 3});
	CHECK(list.size() == 4);
}

TEST_CASE("reverse flips the order in place") {
	List<std::string> list{"a", "b", "c", "d"};
	const std::string *first = &list.front();

	list.reverse();
	CHECK(contents(list) == std::vector<std::string>{"d", "c", "b", "a"});
	CHECK(backwards(list) == std::vector<std::string>{"a", "b", "c", "d"});
	CHECK(&list.back() == first);
	CHECK(list.size() == 4);

	list.push_back("z");
	list.push_front("y");
	CHECK(contents(list) == std::vector<std::string>{"y", "d", "c", "b", "a", "z"});
}

TEST_CASE("reverse of short lists") {
	List<int> empty;
	empty.reverse();
	CHECK(empty.begin() == empty.end());

	List<int> one{1};
	one.reverse();
	CHECK(contents(one) == std::vector<int>{1});

	List<int> two{1, 2};
	two.reverse();
	CHECK(contents(two) == std::vector<int>{2, 1});
	CHECK(backwards(two) == std::vector<int>{1, 2});
}

TEST_CASE("destroying a long list does not overflow the stack") {
	Tracked::alive = 0;
	{
		List<Tracked> list;
		for (int i = 0; i < 1000000; ++i) {
			list.emplace_back(i);
		}
		CHECK(list.size() == 1000000);
	}
	CHECK(Tracked::alive == 0);
}

TEST_CASE("random operations match std::list") {
	std::srand(12345);
	List<int> mine;
	std::list<int> reference;

	for (int step = 0; step < 20000; ++step) {
		const int action = std::rand() % 12;
		const int value = std::rand() % 1000;
		if (action < 3) {
			mine.push_back(value);
			reference.push_back(value);
		} else if (action < 5) {
			mine.push_front(value);
			reference.push_front(value);
		} else if (action < 7) {
			const std::size_t offset = static_cast<std::size_t>(std::rand()) % (reference.size() + 1);
			mine.insert(std::next(mine.begin(), static_cast<std::ptrdiff_t>(offset)), value);
			reference.insert(std::next(reference.begin(), static_cast<std::ptrdiff_t>(offset)), value);
		} else if (reference.empty()) {
			continue;
		} else if (action < 8) {
			mine.pop_back();
			reference.pop_back();
		} else if (action < 9) {
			mine.pop_front();
			reference.pop_front();
		} else if (action < 11) {
			const std::size_t offset = static_cast<std::size_t>(std::rand()) % reference.size();
			mine.erase(std::next(mine.begin(), static_cast<std::ptrdiff_t>(offset)));
			reference.erase(std::next(reference.begin(), static_cast<std::ptrdiff_t>(offset)));
		} else {
			mine.reverse();
			reference.reverse();
		}

		REQUIRE(mine.size() == reference.size());
		if (step % 50 == 0) {
			REQUIRE(std::equal(mine.begin(), mine.end(), reference.begin(), reference.end()));
			REQUIRE(backwards(mine) == std::vector<int>(reference.rbegin(), reference.rend()));
		}
	}
	CHECK(std::equal(mine.begin(), mine.end(), reference.begin(), reference.end()));
}
