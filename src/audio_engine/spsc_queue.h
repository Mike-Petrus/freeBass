#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <type_traits>

namespace audio {

	// Lock-free Single-Producer Single-Consumer ring buffer using acquire/release ordering.
	// Capacity must be a power of two >= 2.
	template <typename T, size_t Capacity>
	class SpscQueue {
	public:
		static_assert(Capacity >= 2 && (Capacity & (Capacity - 1)) == 0,
					  "SpscQueue Capacity must be a power of two >= 2");
		static_assert(std::is_trivially_copyable_v<T>,
					  "SpscQueue element type must be trivially copyable");

		static constexpr size_t kCapacity = Capacity;
		static constexpr size_t kMask = Capacity - 1;

		SpscQueue() noexcept = default;
		SpscQueue(const SpscQueue&) = delete;
		SpscQueue& operator=(const SpscQueue&) = delete;

		// Producer-only: pushes item if space is available; returns false when full.
		bool Push(const T& item) noexcept {
			const size_t head = head_.load(std::memory_order_relaxed);
			const size_t tail = tail_.load(std::memory_order_acquire);
			if ((head - tail) >= Capacity) {
				return false;
			}
			buffer_[head & kMask] = item;
			head_.store(head + 1, std::memory_order_release);
			return true;
		}

		// Consumer-only: pops oldest item if available; returns false when empty.
		bool Pop(T& outItem) noexcept {
			const size_t tail = tail_.load(std::memory_order_relaxed);
			const size_t head = head_.load(std::memory_order_acquire);
			if (head == tail) {
				return false;
			}
			outItem = buffer_[tail & kMask];
			tail_.store(tail + 1, std::memory_order_release);
			return true;
		}

		size_t Size() const noexcept {
			const size_t head = head_.load(std::memory_order_acquire);
			const size_t tail = tail_.load(std::memory_order_acquire);
			return head - tail;
		}

		bool Empty() const noexcept {
			return Size() == 0;
		}

		bool Full() const noexcept {
			return Size() >= Capacity;
		}

		// Resets indices (only safe when neither producer nor consumer is active).
		void Reset() noexcept {
			head_.store(0, std::memory_order_relaxed);
			tail_.store(0, std::memory_order_relaxed);
		}

	private:
		std::array<T, Capacity> buffer_{};
		std::atomic<size_t> head_{ 0 };
		std::atomic<size_t> tail_{ 0 };
	};

} // namespace audio
