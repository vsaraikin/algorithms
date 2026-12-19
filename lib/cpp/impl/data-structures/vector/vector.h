#pragma once

/*
 * Vector — growable contiguous array.
 *
 * Layout: raw storage of capacity_ slots, live elements are exactly
 * [0, size_), slots [size_, capacity_) are raw memory without objects.
 *
 * push_back / emplace_back / pop_back: O(1) amortized
 * operator[] / at / front / back: O(1)
 * insert / erase: O(n), the tail is shifted
 * reserve: O(n), allocates exactly the requested capacity
 * growth: capacity doubles, 0 -> 1
 *
 * Reallocation invalidates all iterators, pointers and references.
 *
 * References:
 * https://en.cppreference.com/w/cpp/container/vector
 * https://github.com/llvm/llvm-project/blob/main/libcxx/include/__vector/vector.h
 * https://github.com/gcc-mirror/gcc/blob/master/libstdc%2B%2B-v3/include/bits/stl_vector.h
 * https://accu.org/journals/overload/34/191/chunawala/
 */

#include <cstddef>
#include <initializer_list>
#include <stdexcept>
#include <memory>
#include <new>
#include <utility>

template <typename T> class Vector {
  public:
	using iterator = T *;
	using const_iterator = const T *;

	Vector() = default;
	explicit Vector(std::size_t count) { resize(count); };
	Vector(std::initializer_list<T> values) {
		reserve(values.size());
		for (const auto &v : values) {
			push_back(v);
		}
	};

	~Vector() {
		clear();
		deallocate(data_);
	}

	Vector(const Vector &other) {
		reserve(other.size());
		for (std::size_t i = 0; i < other.size(); ++i) {
			push_back(other[i]);
		}
	};

	Vector(Vector &&other) noexcept { swap(other); }

	Vector &operator=(Vector other) noexcept {
		swap(other);
		return *this;
	}

	void swap(Vector &other) noexcept {
		std::swap(data_, other.data_);
		std::swap(capacity_, other.capacity_);
		std::swap(size_, other.size_);
	}

	void reserve(std::size_t new_capacity) {
		if (new_capacity <= capacity_) {
			return;
		}
		T *new_data = allocate(new_capacity);
		for (std::size_t i = 0; i < size_; ++i) {
			std::construct_at(new_data + i, std::move_if_noexcept(data_[i]));
			std::destroy_at(data_ + i);
		}
		deallocate(data_);
		data_ = new_data;
		capacity_ = new_capacity;
	};

	void resize(std::size_t new_size) { resize_with(new_size); }

	void resize(std::size_t new_size, const T &value) {
		resize_with(new_size, value);
	}

	template <typename... Args> T &emplace_back(Args &&...args) {
		if (size_ == capacity_) {
			std::size_t new_capacity =
				capacity_ == 0 ? 1 : grow_factor * capacity_;
			reserve(new_capacity);
		}
		std::construct_at(data_ + size_, std::forward<Args>(args)...);
		++size_;
		return back();
	};

	void push_back(const T &value) { emplace_back(value); }

	void push_back(T &&value) { emplace_back(std::move(value)); }

	void pop_back() {
		std::destroy_at(data_ + size_ - 1);
		--size_;
	};

	// or just use here std::rotate(data_ + index, data + size_ - 1, data + size_);
	// it will be still O(N) but more actions
	iterator insert(const_iterator position, const T &value) {
		std::size_t index = position - data_;
		if (index == size_) {
			emplace_back(value);
			return data_ + index;
		}

		T copy(value);
		if (size_ == capacity_) {
			reserve(capacity_ == 0 ? 1 : capacity_ * grow_factor);
		}

		std::construct_at(data_ + size_, std::move(data_[size_ - 1]));
		++size_;
		for (std::size_t i = size_ - 2; i > index; --i) {
			data_[i] = std::move(data_[i-1]);
		}

		data_[index] = std::move(copy);
		return data_ + index;

	};
	iterator erase(const_iterator position) {
		std::size_t index = position - data_;
		for (std::size_t i = index; i + 1 < size_; ++i) {
			data_[i] = std::move(data_[i+1]);
		}
		pop_back();
		return data_ + index;
	};

	T &operator[](std::size_t index) { return data_[index]; };
	const T &operator[](std::size_t index) const { return data_[index]; };

	T &at(std::size_t index) {
		if (index >= size_) {
			throw std::out_of_range("index out of range");
		}
		return data_[index];
	};
	const T &at(std::size_t index) const {
		if (index >= size_) {
			throw std::out_of_range("index out of range");
		}
		return data_[index];
	};

	T &front() { return data_[0]; }
	const T &front() const { return data_[0]; }
	T &back() { return data_[size_ - 1]; }
	const T &back() const { return data_[size_ - 1]; };

	iterator begin() { return data_; };
	iterator end() { return data_ + size_; };
	const_iterator begin() const { return data_; };
	const_iterator end() const { return data_ + size_; };

	std::size_t size() const { return size_; }
	std::size_t capacity() const { return capacity_; }
	bool empty() const { return size_ == 0; }

	void clear() {
		while (size_ > 0) {
			pop_back();
		}
	}

  private:
	template <typename... Args>
	void resize_with(std::size_t new_size, const Args &...args) {
		while (size_ > new_size) {
			pop_back();
		}
		reserve(new_size);
		while (size_ < new_size) {
			emplace_back(args...);
		}
	}

	static T *allocate(std::size_t count) {
		return static_cast<T *>(
			::operator new(count * sizeof(T), std::align_val_t{alignof(T)}));
	}

	static void deallocate(T *memory) {
		::operator delete(memory, std::align_val_t{alignof(T)});
	}

	T *data_ = nullptr;
	std::size_t capacity_ = 0;
	std::size_t size_ = 0;
	static constexpr std::size_t grow_factor = 2;
};
