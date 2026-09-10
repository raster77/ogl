#ifndef WORKERPOOL_HPP_
#define WORKERPOOL_HPP_

#include <condition_variable>
#include <cstddef>
#include <functional>
#include <mutex>
#include <thread>
#include <vector>

namespace boids {

/**
 * @brief A fixed set of worker threads that split an indexed range across themselves, for a
 * data-parallel pass whose iterations are independent.
 *
 * The threads are started once and parked on a condition variable between dispatches, never
 * created per frame: spawning a thread costs tens of microseconds, which is more than a frame's
 * worth of the work this pool exists to speed up. `dispatch` splits `[0, itemCount)` into one chunk
 * per thread *plus one for the calling thread*, which runs its own share rather than blocking --
 * so a pool of N workers gives N + 1 runners and one otherwise idle core is not wasted.
 *
 * The contract a caller must honour is the usual one for data parallelism: the body may read
 * anything shared, but every chunk must write only to its own slice of the output, and nothing may
 * be written that another chunk reads. `dispatch` returns only once every chunk has finished, so
 * the pass that follows sees all of the results.
 */
class WorkerPool {
public:
	/**
	 * @brief Starts the worker threads.
	 *
	 * @param threadCount Number of worker threads to start; `0` (the default) derives it from the
	 * hardware, leaving one core's worth for the calling thread, which takes a chunk of its own.
	 */
	explicit WorkerPool(unsigned threadCount = 0);

	/**
	 * @brief Stops and joins every worker thread.
	 */
	~WorkerPool();

	WorkerPool(const WorkerPool&) = delete;
	WorkerPool& operator=(const WorkerPool&) = delete;

	/**
	 * @brief Returns how many worker threads the pool holds, not counting the calling thread that
	 * `dispatch` also puts to work.
	 *
	 * @return The worker thread count.
	 */
	unsigned getThreadCount() const;

	/**
	 * @brief Returns how many chunks `dispatch` splits a range into: the worker count plus the
	 * calling thread.
	 *
	 * @return The runner count.
	 */
	unsigned getRunnerCount() const;

	/**
	 * @brief Runs `body` over `[0, itemCount)`, split into one contiguous chunk per runner, and
	 * returns once every chunk has completed.
	 *
	 * Below `serialThreshold` items the range is run whole on the calling thread instead: waking
	 * the workers and waiting for them back costs a few microseconds of synchronisation, which a
	 * short range would spend more time paying than the split saves.
	 *
	 * @param itemCount Number of items to cover.
	 * @param serialThreshold Item count below which the split is skipped entirely.
	 * @param body Called as `body(begin, end)` with a half-open sub-range; may run concurrently
	 * with itself on other chunks. Taken by reference and never copied, so it stays valid for the
	 * duration of the call.
	 */
	void dispatch(std::size_t itemCount, std::size_t serialThreshold,
			const std::function<void(std::size_t, std::size_t)>& body);

private:
	/**
	 * @brief Body of one worker thread: parks until a dispatch raises the generation counter, runs
	 * its chunk, then reports back.
	 *
	 * @param chunkIndex Which chunk of a dispatch this thread takes; chunk 0 belongs to the calling
	 * thread, so workers start at 1.
	 */
	void runWorker(unsigned chunkIndex);

	/**
	 * @brief Computes one runner's half-open sub-range of `[0, itemCount)`.
	 *
	 * The remainder is spread one item per chunk over the first `itemCount % runners` chunks rather
	 * than dumped on the last one, so no runner is ever more than one item behind the others.
	 *
	 * @param itemCount Total item count.
	 * @param chunkIndex Chunk to compute, in `[0, getRunnerCount())`.
	 * @param begin Receives the first index of the chunk.
	 * @param end Receives the index one past the chunk's last.
	 */
	void chunkRange(std::size_t itemCount, unsigned chunkIndex, std::size_t& begin,
			std::size_t& end) const;

	std::vector<std::thread> threads;

	mutable std::mutex mutex;
	std::condition_variable wakeWorkers;
	std::condition_variable chunkFinished;

	/* The job in flight. Pointed at the caller's body for the span of a dispatch, null otherwise. */
	const std::function<void(std::size_t, std::size_t)>* job = nullptr;
	std::size_t jobItemCount = 0;

	/* Bumped once per dispatch. A worker compares it against the last generation it ran, which is
	 * what makes the wake-up immune to both spurious wake-ups and to a dispatch that finishes
	 * before a worker even gets scheduled. */
	unsigned generation = 0;

	/* Chunks still running. The dispatching thread waits for this to reach zero. */
	unsigned pendingChunks = 0;

	bool stopping = false;
};

} /* namespace boids */

#endif /* WORKERPOOL_HPP_ */
