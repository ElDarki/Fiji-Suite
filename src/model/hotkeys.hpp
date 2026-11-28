#pragma once

// MODEL layer: hotkey bindings as the plugin's settings edit them, and the port the hotkey editors use (implemented
// by obs::ObsHotkeys, handed to the view by the app). Qt Core only.

#include <QList>
#include <QObject>
#include <QString>

namespace fiji::model {

// One key combination: OBS's modifier bits and OBS's key code (0: none).
struct KeyCombo {
	quint32 modifiers = 0;
	int key = 0;
	bool isEmpty() const { return modifiers == 0 && key == 0; }
	bool operator==(const KeyCombo &o) const { return modifiers == o.modifiers && key == o.key; }
	bool operator!=(const KeyCombo &o) const { return !(*this == o); }
};

class HotkeyPort : public QObject {
	Q_OBJECT

public:
	using QObject::QObject;

	// A key or mouse event as a combination (empty when it is not one: a modifier alone, the left button, ...).
	virtual KeyCombo fromKey(int qtKey, quint32 nativeVirtualKey, Qt::KeyboardModifiers modifiers, bool release) const = 0;
	virtual KeyCombo fromMouse(Qt::MouseButton button, Qt::KeyboardModifiers modifiers) const = 0;
	virtual QString text(const KeyCombo &combo) const = 0; // in the current keyboard layout
	virtual QList<KeyCombo> bindings(size_t hotkey) const = 0;
	virtual void setBindings(size_t hotkey, const QList<KeyCombo> &combos) = 0;
	virtual size_t hotkeyNamed(const QString &name) const = 0; // OBS's invalid id (size_t(-1)) when there is none

signals:
	void bindingsChanged(size_t hotkey); // reported on the thread that changed them
	void layoutChanged();
};

} // namespace fiji::model
