#include "deck-toggles.hpp"

#include <algorithm>

namespace fiji::state {

DeckToggles::DeckToggles(QObject *parent) : QObject(parent) {}

void DeckToggles::set(const QString &button, bool on)
{
	if (on == isOn(button)) {
		return;
	}
	if (on) {
		on_.insert(button);
	} else {
		on_.remove(button);
	}
	emit toggled(button, on);
}

void DeckToggles::forget(const QString &button)
{
	set(button, false);
}

void DeckToggles::clear()
{
	const auto buttons = on();
	on_.clear();
	for (const auto &button : buttons) {
		emit toggled(button, false);
	}
}

QStringList DeckToggles::on() const
{
	QStringList list(on_.cbegin(), on_.cend());
	std::sort(list.begin(), list.end());
	return list;
}

} // namespace fiji::state
