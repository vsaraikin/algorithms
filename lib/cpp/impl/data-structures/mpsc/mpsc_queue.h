#pragma once

/*
 * MpscQueue — bounded queue, many producer threads, one consumer thread.
 *
 * References:
 * https://github.com/rigtorp/MPMCQueue
 * https://github.com/rigtorp/SPSCQueue
 * https://www.1024cores.net/home/lock-free-algorithms/queues/bounded-mpmc-queue
 */

#include <atomic>
#include <cstddef>
#include <memory>
#include <new>
#include <stdexcept>
#include <utility>

template <typename T> class MpscQueue {
  public:
	explicit MpscQueue(std::size_t capacity): capacity_(capacity) {
		if (capacity == 0) {
			throw std::invalid_argument("capacity cannot be zero");
		}
		slots_ = static_cast<Slot*>(::operator new((capacity) * sizeof(Slot), std::align_val_t{alignof(Slot)}));
		for (std::size_t i = 0; i < capacity_; ++i) {
			std::construct_at(slots_ + i);
		}
		
	};
	~MpscQueue() {
		for (std::size_t i = 0; i < capacity_; ++i) {
			std::destroy_at(slots_ + i);
		}
		::operator delete(slots_, std::align_val_t{alignof(Slot)});
	};

	MpscQueue(const MpscQueue &) = delete;
	MpscQueue &operator=(const MpscQueue &) = delete;

	template <typename... Args> bool try_emplace(Args &&...args) {
		std::size_t ticket = tail_.load(std::memory_order_acquire);
		
		while (true) {
			Slot &slot = slots_[index(ticket)];
			const std::size_t free_turn = lap(ticket) * 2;
			if (slot.turn.load(std::memory_order::acquire) == free_turn) {
				if (tail_.compare_exchange_strong(ticket, ticket + 1)) {
					slot.construct(std::forward<Args>(args)...);
					slot.turn.store(free_turn + 1, std::memory_order_release);
					return true;
				}
			} else {
				// hadles cases when somebody enqueue faster
				const std::size_t prev = ticket;
				ticket = tail_.load(std::memory_order_acquire);
				
				// OR queue is full
				if (ticket == prev) {
					return false;
				}
			}
		}
	};
	bool try_push(const T &value) {
		return try_emplace(value);
	};
	bool try_push(T &&value) {
		return try_emplace(std::move(value));
	};

	T *front() {
		const std::size_t ticket = head_.load(std::memory_order_relaxed);
		Slot& slot = slots_[index(ticket)];
		const std::size_t full_turn = lap(ticket) * 2 + 1;
		if (slot.turn.load(std::memory_order_acquire) != full_turn) {
			return nullptr;
		}

		return slot.item();
	}

	void pop() {
		const std::size_t ticket = head_.load(std::memory_order_relaxed);
		Slot& slot = slots_[index(ticket)];
		slot.destroy();
		slot.turn.store(lap(ticket) * 2 + 2, std::memory_order_release);
		head_.store(ticket + 1, std::memory_order_relaxed);
	}

	bool try_pop(T &value) {
		T* item = front();
		if (item == nullptr) {
			return false;
		}

		value = std::move(*item);
		pop();
		return true;
	}

	std::size_t size() const {
		const std::size_t head = head_.load(std::memory_order_relaxed);
		const std::size_t tail = tail_.load(std::memory_order_relaxed);
		return tail > head ? tail - head : 0;
	};
	bool empty() const {
		return size() == 0;
	};
	std::size_t capacity() const {
		return capacity_;
	}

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

		alignas(cache_line) std::atomic<std::size_t> turn{0}; // when %2 == 0 => free slot
		alignas(T) std::byte storage[sizeof(T)];
	};

	std::size_t index(std::size_t ticket) const {
		return ticket % capacity_;
	};
	std::size_t lap(std::size_t ticket) const {
		return ticket / capacity_;
	};

	const std::size_t capacity_;
	Slot *slots_ = nullptr;

	alignas(cache_line) std::atomic<std::size_t> tail_{0};
	alignas(cache_line) std::atomic<std::size_t> head_{0};
};
