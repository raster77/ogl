#include "WorkerPool.hpp"

#include <algorithm>

namespace boids {

WorkerPool::WorkerPool(unsigned threadCount) {
	unsigned resolved = threadCount;
	if (resolved == 0) {
		unsigned hardware = std::thread::hardware_concurrency();
		/* hardware_concurrency is allowed to answer 0 when it cannot tell. One less than the core
		 * count, because dispatch also runs a chunk on the calling thread. */
		resolved = hardware > 1 ? hardware - 1 : 0;
	}

	threads.reserve(resolved);
	for (unsigned i = 0; i < resolved; ++i) {
		/* Chunk 0 is the dispatching thread's, so worker i takes chunk i + 1. */
		threads.emplace_back(&WorkerPool::runWorker, this, i + 1);
	}
}

WorkerPool::~WorkerPool() {
	{
		std::lock_guard<std::mutex> lock(mutex);
		stopping = true;
	}
	wakeWorkers.notify_all();

	for (std::thread& thread : threads) {
		thread.join();
	}
}

unsigned WorkerPool::getThreadCount() const {
	return static_cast<unsigned>(threads.size());
}

unsigned WorkerPool::getRunnerCount() const {
	return static_cast<unsigned>(threads.size()) + 1;
}

void WorkerPool::chunkRange(std::size_t itemCount, unsigned chunkIndex, std::size_t& begin,
		std::size_t& end) const {
	std::size_t runners = getRunnerCount();
	std::size_t base = itemCount / runners;
	std::size_t remainder = itemCount % runners;

	begin = chunkIndex * base + std::min<std::size_t>(chunkIndex, remainder);
	end = begin + base + (chunkIndex < remainder ? 1 : 0);
}

void WorkerPool::dispatch(std::size_t itemCount, std::size_t serialThreshold,
		const std::function<void(std::size_t, std::size_t)>& body) {
	if (itemCount == 0) {
		return;
	}

	if (threads.empty() || itemCount < serialThreshold) {
		body(0, itemCount);
		return;
	}

	{
		std::lock_guard<std::mutex> lock(mutex);
		job = &body;
		jobItemCount = itemCount;
		pendingChunks = static_cast<unsigned>(threads.size());
		++generation;
	}
	wakeWorkers.notify_all();

	/* The dispatching thread is runner 0 rather than a spectator: it runs its own chunk while the
	 * workers run theirs, and only then waits. */
	std::size_t begin = 0;
	std::size_t end = 0;
	chunkRange(itemCount, 0, begin, end);
	if (begin < end) {
		body(begin, end);
	}

	std::unique_lock<std::mutex> lock(mutex);
	chunkFinished.wait(lock, [this] {
		return pendingChunks == 0;
	});
	job = nullptr;
}

void WorkerPool::runWorker(unsigned chunkIndex) {
	unsigned lastGeneration = 0;

	while (true) {
		const std::function<void(std::size_t, std::size_t)>* body = nullptr;
		std::size_t itemCount = 0;

		{
			std::unique_lock<std::mutex> lock(mutex);
			wakeWorkers.wait(lock, [this, lastGeneration] {
				return stopping || generation != lastGeneration;
			});

			if (stopping) {
				return;
			}

			lastGeneration = generation;
			body = job;
			itemCount = jobItemCount;
		}

		/* Run outside the lock -- the whole point is that the chunks proceed in parallel. */
		std::size_t begin = 0;
		std::size_t end = 0;
		chunkRange(itemCount, chunkIndex, begin, end);
		if (begin < end) {
			(*body)(begin, end);
		}

		{
			std::lock_guard<std::mutex> lock(mutex);
			--pendingChunks;
		}
		chunkFinished.notify_one();
	}
}

} /* namespace boids */
