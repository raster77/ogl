#include "gl2d/ResourceManager.hpp"
#include <cstdio>
#include <string>

static int fails = 0;
static void check(const char* what, bool ok) {
	std::printf("  %-52s %s\n", what, ok ? "OK" : "FAIL");
	if (!ok) ++fails;
}

/* Stands in for a real resource: ResourceManager only needs a path constructor and isValid(), so
 * the cache can be exercised with no GL context. A path starting with "missing" fails to load. */
struct FakeResource {
	explicit FakeResource(const std::string& path) : valid(path.rfind("missing", 0) != 0) {}
	bool isValid() const { return valid; }
	bool valid;
};

int main() {
	gl2d::ResourceManager<FakeResource> manager;
	check("empty cache reports size 0", manager.size() == 0);
	check("empty cache doesn't contain an unloaded path", !manager.contains("a"));

	auto first = manager.load("a");
	check("a valid path loads successfully", first != nullptr);
	check("the loaded resource is valid", first && first->isValid());
	check("the cache now contains the path", manager.contains("a"));
	check("the cache now reports size 1", manager.size() == 1);

	auto second = manager.load("a");
	check("a second load of the same path returns the same instance",
			first.get() == second.get());
	check("no new entry was cached for the repeated load", manager.size() == 1);

	auto other = manager.load("b");
	check("a different path loads a different instance", other != nullptr && other.get() != first.get());
	check("the cache now reports size 2", manager.size() == 2);

	auto missing = manager.load("missing");
	check("a failed load returns nullptr", missing == nullptr);
	check("a failed load isn't cached", !manager.contains("missing"));
	check("cache size is unaffected by a failed load", manager.size() == 2);

	std::shared_ptr<FakeResource> keepAlive = first;
	check("release removes the path from the cache", manager.release("a"));
	check("the path is no longer reported as cached", !manager.contains("a"));
	check("releasing an already-removed path returns false", !manager.release("a"));
	check("a shared_ptr held elsewhere keeps the resource alive past release",
			keepAlive->isValid());
	check("a fresh load after release is a new instance, not the released one",
			manager.load("a").get() != keepAlive.get());

	manager.clear();
	check("clear empties the cache", manager.size() == 0);
	check("clear removes every path, not just the last one loaded", !manager.contains("b"));

	std::printf(fails == 0 ? "PASS\n" : "FAIL\n");
	return fails == 0 ? 0 : 1;
}
