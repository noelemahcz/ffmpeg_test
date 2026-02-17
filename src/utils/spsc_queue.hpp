#pragma once


#include "config.h"

#include <atomic>
#include <bit>
#include <concepts>
#include <exception>
#include <expected>
#include <memory>
#include <stdexcept>
#include <type_traits>
#include <utility>


/**
 * Implementation of a single-producer & single-consumer (SPSC) lock-free queue
 * based on a ring buffer with an element reuse mechanism.
 *
 * Features:
 * 1. Element Reuse: Elements are constructed once at startup and reused,
 *    avoiding repeated allocation/deallocation overhead.
 * 2. Blocking Wait: Uses `std::atomic::wait` to support efficient blocking
 *    when the queue is empty or full, avoiding busy-spinning CPU usage.
 * 3. Zero Copy: Provides direct access to internal slots via acquire/publish semantics.
 * 4. Power-of-2 Capacity: Optimized modulo operations.
 *
 * Note: `T` must be default constructible as all elements are pre-allocated.
 */
template <typename T>
  requires std::default_initializable<T> && (!std::is_array_v<T>)
class spsc_queue final {
public:
  enum class slot_type : uint8_t {
    read,
    write,
  };

  template <slot_type SlotType>
  class [[nodiscard]] slot final {
  public:
    ~slot() {
      if (queue_ != nullptr) {
        // FIXME: Do not repeat yourself.
        if constexpr (SlotType == slot_type::read) {
          queue_->release_read();
        } else {
          queue_->publish_write();
        }
      }
    }

    slot(slot&& other) noexcept : queue_(std::exchange(other.queue_, nullptr)), slot_(other.slot_) {}

    slot& operator=(slot&& other) noexcept {
      if (this != &other) {
        if (queue_ != nullptr) {
          // FIXME: Do not repeat yourself.
          if constexpr (SlotType == slot_type::read) {
            queue_->release_read();
          } else {
            queue_->publish_write();
          }
        }
        queue_ = std::exchange(other.queue_, nullptr);
        slot_ = other.slot_;
      }
      return *this;
    }

  public:
    slot(slot const&) = delete;
    slot& operator=(slot const&) = delete;

  public:
    void commit() noexcept {
      // FIXME: Do not repeat yourself.
      if constexpr (SlotType == slot_type::read) {
        queue_->release_read();
      } else {
        queue_->publish_write();
      }
      queue_ = nullptr;
    }

    [[nodiscard]] auto operator->() const noexcept -> T* { return slot_; }
    [[nodiscard]] auto operator*() const noexcept -> T& { return *slot_; }

  private:
    friend spsc_queue;
    slot(spsc_queue* queue, T* slot) noexcept : queue_(queue), slot_(slot) {}

  private:
    spsc_queue* queue_;
    T* slot_;
  };

private:
  template <typename... Args>
  void make_slots(Args const&... args) {
    if (capacity_ == 0 || !std::has_single_bit(capacity_)) {
      throw std::invalid_argument{"Capacity must be a power of 2 and > 0."};
    }

    buffer_ = allocator_.allocate(capacity_);

    size_t i = 0;
    try {
      for (; i < capacity_; ++i) {
        std::construct_at(buffer_ + i, args...);
      }
    } catch (std::exception const&) {
      std::destroy_n(buffer_, i);
      throw;
    }
  }

public:
  explicit spsc_queue(size_t capacity) : capacity_(capacity), mask_(capacity - 1) { make_slots(); }

  template <typename... Args>
  explicit spsc_queue(size_t capacity, std::in_place_t, Args const&... args)
      : capacity_(capacity), mask_(capacity - 1) {
    make_slots(args...);
  }

  ~spsc_queue() {
    std::destroy_n(buffer_, capacity_);
    allocator_.deallocate(buffer_, capacity_);
  }

public:
  spsc_queue(spsc_queue const&) = delete;
  spsc_queue& operator=(spsc_queue const&) = delete;
  spsc_queue(spsc_queue&&) = delete;
  spsc_queue& operator=(spsc_queue&&) = delete;

public:
  enum class error : uint8_t {
    unavailable,
    interrupted,
  };

  [[nodiscard]] auto peek() noexcept -> std::expected<T*, error> {
    return acquire_read_slot<block_strategy::blocking>();
  }

  [[nodiscard]] auto try_peek() noexcept -> std::expected<T*, error> {
    return acquire_read_slot<block_strategy::non_blocking>();
  }

  [[nodiscard]] auto cpeek() noexcept -> std::expected<T const*, error> { return peek(); }

  [[nodiscard]] auto try_cpeek() noexcept -> std::expected<T const*, error> { return try_peek(); }

  // FIXME: Precondition: The queue must not empty! (ie. `peek` succeed before `next`)
  void next() noexcept { release_read(); }

