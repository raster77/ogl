#ifndef RESOURCEMANAGER_HPP_
#define RESOURCEMANAGER_HPP_

#include <cstddef>
#include <memory>
#include <string>
#include <unordered_map>

namespace gl2d {

/**
 * @brief Caches resources of type `T`, keyed by the path they were loaded from, so repeated
 * requests for the same path load it only once.
 *
 * Meant for exactly the constructors this project already builds around a UTF-8 path and an
 * `isValid()` check -- `Texture2D`, `Font`, `SdfFont` here, `SoundBuffer` in `engine-audio` -- and
 * for the `std::shared_ptr<T>` those constructors' consumers already take (`Sprite`, `Text`,
 * `SdfText`, `Sound`, ...): `load` returns exactly that `shared_ptr`, so a call site that already
 * resolves its own resources by hand can start caching by changing one line to go through a
 * `ResourceManager` instead. A failed load (`isValid() == false`) is never cached, so a caller can
 * fix the path and retry without first calling `release`.
 *
 * Header-only, being a template -- like `Math.hpp`'s primitives, but for a different reason: this
 * one has no hot-path cost to worry about, just no single translation unit to instantiate every
 * `T` a consumer might need. `engine` and `engine-audio` each carry their own copy of this class
 * rather than sharing one, the same way `Utf8Path.hpp` isn't shared between them (see `CLAUDE.md`):
 * the two libraries stay independent siblings, and neither links the other. The audio copy is
 * `gl2d::audio::ResourceManager` in `gl2d/audio/ResourceManager.hpp`, so the two never share an
 * include path, a guard or a name (see that file for why it matters).
 *
 * Not thread-safe, matching every other class in this project that isn't explicitly documented
 * otherwise.
 *
 * Two things follow from the cache handing out *shared* instances. First, the state is shared too:
 * every caller of `load("a.png")` holds the same `Texture2D`, so one consumer's `setSmooth`,
 * `setRepeat` or `setMipmapped` changes what all the others see. A consumer needing its own
 * settings loads its own `T` outside the manager. Second, the cache knows nothing of GL contexts:
 * a resource loaded while one `RenderWindow` was current belongs to that window's context and is
 * invalid in another, so use one `ResourceManager` per window when there are several.
 */
template<typename T>
class ResourceManager {
public:
	/**
	 * @brief Returns the resource loaded from `path`, loading and caching it first if it isn't
	 * already.
	 *
	 * The cache key is `path` exactly as given, with no normalization: `"assets/a.png"`,
	 * `"./assets/a.png"` and (on Windows) `"assets\\a.png"` name the same file but are three
	 * separate entries, each loaded and held in memory on its own. Spell a given resource's path the
	 * same way at every call site.
	 *
	 * There is deliberately no way to forward extra constructor arguments: every resource type this
	 * serves loads from a path alone, and an argument the cache doesn't key on would be silently
	 * ignored on a hit -- two calls asking for the same file with different arguments would get the
	 * first one's result.
	 *
	 * @param path Path passed to `T`'s constructor, and the key this resource is cached under.
	 * @return A `shared_ptr` to the cached resource, or `nullptr` if loading `path` failed
	 * (`T::isValid()` returned `false`) -- nothing is cached in that case, so a corrected path can
	 * be retried without a `release` first.
	 */
	std::shared_ptr<T> load(const std::string& path) {
		auto it = resources.find(path);
		if (it != resources.end()) {
			return it->second;
		}

		auto resource = std::make_shared<T>(path);
		if (!resource->isValid()) {
			return nullptr;
		}

		resources.emplace(path, resource);
		return resource;
	}

	/**
	 * @brief Removes `path` from the cache, if present.
	 *
	 * The resource itself is only freed once every `shared_ptr` handed out by a previous `load`
	 * also lets go of it -- a `Sprite` still holding one keeps it alive, exactly as if the cache
	 * had never existed.
	 *
	 * @param path Path to remove.
	 * @return `true` if `path` was cached and has been removed, `false` if it wasn't cached.
	 */
	bool release(const std::string& path) {
		return resources.erase(path) != 0;
	}

	/**
	 * @brief Removes every entry from the cache.
	 *
	 * Same lifetime note as `release`: a resource still held elsewhere via `shared_ptr` survives
	 * this call.
	 */
	void clear() {
		resources.clear();
	}

	/**
	 * @brief Tells whether `path` is currently cached.
	 *
	 * @param path Path to look up.
	 * @return `true` if a successful `load(path, ...)` has been cached and not yet `release`d.
	 */
	bool contains(const std::string& path) const {
		return resources.find(path) != resources.end();
	}

	/**
	 * @brief Gets how many resources are currently cached.
	 *
	 * @return The cache's entry count.
	 */
	std::size_t size() const {
		return resources.size();
	}

private:
	std::unordered_map<std::string, std::shared_ptr<T>> resources;
};

} /* namespace gl2d */

#endif /* RESOURCEMANAGER_HPP_ */
