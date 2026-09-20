#pragma once

#include <cstddef>
#include <new>
#include <stdexcept>
#include <utility>

template<typename T>
class CircularBuffer {
public:
	explicit CircularBuffer(std::size_t capacity) : capacity_(capacity) {
		if (capacity_ == 0) {
			throw std::invalid_argument("CircularBuffer: capacity must be > 0");
		}
		void* raw = ::operator new(capacity_ * sizeof(T), std::align_val_t{alignof(T)});
		slots_ = static_cast<T*>(raw);
	}
	~CircularBuffer() {
		clear();
		::operator delete(slots_, std::align_val_t{alignof(T)});
	}

	// copy constructor
	CircularBuffer(const CircularBuffer& other) : CircularBuffer(other.capacity_) {
		for (std::size_t i = 0, index = other.tail_; i < other.size_; ++i, index = other.next(index)) {
			push(other.slots_[index]);
		}
	}

	// move constructor
	CircularBuffer(CircularBuffer&& other) noexcept
		: slots_(other.slots_),
		  capacity_(other.capacity_),
		  head_(other.head_),
		  tail_(other.tail_),
		  size_(other.size_) {
		other.slots_ = nullptr;
		other.capacity_ = 0;
		other.head_ = 0;
		other.tail_ = 0;
		other.size_ = 0;
	}

	// copy and swap
	CircularBuffer& operator=(CircularBuffer other) noexcept {
		swap(other);
		return *this;
	}

	void swap(CircularBuffer& other) noexcept {
		std::swap(slots_, other.slots_);
		std::swap(capacity_, other.capacity_);
		std::swap(head_, other.head_);
		std::swap(tail_, other.tail_);
		std::swap(size_, other.size_);
	}

	// O(1)
	bool push(const T& value) {
		if (size_ == capacity_) {
			return false;
		}

		::new (static_cast<void*>(slots_ + head_)) T(value);
		head_ = next(head_);
		++size_;

		return true;
	}

	// O(1)
	bool  pop(T& value) {
		if (size_ == 0) {
			return false;
		}

		value = std::move(slots_[tail_]);
		slots_[tail_].~T();
		tail_ = next(tail_);
		--size_;

		return true;
	}

	// O(1)
	const T& front() const { return slots_[tail_]; }
	const T& back() const { return slots_[(head_ + capacity_ - 1) % capacity_]; }

	std::size_t size() const { return size_; }
	std::size_t capacity() const { return capacity_; }
	bool empty() const { return size_ == 0; }
	bool full() const { return size_ == capacity_; }

	// O(n)
	void clear() {
		while (size_ > 0) {
			slots_[tail_].~T();
			tail_ = next(tail_);
			--size_;
		}
	}

private:
	std::size_t next(std::size_t index) const { return index + 1 == capacity_ ? 0 : index + 1; }

	T* slots_ = nullptr;
	std::size_t capacity_ = 0;
	std::size_t head_ = 0;
	std::size_t tail_ = 0;
	std::size_t size_ = 0;
};
