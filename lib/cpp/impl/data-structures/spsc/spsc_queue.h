#pragma once

#include <atomic>
#include <cstddef>
#include <new>
#include <stdexcept>
#include <utility>
#include <memory>

template <typename T> class SpscQueue {
  public:
	explicit SpscQueue(std::size_t capacity) : capacity_(capacity) {
		if (capacity_ == 0) {
			throw std::invalid_argument("capacity cannot be 0");
		}
		slots_ = static_cast<T*>(::operator new((capacity_ + 1) * sizeof(T), std::align_val_t{alignof(T)}));
	}
	~SpscQueue() {
		std::size_t head = head_.load(std::memory_order_relaxed);
		const std::size_t tail = tail_.load(std::memory_order_relaxed);
		while (head != tail) {
			std::destroy_at(slots_ + head);
			head = next(head);
		}
		::operator delete(slots_, std::align_val_t{alignof(T)});
	};

	// forbid copy, because by default copy constructors will be incorrect
	// and to create a copy when you have head_, tail_ is a struggle
	// and std::atomic is not copyable
	SpscQueue(const SpscQueue &) = delete;
	SpscQueue &operator=(const SpscQueue &) = delete;

	template <typename... Args> bool try_emplace(Args &&...args) {
		const std::size_t tail = tail_.load(std::memory_order_relaxed);
		const std::size_t new_tail = next(tail);
		if (new_tail == cached_head_) {
			cached_head_ = head_.load(std::memory_order_acquire);
			if (new_tail == cached_head_) {
			return false;
		}
		}
		std::construct_at(slots_ + tail, std::forward<Args>(args)...);
		tail_.store(new_tail, std::memory_order_release);
		return true;
	};
	bool try_push(const T &value) {
		return try_emplace(value);
	};
	bool try_push(T &&value) {
		return try_emplace(std::move(value));
	};

	bool try_pop(T &value) {
		T* head = front();
		if (head == nullptr) {
			return false;
		};
		value = std::move(*head);
		pop();
		return true;
	};

	T *front() {
		const std::size_t head = head_.load(std::memory_order_relaxed);
		if (head == cached_tail_) {
			cached_tail_ = tail_.load(std::memory_order_acquire);
			if (head == cached_tail_) {
				return nullptr;
			}
		}
		return slots_ + head;
	};

	void pop() {
		const std::size_t head = head_.load(std::memory_order_relaxed);
		std::destroy_at(slots_ + head);
		head_.store(next(head), std::memory_order_release);
	};

	std::size_t size() const {
		const std::size_t tail = tail_.load(std::memory_order_acquire);
		const std::size_t head = head_.load(std::memory_order_acquire);
		return tail >= head ? tail - head : tail + capacity_ + 1 - head;
	};
	bool empty() const {
		return head_.load(std::memory_order_acquire) == tail_.load(std::memory_order_acquire);
	};
	std::size_t capacity() const {
		return capacity_;
	};

  private:
	static constexpr std::size_t cache_line = 64;

	std::size_t next(std::size_t i) const {
		return i == capacity_ ? 0 : i + 1;
	};

	const std::size_t capacity_;
	T *slots_ = nullptr;

	alignas(cache_line) std::atomic<std::size_t> tail_{0};
	alignas(cache_line) std::atomic<std::size_t> head_{0};
	// prevents cache misses
	alignas(cache_line) std::size_t cached_head_{0};
	alignas(cache_line) std::size_t cached_tail_{0};
};