  [[nodiscard]] auto consume() noexcept -> std::expected<slot<slot_type::read>, error> {
    return acquire_read_slot<block_strategy::blocking>().transform(
        [this](T* ptr) -> slot<slot_type::read> { return {this, ptr}; });
  }

  [[nodiscard]] auto try_consume() noexcept -> std::expected<slot<slot_type::read>, error> {
    return acquire_read_slot<block_strategy::non_blocking>().transform(
        [this](T* ptr) -> slot<slot_type::read> { return {this, ptr}; });
  }

  [[nodiscard]] auto acquire_produce_slot() noexcept -> std::expected<slot<slot_type::write>, error> {
    return acquire_write_slot<block_strategy::blocking>().transform(
        [this](T* ptr) -> slot<slot_type::write> { return {this, ptr}; });
  }

  [[nodiscard]] auto try_acquire_produce_slot() noexcept -> std::expected<slot<slot_type::write>, error> {
    return acquire_write_slot<block_strategy::non_blocking>().transform(
        [this](T* ptr) -> slot<slot_type::write> { return {this, ptr}; });
  }

  // clang-format off
  // 在**仅限生产者和消费者两个线程**的前提下，虽然 `interrupt()` 中的非原子 RMW（`load` + `store`）操作确实存在竞态条件（Race Condition），通过以下架构约束可确保其不破坏程序的正确性。
  //
  // ### 1. 角色自洽性 (Role Self-Consistency)
  //
  // * **原则**：确保修改“脏变量”的副作用（Side Effect）只能作用于**发起者自身**。
  // * **分析**：
  //     * **生产者 (P)** 发起中断时，可能会脏写 `read_index`。只有 P 自己依赖 `read_index` 来阻塞（Wait）。
  //     * **消费者 (C)** 发起中断时，可能会脏写 `write_index`。只有 C 自己依赖 `write_index` 来阻塞（Wait）。
  // * **防御效果**：由于发起者正在执行 `interrupt()` 代码，说明它**必然处于运行态（Running）**，绝对不可能处于**阻塞态（Waiting）**。因此，那个可能导致“永久阻塞”的脏值（回退值），永远不会被一个正在睡觉的线程看到。
  //
  // ### 2. 状态不可逆性 (State Irreversibility)
  //
  // * **原则**：一旦进入中断流程，必须通过原子标志位（如 `cancelled_`）永久封锁后续操作，防止“脏索引”被二次利用。
  // * **分析**：
  //     * `cancelled_.store(true)` 必须发生在修改索引之前（或配合内存序保证可见性）。
  //     * 所有数据访问接口 (`acquire`, `peek`) 在慢速路径唤醒后，以及快速路径的最后，都必须**再次检查** `cancelled_`。
  // * **防御效果**：即使 `interrupt()` 制造了一个错误的、回退的、甚至越界的索引值，导致 `wait` 被意外唤醒（或者快速路径误判为有数据），**`cancelled_` 的二次检查** 会充当最后的防火墙，拦截所有试图基于脏索引访问 `buffer` 的操作。
  //
  // ### 3. 数据生命周期的解耦 (Lifetime Decoupling)
  //
  // * **原则**：物理内存的管理不应强依赖于逻辑索引的数值正确性。
  // * **分析**：
  //     * 队列的资源释放（`delete[] buffer_` 或 RAII `slot` 的析构）必须是确定的，不依赖 `read_index` 遍历。
  // * **防御效果**：即使索引因为 Race Condition 发生了回退（例如从 100 回退到 99），导致逻辑上“丢了”一个数据，或者“多出”一个数据，也不会导致物理内存泄漏或 Double Free。RAII 保证了资源管理的健壮性。
  //
  // ### 4. 唤醒条件的宽容性 (Wake-up Permissiveness)
  //
  // * **原则**：等待机制（Wait）必须只依赖“变化”，而不依赖“增量”。
  // * **分析**：
  //     * `std::atomic::wait` 只要监测到值与预期不同（`old != current`）就会返回。
  // * **防御效果**：
  //     * 对于**非所有者**变量（如 P 改 `write_index`，C 改 `read_index`）：这是无竞争的，必然导致值增加，必唤醒对方。
  //     * 对于**所有者**变量（发生脏读竞争）：即使值回退了（变小了），只要它不等于 `old_val`，依然能打破 `wait`。虽然我们证明了“所有者”此时一定没在睡，但这种宽容性进一步保证了系统的鲁棒性。
  // clang-format on

