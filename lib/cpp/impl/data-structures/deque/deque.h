#pragma once

/*
 * Deque — growable ring buffer.
 *
 * Layout: raw storage of capacity_ slots, live elements are the logical
 * range [0, size_) mapped to physical slot (front_ + i) % capacity_.
 * The back is derived, never stored.
 *
 * push_front / push_back / pop_front / pop_back: O(1) amortized
 * operator[]: O(1)
 * grow: O(n), capacity doubles, elements are moved in logical order to [0,
 * size_)
 */

#include <cstddef>
#include <memory>
#include <utility>

template <typename T> class Deque {
  public:
	Deque() = default;
	explicit Deque(std::size_t capacity) : capacity_(capacity) {
		void *m = ::operator new(sizeof(T) * capacity_);
		slots_ = static_cast<T *>(m);
	};
	~Deque() {
		clear();
		::operator delete(slots_);
	};

	Deque(const Deque &other) : Deque(other.size_) {
		for (std::size_t i = 0; i < other.size_; ++i) {
			push_back(other[i]);
		}
	}

	Deque(Deque &&other) noexcept { swap(other); }

	Deque &operator=(Deque other) noexcept {
		swap(other);
		return *this;
	};

	void swap(Deque &other) noexcept {
		std::swap(slots_, other.slots_);
		std::swap(capacity_, other.capacity_);
		std::swap(front_, other.front_);
		std::swap(size_, other.size_);
	}

	void emplace_back(const T &value) {
		if (size_ >= capacity_) {
			grow();
		}
		// ::new (slots_ + physical(size_)) T(std::move(value));
		std::construct_at(slots_ + physical(size_), value);
		++size_;
	}

	void push_back(const T &value) {
		emplace_back(value);
	}

	void push_back(T &&value) {
		emplace_back(std::move(value));
	}

	void push_front(const T &value) {
		if (size_ >= capacity_) {
			grow();
		}
		std::size_t new_front = (front_ + capacity_ - 1) % capacity_;
		std::construct_at(slots_ + new_front, value);
		front_ = new_front;
		++size_;
	}

	void push_front(T &&value) {
		if (size_ >= capacity_) {
			grow();
		}
		std::size_t new_front = (front_ + capacity_ - 1) % capacity_;
		std::construct_at(slots_ + new_front, std::move(value));
		front_ = new_front;
		++size_;
	}

	void pop_back() {
		std::destroy_at(slots_ + physical(size_ - 1));
		--size_;
	}

	void pop_front() {
		std::destroy_at(slots_ + front_);
		front_ = (front_ + 1) % capacity_;
		--size_;
	}

	T &front() { return slots_[front_]; };
	const T &front() const { return slots_[front_]; };
	T &back() { return slots_[physical(size_ - 1)]; };
	const T &back() const { return slots_[physical(size_ - 1)]; };

	T &operator[](std::size_t index) { return slots_[physical(index)]; };
	const T &operator[](std::size_t index) const {
		return slots_[physical(index)];
	};

	std::size_t size() const { return size_; };
	std::size_t capacity() const { return capacity_; };
	bool empty() const { return size_ == 0; };

	void clear() {
		while (size_ > 0) {
			this->pop_back();
		}
	};

  private:
	std::size_t physical(std::size_t index) const {
		return (front_ + index) % capacity_;
	};
	void grow() {
		std::size_t new_capacity = capacity_ == 0 ? 1 : capacity_ * grow_factor;
		T *new_slots =
			static_cast<T *>(::operator new(new_capacity * sizeof(T)));

		for (size_t i = 0; i < size_; ++i) {
			std::construct_at(new_slots + i,
							  std::move_if_noexcept(slots_[physical(i)]));
		}
		for (std::size_t i = 0; i < size_; ++i) {
			std::destroy_at(slots_ + physical(i));
		}
		::operator delete(slots_);
		slots_ = new_slots;
		capacity_ = new_capacity;
		front_ = 0;
	}

	T *slots_ = nullptr;
	std::size_t capacity_ = 0;
	std::size_t front_ = 0;
	std::size_t size_ = 0;
	static constexpr std::size_t grow_factor = 2;
};
