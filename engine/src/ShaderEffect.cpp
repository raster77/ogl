#include "gl2d/ShaderEffect.hpp"

#include "gl2d/BlendMode.hpp"
#include "gl2d/Color.hpp"
#include "gl2d/PostProcessContext.hpp"
#include "gl2d/RenderTexture.hpp"
#include "gl2d/RenderWindow.hpp"
#include "gl2d/Texture.hpp"

#include <algorithm>
#include <iostream>

namespace gl2d {

ShaderEffect::ShaderEffect(const std::string& fragmentSource) :
		shader(std::make_shared<Shader>(RenderWindow::getDefaultVertexSource(), fragmentSource)),
		texelSizeUniformPresent(false) {
	if (shader->isValid()) {
		texelSizeUniformPresent = shader->hasUniform("u_TexelSize");
	}
}

ShaderEffect::ShaderEffect(const std::shared_ptr<Shader>& shader) :
		shader(shader), texelSizeUniformPresent(false) {
	if (this->shader && this->shader->isValid()) {
		texelSizeUniformPresent = this->shader->hasUniform("u_TexelSize");
	}
}

const std::shared_ptr<Shader>& ShaderEffect::getShader() const {
	return shader;
}

void ShaderEffect::setInput(const std::string& uniformName, const std::shared_ptr<Texture2D>& texture) {
	auto existing = std::find_if(extraInputs.begin(), extraInputs.end(),
			[&uniformName](const std::pair<std::string, std::shared_ptr<Texture2D>>& entry) {
				return entry.first == uniformName;
			});

	if (!texture) {
		if (existing != extraInputs.end()) {
			extraInputs.erase(existing);
		}
		return;
	}

	if (existing != extraInputs.end()) {
		existing->second = texture;
		return;
	}

	if (extraInputs.size() >= MAX_EXTRA_INPUTS) {
		std::cerr << "[gl2d] ShaderEffect::setInput: already at the maximum of " << MAX_EXTRA_INPUTS
				<< " extra inputs; \"" << uniformName << "\" is ignored" << std::endl;
		return;
	}

	extraInputs.emplace_back(uniformName, texture);
}

void ShaderEffect::setSceneInput(const std::string& uniformName) {
	sceneUniformName = uniformName;
}

bool ShaderEffect::isValid() const {
	return shader && shader->isValid();
}

void ShaderEffect::apply(const PostProcessContext& context) {
	RenderWindow& window = context.window;

	/* No clear: BlendMode::NONE below overwrites every texel of the destination anyway. Switching
	 * target with an empty batch is also what keeps the extra inputs bound below safe -- a pass
	 * always draws its quad right after this target switch, so no batch flush can run in between and
	 * steal a texture unit back (see ShaderEffect's class documentation and PostProcessChain). */
	window.setRenderTarget(context.destination);

	uint32_t unit = 1;
	for (const std::pair<std::string, std::shared_ptr<Texture2D>>& input : extraInputs) {
		/* setInput never stores a null texture (an empty pointer removes the entry instead), but its
		 * underlying allocation can still have failed -- bind(unit) on that binds id 0, which samples
		 * the GL-default incomplete texture rather than falling back to white like every other draw
		 * path in the engine (resolveTextureSlot, bindCustomShaderForImmediateDraw). */
		if (!input.second->isValid()) {
			std::cerr << "[gl2d] ShaderEffect::apply: input \"" << input.first
					<< "\" is not a valid texture; skipped" << std::endl;
			/* Pointed at unit 0 rather than left untouched: a sampler uniform keeps the unit an
			 * earlier apply gave it, and that unit now holds a different texture, so skipping the
			 * setInt would make the pass silently sample the wrong input instead of nothing at all.
			 * Unit 0 is the one unit whose contents this pass always knows -- the drawQuad below binds
			 * the pass source there (or the 1x1 white texture, if even that is invalid). */
			shader->setInt(input.first, 0);
			continue;
		}

		input.second->bind(unit);
		shader->setInt(input.first, static_cast<int>(unit));
		++unit;
	}

	if (!sceneUniformName.empty() && context.scene) {
		context.scene->bind(unit);
		shader->setInt(sceneUniformName, static_cast<int>(unit));
	}

	if (texelSizeUniformPresent && context.source) {
		shader->setFloat2("u_TexelSize", Vec2(1.0f / static_cast<float>(context.source->getWidth()),
				1.0f / static_cast<float>(context.source->getHeight())));
	}

	Vec2 size(static_cast<float>(context.destination.getWidth()),
			static_cast<float>(context.destination.getHeight()));

	/* Immediate path: drawQuad only batches a custom-shader quad submitted from inside a Drawable's
	 * draw, and this is a direct call, so the draw call is issued before drawQuad returns -- which is
	 * what lets the setInput/setSceneInput textures bound on units 1+ just above survive to it. And
	 * drawQuad applies the pixelsFlipped texCoord swap that keeps a chained image upright (see this
	 * class's docs). */
	window.drawQuad(Mat4::identity(), size, Color::WHITE, context.source, shader, BlendMode::NONE);
}

} /* namespace gl2d */
