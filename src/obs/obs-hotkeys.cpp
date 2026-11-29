#include "obs-hotkeys.hpp"

#include <obs-interaction.h>
#include <obs.hpp>
#include <util/dstr.hpp>

#include <QMetaObject>
#include <functional>

namespace fiji::obs {

namespace {

quint32 modifiersOf(Qt::KeyboardModifiers mods)
{
	int obsModifiers = INTERACT_NONE;
	if (mods.testFlag(Qt::ShiftModifier)) {
		obsModifiers |= INTERACT_SHIFT_KEY;
	}
	if (mods.testFlag(Qt::AltModifier)) {
		obsModifiers |= INTERACT_ALT_KEY;
	}
#ifdef __APPLE__
	// Mac: Meta = Control, Control = Command
	if (mods.testFlag(Qt::ControlModifier)) {
		obsModifiers |= INTERACT_COMMAND_KEY;
	}
	if (mods.testFlag(Qt::MetaModifier)) {
		obsModifiers |= INTERACT_CONTROL_KEY;
	}
#else
	if (mods.testFlag(Qt::ControlModifier)) {
		obsModifiers |= INTERACT_CONTROL_KEY;
	}
	if (mods.testFlag(Qt::MetaModifier)) {
		obsModifiers |= INTERACT_COMMAND_KEY;
	}
#endif
	return quint32(obsModifiers);
}

model::KeyCombo toModel(obs_key_combination_t c)
{
	return {c.modifiers, int(c.key)};
}

obs_key_combination_t toObs(const model::KeyCombo &c)
{
	obs_key_combination_t combo;
	combo.modifiers = c.modifiers;
	combo.key = obs_key_t(c.key);
	return combo;
}

} // namespace

ObsHotkeys::ObsHotkeys(QObject *parent) : model::HotkeyPort(parent)
{
	signal_handler_connect(obs_get_signal_handler(), "hotkey_bindings_changed", bindings_changed, this);
	signal_handler_connect(obs_get_signal_handler(), "hotkey_layout_change", layout_changed, this);
}

ObsHotkeys::~ObsHotkeys()
{
	signal_handler_disconnect(obs_get_signal_handler(), "hotkey_bindings_changed", bindings_changed, this);
	signal_handler_disconnect(obs_get_signal_handler(), "hotkey_layout_change", layout_changed, this);
}

model::KeyCombo ObsHotkeys::fromKey(int qtKey, quint32 nativeVirtualKey, Qt::KeyboardModifiers modifiers, bool release) const
{
	obs_key_combination_t combo;
	if (release) {
#ifdef __APPLE__
		if (qtKey != Qt::Key_CapsLock) {
			return {};
		}
		combo.key = obs_key_from_virtual_key(57); // kVK_CapsLock
		combo.modifiers = modifiersOf(modifiers);
		return toModel(combo);
#else
		return {};
#endif
	}
	switch (qtKey) {
	case Qt::Key_Shift:
	case Qt::Key_Control:
	case Qt::Key_Alt:
	case Qt::Key_Meta:
		combo.key = OBS_KEY_NONE;
		break;
#ifdef __APPLE__
	case Qt::Key_CapsLock:
		combo.key = obs_key_from_virtual_key(57); // kVK_CapsLock
		break;
#endif
	default:
		combo.key = obs_key_from_virtual_key(int(nativeVirtualKey));
	}
	combo.modifiers = modifiersOf(modifiers);
	return toModel(combo);
}

model::KeyCombo ObsHotkeys::fromMouse(Qt::MouseButton button, Qt::KeyboardModifiers modifiers) const
{
	obs_key_combination_t combo;
	switch (button) {
	case Qt::MiddleButton:
		combo.key = OBS_KEY_MOUSE3;
		break;
#define MAP_BUTTON(i, j)                    \
	case Qt::ExtraButton##i:            \
		combo.key = OBS_KEY_MOUSE##j; \
		break;
		MAP_BUTTON(1, 4)
		MAP_BUTTON(2, 5)
		MAP_BUTTON(3, 6)
		MAP_BUTTON(4, 7)
		MAP_BUTTON(5, 8)
		MAP_BUTTON(6, 9)
		MAP_BUTTON(7, 10)
		MAP_BUTTON(8, 11)
		MAP_BUTTON(9, 12)
		MAP_BUTTON(10, 13)
		MAP_BUTTON(11, 14)
		MAP_BUTTON(12, 15)
		MAP_BUTTON(13, 16)
		MAP_BUTTON(14, 17)
		MAP_BUTTON(15, 18)
		MAP_BUTTON(16, 19)
		MAP_BUTTON(17, 20)
		MAP_BUTTON(18, 21)
		MAP_BUTTON(19, 22)
		MAP_BUTTON(20, 23)
		MAP_BUTTON(21, 24)
		MAP_BUTTON(22, 25)
		MAP_BUTTON(23, 26)
		MAP_BUTTON(24, 27)
#undef MAP_BUTTON
	default:
		return {}; // the left and right buttons, and none, are not hotkeys
	}
	combo.modifiers = modifiersOf(modifiers);
	return toModel(combo);
}

QString ObsHotkeys::text(const model::KeyCombo &combo) const
{
	DStr str;
	obs_key_combination_to_str(toObs(combo), str);
	return QString::fromUtf8(str->array ? str->array : "");
}

QList<model::KeyCombo> ObsHotkeys::bindings(size_t hotkey) const
{
	QList<model::KeyCombo> out;
	auto collect = [&](obs_hotkey_binding_t *binding) {
		if (obs_hotkey_binding_get_hotkey_id(binding) == hotkey) {
			out.append(toModel(obs_hotkey_binding_get_key_combination(binding)));
		}
	};
	using Collect = decltype(&collect);
	obs_enum_hotkey_bindings(
		[](void *param, size_t, obs_hotkey_binding_t *binding) {
			(*static_cast<Collect>(param))(binding);
			return true;
		},
		static_cast<void *>(&collect));
	return out;
}

void ObsHotkeys::setBindings(size_t hotkey, const QList<model::KeyCombo> &combos)
{
	std::vector<obs_key_combination_t> list;
	for (const auto &c : combos) {
		list.push_back(toObs(c));
	}
	auto update = [&] { obs_hotkey_load_bindings(hotkey, list.data(), list.size()); };
	using Update = decltype(&update);
	obs_hotkey_update_atomic([](void *d) { (*static_cast<Update>(d))(); }, static_cast<void *>(&update));
}

size_t ObsHotkeys::hotkeyNamed(const QString &name) const
{
	struct Find {
		QByteArray name;
		size_t id = OBS_INVALID_HOTKEY_ID;
	} find{name.toUtf8()};
	obs_enum_hotkeys(
		[](void *param, obs_hotkey_id id, obs_hotkey_t *key) {
			auto f = static_cast<Find *>(param);
			if (f->name == obs_hotkey_get_name(key)) {
				f->id = id;
				return false;
			}
			return true;
		},
		&find);
	return find.id;
}

void ObsHotkeys::bindings_changed(void *data, calldata_t *cd)
{
	auto self = static_cast<ObsHotkeys *>(data);
	auto key = static_cast<obs_hotkey_t *>(calldata_ptr(cd, "key"));
	const size_t id = obs_hotkey_get_id(key);
	// directly when it is this thread (an editor saving its own bindings ignores its own change), else queued
	QMetaObject::invokeMethod(self, [self, id] { emit self->bindingsChanged(id); });
}

void ObsHotkeys::layout_changed(void *data, calldata_t *)
{
	auto self = static_cast<ObsHotkeys *>(data);
	QMetaObject::invokeMethod(self, [self] { emit self->layoutChanged(); });
}

} // namespace fiji::obs
