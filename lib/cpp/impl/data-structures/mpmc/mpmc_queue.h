#pragma once

/*
 * MpmcQueue — bounded queue, many producer threads, many consumer threads.
 *
 * References:
 * https://github.com/rigtorp/MPMCQueue
 * https://github.com/rigtorp/MPMCQueue/blob/master/include/rigtorp/MPMCQueue.h
 * https://groups.google.com/g/lock-free/c/-bqYlfbQmH0
 */

#include <atomic>
#include <cstddef>
#include <memory>
#include <new>
#include <stdexcept>
#include <utility>

template <typename T> class MpmcQueue {
  public:
	explicit MpmcQueue(std::size_t capacity) : capacity_(capacity) {
		if (capacity_ == 0) {
			throw std::invalid_argument("capacity cannot be zero");
		}
		slots_ = static_cast<Slot *>(::operator new((capacity_ + 1) * sizeof(Slot), std::align_val_t{alignof(Slot)}));
		for (std::size_t i = 0; i < capacity_; ++i) {
			std::construct_at(slots_ + i);
		}
	}
	~MpmcQueue() {
		for (std::size_t i = 0; i < capacity_; ++i) {
			std::destroy_at(slots_ + i);
		}
		::operator delete(slots_, std::align_val_t{alignof(Slot)});
	}

	MpmcQueue(const MpmcQueue &) = delete;
	MpmcQueue &operator=(const MpmcQueue &) = delete;

	template <typename... Args> void emplace(Args &&...args) {
		const std::size_t ticket = tail_.fetch_add(1);
		Slot& slot = slots_[index(ticket)];
		const std::size_t free_turn = lap(ticket) * 2;
		while (slot.turn.load(std::memory_order::acquire) != free_turn) {
		}
		slot.construct(std::forward<Args>(args)...);
		slot.turn.store(free_turn + 1, std::memory_order_release);
	};

	void push(const T &value) {
		emplace(value);
	};
	void push(T &&value) {
		emplace(std::move(value));
	};

	template <typename... Args> bool try_emplace(Args &&...args) {
		std::size_t ticket = tail_.load(std::memory_order_acquire);
		while (true) {
			Slot &slot = slots_[index(ticket)];
			const std::size_t free_turn = lap(ticket) * 2;
			if (slot.turn.load(std::memory_order_acquire) == free_turn) {
				if (tail_.compare_exchange_strong(ticket, ticket + 1)) {
					slot.construct(std::forward<Args>(args)...);
					slot.turn.store(free_turn + 1, std::memory_order_release);
					return true;
				}
			} else {
				const std::size_t previous = ticket;
				ticket = tail_.load(std::memory_order_acquire);
				if (ticket == previous) {
					return false;
				}
			}
		}
	}
	bool try_push(const T &value) { return try_emplace(value); }
	bool try_push(T &&value) { return try_emplace(std::move(value)); }

	void pop(T &value) {
		const std::size_t ticket = head_.fetch_add(1);
		Slot& slot = slots_[index(ticket)];
		const std::size_t full_turn = lap(ticket) * 2 + 1;
		while (slot.turn.load(std::memory_order::acquire) != full_turn) {
		}
		value = std::move(*slot.item());
		slot.destroy();
		slot.turn.store(full_turn + 1, std::memory_order_release);
	};
	bool try_pop(T &value) {
		std::size_t ticket = head_.load(std::memory_order_acquire);
		while (true) {
			Slot &slot = slots_[index(ticket)];
			const std::size_t free_turn = lap(ticket) * 2 + 1;
			if (slot.turn.load(std::memory_order_acquire) == free_turn) {
				if (head_.compare_exchange_strong(ticket, ticket + 1)) {
					value = std::move(*slot.item());
					slot.destroy();
					slot.turn.store(free_turn + 1, std::memory_order_release);
					return true;
				}
			} else {
				const std::size_t previous = ticket;
				ticket = head_.load(std::memory_order_acquire);
				if (ticket == previous) {
					return false;
				}
			}
		}
	};

	std::ptrdiff_t size() const {
		const std::size_t tail = tail_.load(std::memory_order_relaxed);
		const std::size_t head = head_.load(std::memory_order_relaxed);
		return static_cast<std::ptrdiff_t>(tail - head);
	}
	bool empty() const {
		return size() <= 0;
	}
	std::size_t capacity() const { return capacity_; }

  private:
	static constexpr std::size_t cache_line = 64;

	struct Slot {
		~Slot() {
			if (turn.load(std::memory_order_relaxed) % 2 == 1) {
				destroy();
			}
		}

		template <typename... Args> void construct(Args &&...args) { std::construct_at(reinterpret_cast<T *>(storage), std::forward<Args>(args)...); }
		void destroy() { std::destroy_at(item()); }
		T *item() { return std::launder(reinterpret_cast<T *>(storage)); }

		alignas(cache_line) std::atomic<std::size_t> turn{0};
		alignas(T) std::byte storage[sizeof(T)];
	};

	std::size_t index(std::size_t ticket) const { return ticket % capacity_; }
	std::size_t lap(std::size_t ticket) const { return ticket / capacity_; }

	const std::size_t capacity_;
	Slot *slots_ = nullptr;

	alignas(cache_line) std::atomic<std::size_t> tail_{0};
	alignas(cache_line) std::atomic<std::size_t> head_{0};
};
