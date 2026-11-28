#pragma once

// OBS adapter: the hotkey port (model::HotkeyPort) on OBS's hotkey API: OBS's key codes and names, the bindings of
// a hotkey, and OBS's signals when bindings or the keyboard layout change. Free of obs.h.

#include "../model/hotkeys.hpp"

struct calldata;

namespace fiji::obs {

class ObsHotkeys final : public model::HotkeyPort {
	Q_OBJECT

public:
	explicit ObsHotkeys(QObject *parent = nullptr);
	~ObsHotkeys() override;

	model::KeyCombo fromKey(int qtKey, quint32 nativeVirtualKey, Qt::KeyboardModifiers modifiers, bool release) const override;
	model::KeyCombo fromMouse(Qt::MouseButton button, Qt::KeyboardModifiers modifiers) const override;
	QString text(const model::KeyCombo &combo) const override;
	QList<model::KeyCombo> bindings(size_t hotkey) const override;
	void setBindings(size_t hotkey, const QList<model::KeyCombo> &combos) override;
	size_t hotkeyNamed(const QString &name) const override;

private:
	static void bindings_changed(void *data, calldata *cd);
	static void layout_changed(void *data, calldata *cd);
};

} // namespace fiji::obs
