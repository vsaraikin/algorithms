#pragma once

/*
 * List — doubly linked list, modelled on std::list.
 *
 * References:
 * https://en.cppreference.com/w/cpp/container/list
 * https://github.com/gcc-mirror/gcc/blob/master/libstdc%2B%2B-v3/include/bits/stl_list.h
 * https://github.com/llvm/llvm-project/blob/main/libcxx/include/list
 * https://devblogs.microsoft.com/oldnewthing/20230804-00/?p=108547
 */

#include <cstddef>
#include <initializer_list>
#include <iterator>
#include <type_traits>
#include <utility>

template <typename T> class List {
	struct NodeBase {
		NodeBase *prev = this;
		NodeBase *next = this;
	};

	struct Node : NodeBase {
		template <typename... Args>
		explicit Node(Args &&...args) : value(std::forward<Args>(args)...) {}

		T value;
	};

	template <bool IsConst> class BasicIterator {
	  public:
		using iterator_category = std::bidirectional_iterator_tag;
		using value_type = T;
		using difference_type = std::ptrdiff_t;
		using pointer = std::conditional_t<IsConst, const T *, T *>;
		using reference = std::conditional_t<IsConst, const T &, T &>;

		BasicIterator() = default;
		template <bool OtherConst>
			requires(IsConst && !OtherConst)
		BasicIterator(const BasicIterator<OtherConst> &other)
			: node_(other.node_) {}

		// *it
		reference operator*() const {
			return static_cast<Node *>(node_)->value;
		}

		// it->smth
		pointer operator->() const {
			return &static_cast<Node *>(node_)->value;
		}

		// ++it prefix
		BasicIterator &operator++() {
			node_ = node_->next;
			return *this;
		};
		// it++ postfix
		// return copy of the old state
		BasicIterator operator++(int) {
			BasicIterator old = *this;
			++*this;
			return old;
		};
		BasicIterator &operator--() {
			node_ = node_->prev;
			return *this;
		};
		BasicIterator operator--(int) {
			BasicIterator old = *this;
			--*this;
			return old;
		}

		bool operator==(const BasicIterator &other) const = default;

	  private:
		friend class List;
		template <bool> friend class BasicIterator;

		explicit BasicIterator(NodeBase *node) : node_(node) {}

		NodeBase *node_ = nullptr;
	};

  public:
	using iterator = BasicIterator<false>;
	using const_iterator = BasicIterator<true>;

	List() = default;
	List(std::initializer_list<T> values) {
		for (const T &value : values) {
			push_back(value);
		}
	}
	~List() {
		clear();
	}

	// copy constructor
	// default copy constructor will copy addresses of sentinel_ and size_ instead of nodes
	List(const List &other) {
		for (const T &value : other) {
			push_back(value);
		}
	}
	List(List &&other) noexcept {
		swap(other);
	}
	List &operator=(List other) noexcept {
		swap(other);
		return *this;
	}
	void swap(List &other) noexcept {
		std::swap(sentinel_.prev, other.sentinel_.prev);
		std::swap(sentinel_.next, other.sentinel_.next);
		std::swap(size_, other.size_);
		reattach_sentinel();
		other.reattach_sentinel();
	}

	template <typename... Args> T &emplace_back(Args &&...args) {
		return *emplace(end(), std::forward<Args>(args)...);
	}
	void push_back(const T &value) {
		emplace_back(value);
	}
	void push_back(T &&value) {
		emplace_back(std::move(value));
	}
	template <typename... Args> T &emplace_front(Args &&...args) {
		return *emplace(begin(), std::forward<Args>(args)...);
	}
	void push_front(const T &value) {
		emplace_front(value);
	}
	void push_front(T &&value) {
		emplace_front(std::move(value));
	}
	void pop_back() {
		erase(--end());
	}
	void pop_front() {
		erase(begin());
	}

	template <typename... Args>
	iterator emplace(const_iterator position, Args &&...args) {
		Node *node = new Node(std::forward<Args>(args)...);
		link_before(position.node_, node);
		++size_;
		return iterator(node);
	}

	iterator insert(const_iterator position, const T &value) {
		return emplace(position, value);
	}
	iterator insert(const_iterator position, T &&value) {
		return emplace(position, std::move(value));
	}
	iterator erase(const_iterator position) {
		NodeBase *node = position.node_;
		NodeBase *next = node->next;
		unlink(node);

		// otherwise without static_cast `delete node` wouldn't call `~T value`
		delete static_cast<Node *>(node);
		--size_;
		return iterator(next);
	}

	void splice(const_iterator position, List &other) {
		if (other.empty()) {
			return;
		}
		NodeBase *first = other.sentinel_.next;
		NodeBase *last = other.sentinel_.prev;
		other.sentinel_.next = &other.sentinel_;
		other.sentinel_.prev = &other.sentinel_;

		NodeBase *before = position.node_->prev;
		before->next = first;
		first->prev = before;
		last->next = position.node_;
		position.node_->prev = last;

		size_ += other.size_;
		other.size_ = 0;
	}
	void splice(const_iterator position, List &other, const_iterator element) {
		NodeBase *node = element.node_;
		if (position.node_ == node || position.node_ == node->next) {
			return;
		}
		unlink(node);
		link_before(position.node_, node);
		--other.size_;
		++size_;
	}

	void reverse() noexcept {
		NodeBase *node = &sentinel_;
		do {
			std::swap(node->prev, node->next);
			node = node->prev;
		} while (node != &sentinel_);
	}

	T &front() {
		return *begin();
	}
	const T &front() const {
		return *begin();
	}
	T &back() {
		return *--end();
	}
	const T &back() const {
		return *--end();
	}

	iterator begin() {
		return iterator(sentinel()->next);
	}
	iterator end() {
		return iterator(sentinel());
	}
	const_iterator begin() const {
		return const_iterator(sentinel()->next);
	}
	const_iterator end() const {
		return const_iterator(sentinel());
	}
	const_iterator cbegin() const {
		return begin();
	}
	const_iterator cend() const {
		return end();
	}

	std::size_t size() const {
		return size_;
	}
	bool empty() const {
		return size_ == 0;
	}
	void clear() {
		while (!empty()) {
			pop_back();
		}
	}

  private:
	static void link_before(NodeBase *position, NodeBase *node) {
		NodeBase *prev = position->prev;
		node->prev = prev;
		node->next = position;
		prev->next = node;
		position->prev = node;
	};
	static void unlink(NodeBase *node) {
		NodeBase *prev = node->prev;
		NodeBase *next = node->next;
		prev->next = next;
		next->prev = prev;
	};

	void reattach_sentinel() {
		if (size_ == 0) {
			sentinel_.prev = &sentinel_;
			sentinel_.next = &sentinel_;
		} else {
			sentinel_.prev->next = &sentinel_;
			sentinel_.next->prev = &sentinel_;
		}
	}

	NodeBase *sentinel() const {
		return const_cast<NodeBase *>(&sentinel_);
	}

	NodeBase sentinel_;
	std::size_t size_ = 0;
};
