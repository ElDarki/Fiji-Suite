#include "text.hpp"

namespace fiji::view {

namespace {
TextSource moduleSource;
TextSource obsSource;
} // namespace

void setTextSources(TextSource module, TextSource obs)
{
	moduleSource = std::move(module);
	obsSource = std::move(obs);
}

QString moduleText(const char *key)
{
	return moduleSource ? moduleSource(key) : QString::fromUtf8(key);
}

QString obsText(const char *key)
{
	return obsSource ? obsSource(key) : QString::fromUtf8(key);
}

} // namespace fiji::view