  // !!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!
  // WARNING: This function MUST be called by either the Producer or Consumer thread.
  // Calling from a third thread will cause a data race (dirty read on indices) and may fail to wake waiters.
  // !!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!
  void interrupt() noexcept {
    // Synchronization is handled via the index stores below, `mo_relaxed` is sufficient here.
    cancelled_.store(true, std::memory_order_relaxed);

    // If concurrent access from a third thread is required, change these `store`s to `fetch_add`.
    read_index_.store(read_index_.load(std::memory_order_relaxed) + 1, std::memory_order_release);
    write_index_.store(write_index_.load(std::memory_order_relaxed) + 1, std::memory_order_release);

    read_index_.notify_one();
    write_index_.notify_one();
  }

private:
  enum class block_strategy : uint8_t {
    blocking,
    non_blocking,
  };

  template <block_strategy BlockStrategy>
  [[nodiscard]] auto acquire_read_slot() noexcept -> std::expected<T*, error> {
    // Fast check for cancellation to prevent unnecessary blocking on the slow path.
    // Using `mo_relaxed` is safe here because no data synchronization is required on the cancellation path.
    if (cancelled_.load(std::memory_order_relaxed)) {
      return std::unexpected{error::interrupted};
    }

    // `read_index_` is only modified by the consumer thread (current thread), `mo_relaxed` is sufficient.
    size_t const local_read = read_index_.load(std::memory_order_relaxed);

    // `write_index_` is modified by the producer thread (other thread),
    // `mo_acquire` is required to synchronize slot data.
    size_t const local_write = write_index_.load(std::memory_order_acquire);

    // Enter slow path if the queue is empty.
    // `std::atomic<T>::wait()` handles "spurious wakeup" internally, so an explicit while loop is not required.
    if (local_read == local_write) {
      if constexpr (BlockStrategy == block_strategy::non_blocking) {
        return std::unexpected{error::unavailable};
      } else {
        write_index_.wait(local_write, std::memory_order_relaxed);
        // Establish synchronization only once after the wait succeeds,
        // avoiding redundant acquire barriers inside the wait loop.
        std::atomic_thread_fence(std::memory_order_acquire);
      }
    }

    // Re-check `cancelled_` state because `interrupt()` wakes up waiters by modifying indices.
    // If the index change was due to `interrupt()`, accessing the buffer would be unsafe (dirty/empty slot).
    // `mo_relaxed` is sufficient here since synchronization was established by the previous `mo_acquire` load/fence.
    if (cancelled_.load(std::memory_order_relaxed)) {
      return std::unexpected{error::interrupted};
    }

    return &buffer_[local_read & mask_];
  }

  template <block_strategy BlockStrategy>
  [[nodiscard]] auto acquire_write_slot() noexcept -> std::expected<T*, error> {
    // Check cancellation early, `mo_relaxed` is safe here.
    if (cancelled_.load(std::memory_order_relaxed)) {
      return std::unexpected{error::interrupted};
    }

    // `write_index_` is only modified by the producer thread (current thread), `mo_relaxed` is sufficient.
    size_t const local_write = write_index_.load(std::memory_order_relaxed);

    // `read_index_` is modified by the consumer thread (other thread),
    // `mo_acquire` is required to synchronize slot data.
    size_t const local_read = read_index_.load(std::memory_order_acquire);

    // Enter slow path if the queue is empty.
    if (local_write - local_read >= capacity_) {
      if constexpr (BlockStrategy == block_strategy::non_blocking) {
        return std::unexpected{error::unavailable};
      } else {
        read_index_.wait(local_read, std::memory_order_relaxed);
        // Establish synchronization only once after the wait succeeds.
        std::atomic_thread_fence(std::memory_order_acquire);
      }
    }

    // Re-check `cancelled_` state because `interrupt()` wakes up waiters by modifying indices.
    if (cancelled_.load(std::memory_order_relaxed)) {
      return std::unexpected{error::interrupted};
    }

    return &buffer_[local_write & mask_];
  }

  void release_read() noexcept {
    // FIXME: Check `cancelled` here?

    // `read_index_` is owned by the consumer. `load(mo_relaxed)` is fine.
    // `store(mo_release)` publishes the slot availability to the producer.
    read_index_.store(read_index_.load(std::memory_order_relaxed) + 1, std::memory_order_release);
    read_index_.notify_one();
  }

  void publish_write() noexcept {
    // FIXME: Check `cancelled` here?

    // `write_index_` is owned by the producer. `load(mo_relaxed)` is fine.
    // `store(mo_release)` publishes the slot data to the consumer.
    write_index_.store(write_index_.load(std::memory_order_relaxed) + 1, std::memory_order_release);
    write_index_.notify_one();
  }

private:
  NO_UNIQUE_ADDRESS std::allocator<T> allocator_;

  size_t const capacity_;
  size_t const mask_;
  T* buffer_;

  std::atomic<bool> cancelled_{false};

  // Prevent false sharing.
  static constexpr size_t kCacheLineSize = std::hardware_destructive_interference_size;
  alignas(kCacheLineSize) std::atomic<size_t> read_index_{0};
  alignas(kCacheLineSize) std::atomic<size_t> write_index_{0};
};
