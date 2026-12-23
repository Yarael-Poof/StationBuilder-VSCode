#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "frameTiming.h"
#include <SFML/OpenGL.hpp>
#include <chrono>

namespace frameTiming
{
	bool on = false;

	namespace
	{
		std::chrono::steady_clock::time_point last;
		std::vector<std::pair<std::string, double>> parts;
	}

	void finish() { glFinish(); }

	std::string card()
	{
		const GLubyte* name = glGetString(GL_RENDERER);
		return name ? reinterpret_cast<const char*>(name) : "unknown";
	}

	void mark(const char* _part)
	{
		if (!on)
			return;
		glFinish();
		const auto now = std::chrono::steady_clock::now();
		if (_part)
		{
			const double ms = std::chrono::duration<double, std::milli>(now - last).count();
			size_t k = 0;
			while (k < parts.size() && parts[k].first != _part)
				k++;
			if (k == parts.size())
				parts.push_back({ _part, 0.0 });
			parts[k].second += ms;
		}
		last = std::chrono::steady_clock::now();
	}

	std::vector<std::pair<std::string, double>> taken()
	{
		std::vector<std::pair<std::string, double>> out;
		out.swap(parts);
		return out;
	}
}
